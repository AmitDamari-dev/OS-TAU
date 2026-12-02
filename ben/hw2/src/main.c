/*
 * main.c - the dispatcher (main thread).
 *
 * Usage: hw2 cmdfile.txt num_threads num_counters log_enabled
 *
 * 1. Check the arguments, create the counter files, start the workers.
 * 2. Read the command file line by line. dispatcher_msleep/dispatcher_wait
 *    are executed here by the dispatcher itself; worker lines are put on
 *    the queue and the dispatcher continues to the next line right away.
 * 3. At end of file wait for all the jobs, stop the workers and write
 *    stats.txt.
 */
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <string.h>
#include <sys/resource.h>
#include "hw2.h"

/*
 * strtol instead of atoi: atoi("4x") silently returns 4, and atoi("abc")
 * returns 0. Here both are rejected, as well as values out of [min, max].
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
 * Read one line (max 1024 chars + newline, so buf needs MAX_LINE_LEN + 2).
 * If the line is longer, the rest of it is read and thrown away, so it
 * isn't mistaken for the next line. Returns 0 at end of file.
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
            ;
    }
    return 1;
}

/* Check the 4 arguments and fill cfg */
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
 * With logs on, each worker keeps its threadXX.txt open for the whole run,
 * so with 4096 threads there are more than 4096 open files. The default
 * soft limit is usually 1024, so we raise it (up to the hard limit, which
 * a normal user is allowed to do).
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
    FILE *dlog = NULL;      /* dispatcher.txt, only if log_enabled */

    time_init();   /* all times are measured from here */

    if (parse_args(argc, argv, &cfg) != 0) {
        usage();
        return 1;
    }

    /* open it first, so a wrong path fails before we create any files */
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
        /* thread logs + counter file + dispatcher.txt + some spare */
        raise_open_files_limit(cfg.num_threads + MAX_COUNTERS + 64);
        dlog = fopen("dispatcher.txt", "w");
        if (dlog == NULL) {
            int saved_errno = errno;
            fprintf(stderr, "hw2: cannot create dispatcher.txt: %s\n", strerror(saved_errno));
        }
    }

    if (workers_start(&cfg) != 0) {
        queue_shutdown();       /* the workers that did start must exit too */
        workers_join();
        counters_cleanup();
        if (dlog != NULL)
            fclose(dlog);
        fclose(cmdf);
        return 1;
    }

    /* The dispatcher loop */
    {
        char line[MAX_LINE_LEN + 2];
        int too_long;

        while (read_line(cmdf, line, &too_long)) {
            long long read_time = elapsed_ms();   /* the job's turnaround starts here */
            job_t *job;

            strip_newline(line);
            /* the assignment says to log each line read, so bad/empty lines too */
            if (dlog != NULL)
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
                queue_push(job);            /* from now on the worker frees it */
                job = NULL;
                break;
            case LINE_DISPATCHER_MSLEEP:
                msleep_ms(job->parsed.msleep_ms);
                break;
            case LINE_DISPATCHER_WAIT:
                queue_wait_all();
                break;
            case LINE_EMPTY:
            case LINE_INVALID:              /* parse_line already printed the error */
                break;
            }
            free(job);                      /* NULL if it was queued, free(NULL) is fine */
        }
    }

    /* End of file: let the remaining jobs finish, then stop the workers.
     * stats.txt is written last, when no worker can still update it. */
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
