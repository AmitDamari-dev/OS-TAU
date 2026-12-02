/*
 * hw2.h - Shared declarations for HW2 (Dispatcher/Worker model with pthreads).
 */
#ifndef HW2_H
#define HW2_H

#include <stdio.h>

/* Limits from the assignment */
#define MAX_THREADS   4096
#define MAX_COUNTERS  100
#define MAX_LINE_LEN  1024

/* Run configuration, filled from the command line */
typedef struct {
    const char *cmdfile;   /* path of the command file */
    int num_threads;       /* 1..MAX_THREADS */
    int num_counters;      /* 0..MAX_COUNTERS */
    int log_enabled;       /* 0 or 1 */
} config_t;

/* ---- Parsed command lines (parse.c) ---- */

/* Upper bound on basic commands in one job line ("msleep 0;" is 9 chars) */
#define MAX_BASIC_CMDS 512

/* Basic commands inside a worker job */
typedef enum {
    BC_MSLEEP,
    BC_INCREMENT,
    BC_DECREMENT
} basic_type_t;

typedef struct {
    basic_type_t type;
    long long arg;          /* milliseconds, or counter index */
} basic_cmd_t;

/* Kinds of lines in the command file */
typedef enum {
    LINE_EMPTY,             /* blank line: ignored */
    LINE_DISPATCHER_MSLEEP, /* dispatcher_msleep x */
    LINE_DISPATCHER_WAIT,   /* dispatcher_wait */
    LINE_WORKER,            /* worker <basic>; <basic>; ... */
    LINE_INVALID            /* syntax error: reported and skipped */
} line_type_t;

/*
 * A parsed line. "repeat" is not stored as a command; instead:
 *   cmds[0 .. repeat_pos-1]          run once,
 *   cmds[repeat_pos .. num_cmds-1]   run repeat_count times.
 * A job without repeat has repeat_pos = 0, repeat_count = 1,
 * so the same execution loop handles both cases.
 */
typedef struct {
    line_type_t type;
    long long msleep_ms;    /* for LINE_DISPATCHER_MSLEEP */
    int num_cmds;
    int repeat_pos;
    long long repeat_count;
    basic_cmd_t cmds[MAX_BASIC_CMDS];
} parsed_line_t;

void strip_newline(char *line);
int parse_line(const char *line, int num_counters, parsed_line_t *out);
void parsed_line_print(FILE *f, const parsed_line_t *pl);

/* ---- Jobs and the shared work queue (queue.c) ---- */

/* One worker line, from the moment the dispatcher reads it until it ends */
typedef struct job {
    char line[MAX_LINE_LEN + 1];  /* original text, for the log files */
    parsed_line_t parsed;
    long long read_time_ms;       /* when the dispatcher read the line */
    struct job *next;
} job_t;

void queue_push(job_t *job);      /* dispatcher: enqueue, pending++    */
job_t *queue_pop(void);           /* worker: sleep until a job; NULL = shut down */
void queue_job_done(void);        /* worker: pending--, wake dispatcher at 0 */
void queue_wait_all(void);        /* dispatcher: sleep until pending == 0 */
void queue_shutdown(void);        /* dispatcher: release idle workers   */

/* ---- Worker threads (worker.c) ---- */
int workers_start(const config_t *cfg);
void workers_join(void);

/* ---- Statistics (stats.c) ---- */
void stats_add(long long turnaround_ms);
int stats_write(long long total_ms);

/* util.c - wall-clock time since program start, sleeping */
void time_init(void);
long long elapsed_ms(void);
void msleep_ms(long long ms);

/* counters.c - counter files on disk */
int counters_init(int num_counters);
int counter_add(int idx, long long delta);
void counters_cleanup(void);

#endif /* HW2_H */
