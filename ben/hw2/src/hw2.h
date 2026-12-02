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

/* util.c - wall-clock time since program start */
void time_init(void);
long long elapsed_ms(void);

/* counters.c - counter files on disk */
int counters_init(int num_counters);
int counter_add(int idx, long long delta);
void counters_cleanup(void);

#endif /* HW2_H */
