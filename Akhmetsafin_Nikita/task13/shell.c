#include <errno.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include "shell.h"

char *infile, *outfile, *appfile;
struct command cmds[MAXCMDS];
char bkgrnd;

int main(int argc, char *argv[])
{
    (void)argc;
    char line[1024];
    char prompt[50];
    snprintf(prompt, sizeof(prompt), "[%s] ", argv[0]);

    int length;
    while ((length = promptline(prompt, line, sizeof(line))) != 0) {
        if (length == -2) {
            continue;
        }
        if (length < 0) {
            perror("promptline");
            return EXIT_FAILURE;
        }
        int ncmds = parseline(line);
        if (ncmds <= 0) {
            continue;
        }

#ifdef DEBUG
        for (int i = 0; i < ncmds; ++i) {
            for (int j = 0; cmds[i].cmdargs[j] != NULL; ++j) {
                fprintf(stderr, "cmd[%d].cmdargs[%d] = %s\n",
                        i, j, cmds[i].cmdargs[j]);
            }
            fprintf(stderr, "cmds[%d].cmdflag = %o\n",
                    i, (unsigned int)(unsigned char)cmds[i].cmdflag);
        }
        if (infile != NULL) {
            fprintf(stderr, "infile = %s\n", infile);
        }
        if (outfile != NULL) {
            fprintf(stderr, "outfile = %s\n", outfile);
        }
        if (appfile != NULL) {
            fprintf(stderr, "appfile = %s\n", appfile);
        }
        fprintf(stderr, "bkgrnd = %d\n", (int)bkgrnd);
#endif

        for (int i = 0; i < ncmds; ++i) {
            pid_t pid = fork();
            if (pid < 0) {
                perror("fork");
                continue;
            }
            if (pid == 0) {
                execvp(cmds[i].cmdargs[0], cmds[i].cmdargs);
                perror(cmds[i].cmdargs[0]);
                _exit(127);
            }

            int status;
            pid_t waited;
            do {
                waited = waitpid(pid, &status, 0);
            } while (waited == -1 && errno == EINTR);

            if (waited == -1) {
                perror("waitpid");
                continue;
            }
            if (WIFEXITED(status) && WEXITSTATUS(status) != 0) {
                fprintf(stderr, "Command exited with status %d\n",
                        WEXITSTATUS(status));
            } else if (WIFSIGNALED(status)) {
                fprintf(stderr, "Command terminated by signal %d\n",
                        WTERMSIG(status));
            }
        }

    }

    return EXIT_SUCCESS;
}
