/*
 * worker.c - Worker threads.
 *
 * All num_threads workers are created once, at init, and live until the end
 * of the run. A worker with no job sleeps inside queue_pop().
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <pthread.h>
#include "hw2.h"

/* Small stacks so that 4096 threads fit easily (default is 8MB each). */
#define WORKER_STACK_SIZE (256 * 1024)

static pthread_t *g_threads = NULL;
static int *g_ids = NULL;
static int g_num_started = 0;
static int g_log_enabled = 0;

/* Execute a single basic command. */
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
 * Execute a whole job: the commands before "repeat" once, then the commands
 * after it repeat_count times (see parsed_line_t in hw2.h).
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
 * Thread entry point. arg points to this worker's number (0..num_threads-1).
 *
 * The log file threadXX.txt belongs to this thread only, so writing to it
 * needs no locking.
 */
static void *worker_main(void *arg)
{
    int id = *(int *)arg;
    FILE *log = NULL;
    job_t *job;

    if (g_log_enabled) {
        char name[32];

        snprintf(name, sizeof(name), "thread%02d.txt", id);
        log = fopen(name, "w");
        if (log == NULL) {
            int saved_errno = errno;
            fprintf(stderr, "hw2: cannot create %s: %s\n", name, strerror(saved_errno));
        }
    }

    while ((job = queue_pop()) != NULL) {
        long long end;

        if (log != NULL)
            fprintf(log, "TIME %lld: START job %s\n", elapsed_ms(), job->line);

        run_job(&job->parsed);

        end = elapsed_ms();
        if (log != NULL)
            fprintf(log, "TIME %lld: END job %s\n", end, job->line);
        stats_add(end - job->read_time_ms);

        free(job);
        queue_job_done();       /* only now may dispatcher_wait return */
    }

    if (log != NULL)
        fclose(log);
    return NULL;
}

/*
 * Create cfg->num_threads workers. Returns 0 on success. On failure, the
 * workers already created keep running; the caller must still shut down
 * the queue and call workers_join().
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
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, WORKER_STACK_SIZE);

    for (i = 0; i < cfg->num_threads; i++) {
        g_ids[i] = i;
        rc = pthread_create(&g_threads[i], &attr, worker_main, &g_ids[i]);
        if (rc != 0) {
            /* pthread functions return the error code instead of setting errno */
            fprintf(stderr, "hw2: pthread_create #%d failed: %s\n", i, strerror(rc));
            pthread_attr_destroy(&attr);
            return -1;
        }
        g_num_started++;
    }
    pthread_attr_destroy(&attr);
    return 0;
}

/* Wait for every started worker to exit, then free the bookkeeping. */
void workers_join(void)
{
    int i;

    for (i = 0; i < g_num_started; i++)
        pthread_join(g_threads[i], NULL);
    free(g_threads);
    free(g_ids);
    g_threads = NULL;
    g_ids = NULL;
}
