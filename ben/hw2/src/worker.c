/*
 * worker.c - the worker threads.
 *
 * As the assignment asks, all num_threads workers are created once at the
 * start and live until the end. Each one loops: take a job from the queue,
 * run it, take the next. A worker with nothing to do sleeps inside
 * queue_pop(), it does not spin.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <pthread.h>
#include <semaphore.h>
#include "hw2.h"

/*
 * The default stack is 8MB per thread, which is 32GB of address space for
 * 4096 threads. The workers need very little stack, so 256KB is enough.
 */
#define WORKER_STACK_SIZE (256 * 1024)

static pthread_t *g_threads = NULL;
static int *g_ids = NULL;
static int g_num_started = 0;
static int g_log_enabled = 0;

/*
 * Log files are opened, appended to and closed for every line instead of
 * staying open, so 4096 workers don't hold 4096 file descriptors (the limit
 * is often 1024, and then even the counter files couldn't be opened).
 * The semaphore caps how many log files are open at the same moment; a
 * worker that finds all slots taken sleeps in sem_wait. It's a counting
 * semaphore and not a mutex, so up to LOG_SLOTS workers still write their
 * (separate) files in parallel and the job times aren't distorted.
 */
#define LOG_SLOTS 64
static sem_t g_log_slots;

static void log_line(int id, long long time_ms, const char *what, const char *line)
{
    char name[32];
    FILE *f;

    snprintf(name, sizeof(name), "thread%02d.txt", id);
    sem_wait(&g_log_slots);
    f = fopen(name, "a");
    if (f != NULL) {
        fprintf(f, "TIME %lld: %s job %s\n", time_ms, what, line);
        fclose(f);
    } else {
        int saved_errno = errno;
        fprintf(stderr, "hw2: cannot write %s: %s\n", name, strerror(saved_errno));
    }
    sem_post(&g_log_slots);
}

/* Run one basic command */
static void run_basic(const basic_cmd_t *cmd)
{
    switch (cmd->type) {
    case BC_MSLEEP:
        msleep_ms(cmd->arg);
        break;
    case BC_INCREMENT:
        counter_add((int)cmd->arg, +1);
        break;
    case BC_DECREMENT:
        counter_add((int)cmd->arg, -1);
        break;
    }
}

/*
 * Run a whole job. Commands before "repeat" run once, the ones after it
 * run repeat_count times (without repeat: everything once, see hw2.h).
 */
static void run_job(const parsed_line_t *pl)
{
    long long r;
    int i;

    for (i = 0; i < pl->repeat_pos; i++)
        run_basic(&pl->cmds[i]);
    for (r = 0; r < pl->repeat_count; r++)
        for (i = pl->repeat_pos; i < pl->num_cmds; i++)
            run_basic(&pl->cmds[i]);
}

/*
 * The thread function. arg points to the worker's number, used for the
 * name of its log file threadXX.txt. Only this thread writes to that file.
 */
static void *worker_main(void *arg)
{
    int id = *(int *)arg;
    job_t *job;

    if (g_log_enabled) {
        /* each worker opens (creates) its own log file when it starts */
        char name[32];
        FILE *f;

        snprintf(name, sizeof(name), "thread%02d.txt", id);
        sem_wait(&g_log_slots);
        f = fopen(name, "w");
        if (f != NULL) {
            fclose(f);
        } else {
            int saved_errno = errno;
            fprintf(stderr, "hw2: cannot create %s: %s\n", name, strerror(saved_errno));
        }
        sem_post(&g_log_slots);
    }

    while ((job = queue_pop()) != NULL) {
        long long end;

        if (g_log_enabled)
            log_line(id, elapsed_ms(), "START", job->line);

        run_job(&job->parsed);

        end = elapsed_ms();
        if (g_log_enabled)
            log_line(id, end, "END", job->line);
        stats_add(end - job->read_time_ms);

        free(job);
        /* last step: from here dispatcher_wait may treat this job as finished */
        queue_job_done();
    }
    return NULL;
}

/*
 * Create all the workers. If pthread_create fails in the middle (e.g. the
 * system thread limit), the ones already created are still running, so the
 * caller must call queue_shutdown() and workers_join() before exiting.
 */
int workers_start(const config_t *cfg)
{
    pthread_attr_t attr;
    int i, rc;

    g_threads = malloc(sizeof(*g_threads) * cfg->num_threads);
    g_ids = malloc(sizeof(*g_ids) * cfg->num_threads);
    if (g_threads == NULL || g_ids == NULL) {
        fprintf(stderr, "hw2: out of memory\n");
        return -1;
    }

    g_log_enabled = cfg->log_enabled;
    sem_init(&g_log_slots, 0, LOG_SLOTS);
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, WORKER_STACK_SIZE);

    for (i = 0; i < cfg->num_threads; i++) {
        g_ids[i] = i;
        rc = pthread_create(&g_threads[i], &attr, worker_main, &g_ids[i]);
        if (rc != 0) {
            /* pthread_create returns the error code, it doesn't set errno */
            fprintf(stderr, "hw2: pthread_create #%d failed: %s\n", i, strerror(rc));
            pthread_attr_destroy(&attr);
            return -1;
        }
        g_num_started++;
    }
    pthread_attr_destroy(&attr);
    return 0;
}

/* Wait for all the workers to exit (call after queue_shutdown) */
void workers_join(void)
{
    int i;

    for (i = 0; i < g_num_started; i++)
        pthread_join(g_threads[i], NULL);
    sem_destroy(&g_log_slots);
    free(g_threads);
    free(g_ids);
    g_threads = NULL;
    g_ids = NULL;
}
