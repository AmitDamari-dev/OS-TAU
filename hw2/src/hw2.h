// hw2.h - shared definitions, types, and function prototypes for hw2.
//
// Operating Systems (0512.4402), Homework 2
// Authors: Ben Kishner (211696083), Amit Damari (326631249)

#ifndef HW2_H
#define HW2_H

#include <pthread.h>
#include <time.h>

#define MAX_THREADS  4096
#define MAX_COUNTERS 100
#define MAX_LINE_LEN 1024

// A single job read from cmdfile.txt by the dispatcher.
typedef struct job {
    char line[MAX_LINE_LEN + 1];
    long long read_time_ms;
    struct job *next;
} job_t;

// Simple FIFO linked-list queue for pending worker jobs.
typedef struct {
    job_t *head;
    job_t *tail;
} job_queue_t;

// Turnaround-time statistics aggregated across all worker jobs.
typedef struct {
    long long total_turnaround_ms;
    long long min_turnaround_ms;
    long long max_turnaround_ms;
    long long completed_jobs;
    pthread_mutex_t lock;
} stats_t;

// Shared program state passed to the dispatcher and all worker threads.
typedef struct {
    int num_threads;
    int num_counters;
    int log_enabled;
    struct timespec start_time;

    job_queue_t queue;
    pthread_mutex_t queue_lock;
    pthread_cond_t work_cond;
    pthread_cond_t done_cond;
    int pending_jobs;
    int shutdown;

    pthread_mutex_t counter_locks[MAX_COUNTERS];
    pthread_mutex_t log_lock;
    stats_t stats;
} hw2_state_t;

// Per-thread argument struct passed to pthread_create.
typedef struct {
    int id;
    hw2_state_t *state;
} worker_arg_t;

// queue.c
void queue_init(job_queue_t *q);
int queue_is_empty(const job_queue_t *q);
int queue_push(job_queue_t *q, const char *line, long long read_time_ms);
job_t *queue_pop(job_queue_t *q);
void queue_destroy(job_queue_t *q);

// counters.c
int counters_init(hw2_state_t *state);
void counters_destroy(hw2_state_t *state);
int counter_update(hw2_state_t *state, long long index, long long delta);

// worker.c
void *worker_main(void *arg);

// Timing helpers (defined in hw2.c)
long long elapsed_ms(const struct timespec *start);
void sleep_ms(long long ms);

#endif // HW2_H
