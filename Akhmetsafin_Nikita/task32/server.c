#include "socket_common.h"

#include <sys/file.h>
#include <stdint.h>
#include <time.h>

struct Client {
    int fd;
    size_t number;
    unsigned char *message;
    size_t length;
    size_t capacity;
};

static int print_message(struct Client *client)
{
    struct timespec start, finish;
    if (client->number == 2 && clock_gettime(CLOCK_MONOTONIC, &start) == -1) {
        perror("clock_gettime");
        return -1;
    }

    size_t converted = 0;
    for (size_t i = 0; i < client->length; ++i) {
        unsigned char upper = (unsigned char)toupper(client->message[i]);
        if (upper != client->message[i]) {
            ++converted;
        }
        client->message[i] = upper;
    }

    char suffix[96];
    int suffix_length;
    if (client->number == 1) {
        suffix_length = snprintf(suffix, sizeof(suffix), ", %zu\n", converted);
    } else if (client->number == 2) {
        if (clock_gettime(CLOCK_MONOTONIC, &finish) == -1) {
            perror("clock_gettime");
            return -1;
        }
        double seconds = (double)(finish.tv_sec - start.tv_sec) +
            (double)(finish.tv_nsec - start.tv_nsec) / 1000000000.0;
        suffix_length = snprintf(suffix, sizeof(suffix), ", %.9f s\n", seconds);
    } else {
        suffix_length = snprintf(suffix, sizeof(suffix), "\n");
    }
    if (suffix_length < 0 || (size_t)suffix_length >= sizeof(suffix)) {
        fprintf(stderr, "Cannot format message statistics\n");
        return -1;
    }
    if (write_all(STDOUT_FILENO, client->message, client->length) == -1 ||
        write_all(STDOUT_FILENO, (unsigned char *)suffix,
                  (size_t)suffix_length) == -1) {
        return -1;
    }
    client->length = 0;
    return 0;
}

static int receive_text(struct Client *client, const unsigned char *data,
                        size_t length)
{
    while (length > 0) {
        const unsigned char *newline = memchr(data, '\n', length);
        size_t part = newline ? (size_t)(newline - data) : length;
        if (part > SIZE_MAX - client->length) {
            fprintf(stderr, "Message is too long\n");
            return -1;
        }
        size_t needed = client->length + part;
        if (needed > client->capacity) {
            size_t capacity = needed;
            if (needed <= SIZE_MAX / 2) {
                capacity = needed * 2;
            }
            unsigned char *message = realloc(client->message, capacity);
            if (message == NULL) {
                perror("realloc message");
                return -1;
            }
            client->message = message;
            client->capacity = capacity;
        }
        if (part > 0) {
            memcpy(client->message + client->length, data, part);
        }
        client->length = needed;
        data += part;
        length -= part;
        if (newline != NULL) {
            if (print_message(client) == -1) {
                return -1;
            }
            ++data;
            --length;
        }
    }
    return 0;
}

static int enable_async(int fd)
{
    if (fcntl(fd, F_SETOWN, getpid()) == -1) {
        perror("fcntl F_SETOWN");
        return -1;
    }
    int flags = fcntl(fd, F_GETFL);
    if (flags == -1 || fcntl(fd, F_SETFL, flags | O_NONBLOCK | FASYNC) == -1) {
        perror("fcntl FASYNC");
        return -1;
    }
    return 0;
}

int main(int argc, char *argv[])
{
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <socket-path>\n", argv[0]);
        return EXIT_FAILURE;
    }

    sigset_t signals;
    sigemptyset(&signals);
    sigaddset(&signals, SIGIO);
    sigaddset(&signals, SIGINT);
    sigaddset(&signals, SIGTERM);
    if (sigprocmask(SIG_BLOCK, &signals, NULL) == -1) {
        perror("sigprocmask");
        return EXIT_FAILURE;
    }
    if (install_signals() == -1) {
        perror("sigaction");
        return EXIT_FAILURE;
    }

    struct sigaction io_action = {0};
    io_action.sa_handler = SIG_DFL;
    sigemptyset(&io_action.sa_mask);
    if (sigaction(SIGIO, &io_action, NULL) == -1) {
        perror("sigaction SIGIO");
        return EXIT_FAILURE;
    }

    int listener = make_server(argv[1]);
    if (listener == -1) {
        return EXIT_FAILURE;
    }
    if (enable_async(listener) == -1) {
        close(listener);
        return EXIT_FAILURE;
    }

    size_t capacity = 16;
    size_t count = 0;
    size_t next_number = 1;
    struct Client *clients = malloc(capacity * sizeof(*clients));
    if (clients == NULL) {
        perror("malloc");
        close(listener);
        return EXIT_FAILURE;
    }

    int result = EXIT_SUCCESS;
    unsigned char buffer[4096];
    while (!stopped) {
        int progress = 0;
        int fd = accept(listener, NULL, NULL);
        if (fd >= 0) {
            if (enable_async(fd) == -1) {
                close(fd);
                result = EXIT_FAILURE;
                break;
            }
            if (count == capacity) {
                size_t next_capacity = capacity * 2;
                struct Client *next = realloc(clients, next_capacity * sizeof(*next));
                if (next == NULL) {
                    perror("realloc");
                    close(fd);
                    result = EXIT_FAILURE;
                    break;
                }
                clients = next;
                capacity = next_capacity;
            }
            clients[count++] = (struct Client){fd, next_number++, NULL, 0, 0};
            progress = 1;
        } else if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
            perror("accept");
            result = EXIT_FAILURE;
            break;
        }

        for (size_t i = 0; i < count;) {
            ssize_t length = read(clients[i].fd, buffer, sizeof(buffer));
            if (length > 0) {
                progress = 1;
                if (receive_text(&clients[i], buffer, (size_t)length) == -1) {
                    result = EXIT_FAILURE;
                    stopped = 1;
                    break;
                }
                ++i;
            } else if (length < 0 &&
                       (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
                ++i;
            } else {
                if (length < 0) {
                    perror("client read");
                }
                if (length == 0 && clients[i].length > 0 &&
                    print_message(&clients[i]) == -1) {
                    result = EXIT_FAILURE;
                    stopped = 1;
                    break;
                }
                close(clients[i].fd);
                free(clients[i].message);
                clients[i] = clients[--count];
                progress = 1;
            }
        }

        sigset_t pending;
        if (sigpending(&pending) == -1) {
            perror("sigpending");
            result = EXIT_FAILURE;
            break;
        }
        if (sigismember(&pending, SIGINT) || sigismember(&pending, SIGTERM)) {
            break;
        }
        if (stopped || progress) {
            continue;
        }

        int signal_number;
        int error = sigwait(&signals, &signal_number);
        if (error != 0) {
            fprintf(stderr, "sigwait: %s\n", strerror(error));
            result = EXIT_FAILURE;
            break;
        }
        if (signal_number == SIGINT || signal_number == SIGTERM) {
            break;
        }
    }

    for (size_t i = 0; i < count; ++i) {
        close(clients[i].fd);
        free(clients[i].message);
    }
    free(clients);
    close(listener);
    return result;
}
