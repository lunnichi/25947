#include <errno.h>
#include <stdio.h>
#include <unistd.h>
#include <string.h>
#include "shell.h"

int promptline(char *prompt, char *line, int sizline)
{
    if (sizline < 2) {
        errno = EINVAL;
        return -1;
    }

    size_t written = 0;
    size_t prompt_length = strlen(prompt);
    while (written < prompt_length) {
        ssize_t result = write(STDOUT_FILENO, prompt + written,
                               prompt_length - written);
        if (result < 0 && errno == EINTR) {
            continue;
        }
        if (result <= 0) {
            return -1;
        }
        written += (size_t)result;
    }

    int n = 0;
    int too_long = 0;
    for (;;) {
        char ch;
        ssize_t received = read(STDIN_FILENO, &ch, 1);
        if (received < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        if (received == 0) {
            line[n] = '\0';
            if (too_long) {
                fprintf(stderr, "command line too long\n");
                return -2;
            }
            return n;
        }

        if (n < sizline - 1) {
            line[n++] = ch;
        } else {
            too_long = 1;
        }
        if (ch != '\n') {
            continue;
        }
        if (too_long) {
            line[0] = '\0';
            fprintf(stderr, "command line too long\n");
            return -2;
        }
        if (n >= 2 && line[n - 2] == '\\') {
            line[n - 2] = ' ';
            line[n - 1] = ' ';
            continue;
        }
        line[n] = '\0';
        return n;
    }
}
