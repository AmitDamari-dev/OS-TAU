/*
 * hw2.h - shared types and function declarations for HW2.
 *
 * The program follows the dispatcher/worker model from the assignment:
 * the main thread (dispatcher) reads the command file, and a fixed pool of
 * worker threads runs the "worker" lines it puts on a shared queue.
 */
#ifndef HW2_H
#define HW2_H

#include <stdio.h>

/* Limits given in the assignment */
#define MAX_THREADS   4096
#define MAX_COUNTERS  100
#define MAX_LINE_LEN  1024

/* Command line arguments after validation */
typedef struct {
    const char *cmdfile;
    int num_threads;       /* 1..4096 */
    int num_counters;      /* 0..100 */
    int log_enabled;       /* 0 or 1 */
} config_t;

/* ---- Parsing (parse.c) ---- */

/*
 * A job line has at most 1024 chars. The shortest basic command, "msleep 0;",
 * takes 9, so a line can't hold more than (1024 - 7) / 9 + 1 = 114 of them.
 */
#define MAX_BASIC_CMDS 128

typedef enum {
    BC_MSLEEP,
    BC_INCREMENT,
    BC_DECREMENT
} basic_type_t;

typedef struct {
    basic_type_t type;
    long long arg;          /* milliseconds for msleep, counter index otherwise */
} basic_cmd_t;

typedef enum {
    LINE_EMPTY,
    LINE_DISPATCHER_MSLEEP,
    LINE_DISPATCHER_WAIT,
    LINE_WORKER,
    LINE_INVALID            /* bad syntax: an error is printed and the line is skipped */
} line_type_t;

/*
 * A parsed line. We don't keep "repeat" as a command. Instead:
 *   cmds[0 .. repeat_pos-1]         run once,
 *   cmds[repeat_pos .. num_cmds-1]  run repeat_count times.
 * Without repeat, repeat_pos = 0 and repeat_count = 1, so the worker
 * needs only one loop for both cases.
 */
typedef struct {
    line_type_t type;
    long long msleep_ms;    /* only for dispatcher_msleep */
    int num_cmds;
    int repeat_pos;
    long long repeat_count;
    basic_cmd_t cmds[MAX_BASIC_CMDS];
} parsed_line_t;

void strip_newline(char *line);
int parse_line(const char *line, int num_counters, parsed_line_t *out);
void parsed_line_print(FILE *f, const parsed_line_t *pl);

/* ---- Work queue (queue.c) ---- */

/* A worker job, from the time the dispatcher reads it until a worker finishes it */
typedef struct job {
    char line[MAX_LINE_LEN + 1];  /* original text, printed in the logs */
    parsed_line_t parsed;
    long long read_time_ms;       /* start of the turnaround time */
    struct job *next;
} job_t;

void queue_push(job_t *job);
job_t *queue_pop(void);           /* blocks; returns NULL when it's time to exit */
void queue_job_done(void);
void queue_wait_all(void);        /* blocks until no job is queued or running */
void queue_shutdown(void);

/* ---- Worker threads (worker.c) ---- */
int workers_start(const config_t *cfg);
void workers_join(void);

/* ---- Statistics (stats.c) ---- */
void stats_add(long long turnaround_ms);
int stats_write(long long total_ms);

/* ---- Time (util.c) ---- */
void time_init(void);
long long elapsed_ms(void);
void msleep_ms(long long ms);

/* ---- Counter files (counters.c) ---- */
int counters_init(int num_counters);
int counter_add(int idx, long long delta);
void counters_cleanup(void);

#endif /* HW2_H */
