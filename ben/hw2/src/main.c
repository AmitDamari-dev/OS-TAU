/*
 * main.c - Dispatcher (main thread) for HW2.
 *
 * Usage: hw2 cmdfile.txt num_threads num_counters log_enabled
 *
 * Stage 2: + reading and parsing the command file (debug print only).
 */
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <string.h>
#include "hw2.h"

/*
 * Parse a whole decimal integer in [min, max].
 * Rejects empty strings, trailing garbage ("12abc") and out-of-range values.
 * Returns 0 on success, -1 on failure.
 */
static int parse_int(const char *s, int min, int max, int *out)
{
    char *end;
    long v;

    errno = 0;
    v = strtol(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0' || v < min || v > max)
        return -1;
    *out = (int)v;
    return 0;
}

static void usage(void)
{
    fprintf(stderr,
            "usage: hw2 cmdfile.txt num_threads num_counters log_enabled\n"
            "  num_threads:  1..%d\n"
            "  num_counters: 0..%d\n"
            "  log_enabled:  0 or 1\n",
            MAX_THREADS, MAX_COUNTERS);
}

/*
 * Read one line of at most MAX_LINE_LEN characters (plus newline) into buf,
 * which must hold MAX_LINE_LEN + 2 bytes. A longer line is consumed to its
 * end and reported through *too_long. Returns 0 at EOF, 1 otherwise.
 */
static int read_line(FILE *f, char *buf, int *too_long)
{
    size_t n;

    *too_long = 0;
    if (fgets(buf, MAX_LINE_LEN + 2, f) == NULL)
        return 0;
    n = strlen(buf);
    if (n > 0 && buf[n - 1] != '\n' && !feof(f)) {
        int c;

        *too_long = 1;
        while ((c = fgetc(f)) != EOF && c != '\n')
            ;                               /* discard the rest of the line */
    }
    return 1;
}

/* Validate argv into cfg. Returns 0 on success, -1 on failure. */
static int parse_args(int argc, char *argv[], config_t *cfg)
{
    if (argc != 5) {
        fprintf(stderr, "hw2: expected 4 arguments, got %d\n", argc - 1);
        return -1;
    }
    cfg->cmdfile = argv[1];
    if (parse_int(argv[2], 1, MAX_THREADS, &cfg->num_threads) != 0) {
        fprintf(stderr, "hw2: invalid num_threads '%s'\n", argv[2]);
        return -1;
    }
    if (parse_int(argv[3], 0, MAX_COUNTERS, &cfg->num_counters) != 0) {
        fprintf(stderr, "hw2: invalid num_counters '%s'\n", argv[3]);
        return -1;
    }
    if (parse_int(argv[4], 0, 1, &cfg->log_enabled) != 0) {
        fprintf(stderr, "hw2: invalid log_enabled '%s'\n", argv[4]);
        return -1;
    }
    return 0;
}

int main(int argc, char *argv[])
{
    config_t cfg;
    FILE *cmdf;

    time_init();   /* "time since the running of hw2" starts here */

    if (parse_args(argc, argv, &cfg) != 0) {
        usage();
        return 1;
    }

    /* Open the command file now, so a bad path fails before any side effects */
    cmdf = fopen(cfg.cmdfile, "r");
    if (cmdf == NULL) {
        int saved_errno = errno;
        fprintf(stderr, "hw2: cannot open %s: %s\n", cfg.cmdfile, strerror(saved_errno));
        return 1;
    }

    if (counters_init(cfg.num_counters) != 0) {
        fclose(cmdf);
        return 1;
    }

    /* Stage 2 debug loop: parse every line and print the result */
    {
        char line[MAX_LINE_LEN + 2];
        static parsed_line_t pl;    /* static: ~8KB, keep it off the stack */
        int too_long;
        int lineno = 0;

        while (read_line(cmdf, line, &too_long)) {
            lineno++;
            strip_newline(line);
            printf("%3d: %-45s -> ", lineno, line);
            if (too_long) {
                printf("INVALID (longer than %d chars)\n", MAX_LINE_LEN);
                continue;
            }
            parse_line(line, cfg.num_counters, &pl);
            parsed_line_print(stdout, &pl);
            fflush(stdout);
        }
    }

    counters_cleanup();
    fclose(cmdf);
    return 0;
}
