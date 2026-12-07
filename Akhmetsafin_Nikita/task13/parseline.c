#include <stdio.h>
#include <ctype.h>
#include <string.h>
#include "shell.h"

static char *blankskip(char *);
static char *argument_end(char *);

int parseline(char *line)
{
    int nargs = 0;
    int ncmds = 0;
    int rval = 0;
    char *s = line;

    bkgrnd = 0;
    infile = outfile = appfile = NULL;
    for (int i = 0; i < MAXCMDS; ++i) {
        cmds[i].cmdflag = 0;
        cmds[i].cmdargs[0] = NULL;
    }

    while (*s) {
        s = blankskip(s);
        if (!*s) {
            break;
        }
        if (ncmds >= MAXCMDS) {
            goto syntax_error;
        }

        switch (*s) {
        case '&':
            if (nargs == 0 || *blankskip(s + 1) != '\0') {
                goto syntax_error;
            }
            bkgrnd = 1;
            *s++ = '\0';
            break;

        case '>': {
            int append = *(s + 1) == '>';
            if (append) {
                *s++ = '\0';
            }
            *s++ = '\0';
            s = blankskip(s);
            if (!*s || strchr("|&<>;", *s) != NULL ||
                outfile != NULL || appfile != NULL) {
                goto syntax_error;
            }
            if (append) {
                appfile = s;
            } else {
                outfile = s;
            }
            s = argument_end(s);
            break;
        }

        case '<':
            *s++ = '\0';
            s = blankskip(s);
            if (!*s || strchr("|&<>;", *s) != NULL || infile != NULL) {
                goto syntax_error;
            }
            infile = s;
            s = argument_end(s);
            break;

        case '|':
            if (nargs == 0 || ncmds + 1 >= MAXCMDS) {
                goto syntax_error;
            }
            cmds[ncmds++].cmdflag |= OUTPIP;
            cmds[ncmds].cmdflag |= INPIP;
            *s++ = '\0';
            nargs = 0;
            break;

        case ';':
            if (nargs == 0) {
                goto syntax_error;
            }
            *s++ = '\0';
            ++ncmds;
            nargs = 0;
            break;

        default:
            if (nargs >= MAXARGS - 1) {
                goto syntax_error;
            }
            if (nargs == 0) {
                rval = ncmds + 1;
            }
            cmds[ncmds].cmdargs[nargs++] = s;
            cmds[ncmds].cmdargs[nargs] = NULL;
            s = argument_end(s);
            break;
        }
    }

    if (ncmds > 0 && (cmds[ncmds - 1].cmdflag & OUTPIP) && nargs == 0) {
        goto syntax_error;
    }
    if (rval == 0 && (infile != NULL || outfile != NULL || appfile != NULL)) {
        goto syntax_error;
    }
    return rval;

syntax_error:
    fprintf(stderr, "syntax error\n");
    return -1;
}

static char *blankskip(char *s)
{
    while (*s && isspace((unsigned char)*s)) {
        ++s;
    }
    return s;
}

static char *argument_end(char *s)
{
    static const char delim[] = " \t|&<>;\n";
    char *end = strpbrk(s, delim);
    if (end == NULL) {
        return s + strlen(s);
    }
    if (isspace((unsigned char)*end)) {
        *end++ = '\0';
    }
    return end;
}
