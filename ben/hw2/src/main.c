/*
 * main.c - Dispatcher (main thread) for HW2.
 *
 * Usage: hw2 cmdfile.txt num_threads num_counters log_enabled
 *
 * Flow: init -> start workers -> read the command file line by line
 *       (dispatcher lines run here, worker lines go to the queue)
 *       -> wait for all jobs -> shut down workers -> cleanup.
 */
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <string.h>
#include <sys/resource.h>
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

/*
 * With logs on, every worker keeps threadXX.txt open, so up to 4096 files
 * are open at once. The usual soft limit is 1024 open files; raise it as far
 * as the hard limit allows. (Only a problem for very large num_threads.)
 */
static void raise_open_files_limit(int needed)
{
    struct rlimit rl;

    if (getrlimit(RLIMIT_NOFILE, &rl) != 0)
        return;
    if (rl.rlim_cur != RLIM_INFINITY && rl.rlim_cur < (rlim_t)needed) {
        rl.rlim_cur = (rl.rlim_max == RLIM_INFINITY || rl.rlim_max >= (rlim_t)needed)
                      ? (rlim_t)needed : rl.rlim_max;
        if (setrlimit(RLIMIT_NOFILE, &rl) != 0)
            fprintf(stderr, "hw2: could not raise the open-files limit\n");
    }
}

int main(int argc, char *argv[])
{
    config_t cfg;
    FILE *cmdf;
    FILE *dlog = NULL;      /* dispatcher.txt, when log_enabled */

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

    if (cfg.log_enabled) {
        /* worker logs + counters + dispatcher.txt + stdio + slack */
        raise_open_files_limit(cfg.num_threads + MAX_COUNTERS + 64);
        dlog = fopen("dispatcher.txt", "w");
        if (dlog == NULL) {
            int saved_errno = errno;
            fprintf(stderr, "hw2: cannot create dispatcher.txt: %s\n", strerror(saved_errno));
        }
    }

    if (workers_start(&cfg) != 0) {
        queue_shutdown();       /* release whatever workers did start */
        workers_join();
        counters_cleanup();
        if (dlog != NULL)
            fclose(dlog);
        fclose(cmdf);
        return 1;
    }

    /* ---- Dispatcher loop ---- */
    {
        char line[MAX_LINE_LEN + 2];
        int too_long;

        while (read_line(cmdf, line, &too_long)) {
            long long read_time = elapsed_ms();   /* turnaround starts here */
            job_t *job;

            strip_newline(line);
            if (dlog != NULL)       /* every line read is logged, valid or not */
                fprintf(dlog, "TIME %lld: read cmd line: %s\n", read_time, line);
            if (too_long) {
                fprintf(stderr, "hw2: line longer than %d characters, skipped\n",
                        MAX_LINE_LEN);
                continue;
            }

            job = malloc(sizeof(*job));
            if (job == NULL) {
                fprintf(stderr, "hw2: out of memory\n");
                break;
            }
            parse_line(line, cfg.num_counters, &job->parsed);

            switch (job->parsed.type) {
            case LINE_WORKER:
                strcpy(job->line, line);
                job->read_time_ms = read_time;
                queue_push(job);            /* a worker now owns (and frees) it */
                job = NULL;
                break;
            case LINE_DISPATCHER_MSLEEP:
                msleep_ms(job->parsed.msleep_ms);
                break;
            case LINE_DISPATCHER_WAIT:
                queue_wait_all();
                break;
            case LINE_EMPTY:
            case LINE_INVALID:              /* error already printed by parse_line */
                break;
            }
            free(job);                      /* free(NULL) is a no-op */
        }
    }

    /* End of file: wait for the remaining jobs, then stop the workers */
    queue_wait_all();
    queue_shutdown();
    workers_join();

    stats_write(elapsed_ms());

    counters_cleanup();
    if (dlog != NULL)
        fclose(dlog);
    fclose(cmdf);
    return 0;
}
