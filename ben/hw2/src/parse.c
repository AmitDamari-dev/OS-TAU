/*
 * parse.c - Parsing of command-file lines.
 *
 * Line kinds:
 *   dispatcher_msleep x
 *   dispatcher_wait
 *   worker <basic>; <basic>; ...      basic = msleep x | increment x |
 *                                             decrement x | repeat x
 * Words may be separated by any number of spaces/tabs.
 *
 * parse_line() never modifies its input: the original text is needed later
 * for the log files ("START job %s").
 */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include "hw2.h"

#define WS " \t"

/* Remove a trailing "\n" or "\r\n" in place. */
void strip_newline(char *line)
{
    size_t n = strlen(line);

    while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r'))
        line[--n] = '\0';
}

/* Parse a whole non-negative decimal number. Returns 0 on success. */
static int parse_nonneg(const char *s, long long *out)
{
    char *end;
    long long v;

    if (s == NULL)
        return -1;
    errno = 0;
    v = strtoll(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0' || v < 0)
        return -1;
    *out = v;
    return 0;
}

/*
 * Parse one basic command, e.g. "  increment   5 ".
 * seg is modified (strtok_r). Returns 0 on success, 1 if seg is blank
 * (e.g. text after a trailing ';'), -1 on error.
 * *is_repeat is set when the command is "repeat".
 */
static int parse_basic(char *seg, int num_counters, basic_cmd_t *cmd, int *is_repeat)
{
    char *save = NULL;
    char *name = strtok_r(seg, WS, &save);
    char *num = strtok_r(NULL, WS, &save);
    char *extra = strtok_r(NULL, WS, &save);
    long long v;

    *is_repeat = 0;
    if (name == NULL)
        return 1;
    if (extra != NULL || parse_nonneg(num, &v) != 0) {
        fprintf(stderr, "hw2: bad basic command '%s'\n", name);
        return -1;
    }

    if (strcmp(name, "msleep") == 0) {
        cmd->type = BC_MSLEEP;
    } else if (strcmp(name, "increment") == 0 || strcmp(name, "decrement") == 0) {
        if (v >= num_counters) {
            fprintf(stderr, "hw2: counter %lld out of range (num_counters=%d)\n",
                    v, num_counters);
            return -1;
        }
        cmd->type = (name[0] == 'i') ? BC_INCREMENT : BC_DECREMENT;
    } else if (strcmp(name, "repeat") == 0) {
        *is_repeat = 1;
    } else {
        fprintf(stderr, "hw2: unknown basic command '%s'\n", name);
        return -1;
    }
    cmd->arg = v;
    return 0;
}

/* Parse the part of a worker line after the word "worker". */
static int parse_worker_body(char *body, int num_counters, parsed_line_t *out)
{
    char *save = NULL;
    char *seg;
    int seen_repeat = 0;

    for (seg = strtok_r(body, ";", &save); seg != NULL; seg = strtok_r(NULL, ";", &save)) {
        basic_cmd_t cmd;
        int is_repeat;
        int rc = parse_basic(seg, num_counters, &cmd, &is_repeat);

        if (rc < 0)
            return -1;
        if (rc == 1)
            continue;                       /* blank segment */
        if (is_repeat) {
            if (seen_repeat) {
                fprintf(stderr, "hw2: more than one repeat in a job\n");
                return -1;
            }
            seen_repeat = 1;
            out->repeat_pos = out->num_cmds;  /* body starts at the next command */
            out->repeat_count = cmd.arg;
            continue;
        }
        if (out->num_cmds == MAX_BASIC_CMDS) {
            fprintf(stderr, "hw2: too many basic commands in a job\n");
            return -1;
        }
        out->cmds[out->num_cmds++] = cmd;
    }
    return 0;
}

/*
 * Parse one line (without its newline) into *out.
 * Returns 0 on success, -1 if the line is invalid (out->type = LINE_INVALID,
 * and a message was printed to stderr).
 */
int parse_line(const char *line, int num_counters, parsed_line_t *out)
{
    char buf[MAX_LINE_LEN + 1];
    char *save = NULL;
    char *word;

    memset(out, 0, offsetof(parsed_line_t, cmds));
    out->repeat_pos = 0;
    out->repeat_count = 1;

    if (strlen(line) > MAX_LINE_LEN) {
        fprintf(stderr, "hw2: line longer than %d characters\n", MAX_LINE_LEN);
        out->type = LINE_INVALID;
        return -1;
    }
    strcpy(buf, line);

    word = strtok_r(buf, WS, &save);
    if (word == NULL) {
        out->type = LINE_EMPTY;
        return 0;
    }

    if (strcmp(word, "worker") == 0) {
        /* Job body = everything after the word "worker" in the original line */
        char body[MAX_LINE_LEN + 1];

        strcpy(body, line + (word - buf) + strlen(word));
        out->type = LINE_WORKER;
        if (parse_worker_body(body, num_counters, out) != 0) {
            out->type = LINE_INVALID;
            return -1;
        }
        return 0;
    }

    if (strcmp(word, "dispatcher_wait") == 0) {
        if (strtok_r(NULL, WS, &save) == NULL) {
            out->type = LINE_DISPATCHER_WAIT;
            return 0;
        }
    } else if (strcmp(word, "dispatcher_msleep") == 0) {
        char *num = strtok_r(NULL, WS, &save);

        if (parse_nonneg(num, &out->msleep_ms) == 0 && strtok_r(NULL, WS, &save) == NULL) {
            out->type = LINE_DISPATCHER_MSLEEP;
            return 0;
        }
    }

    fprintf(stderr, "hw2: invalid command line '%s'\n", line);
    out->type = LINE_INVALID;
    return -1;
}

/* Debug helper: print a parsed line in a readable one-line form. */
void parsed_line_print(FILE *f, const parsed_line_t *pl)
{
    static const char *const line_names[] = {
        "EMPTY", "DISPATCHER_MSLEEP", "DISPATCHER_WAIT", "WORKER", "INVALID"
    };
    static const char *const cmd_names[] = { "msleep", "increment", "decrement" };
    int i;

    fprintf(f, "%s", line_names[pl->type]);
    if (pl->type == LINE_DISPATCHER_MSLEEP)
        fprintf(f, " %lld", pl->msleep_ms);
    if (pl->type == LINE_WORKER) {
        fprintf(f, " [");
        for (i = 0; i < pl->num_cmds; i++) {
            if (i == pl->repeat_pos && pl->repeat_count != 1)
                fprintf(f, " | x%lld:", pl->repeat_count);
            fprintf(f, " %s %lld;", cmd_names[pl->cmds[i].type], pl->cmds[i].arg);
        }
        if (pl->repeat_pos == pl->num_cmds && pl->repeat_count != 1)
            fprintf(f, " | x%lld: (empty)", pl->repeat_count);
        fprintf(f, " ]");
    }
    fprintf(f, "\n");
}
