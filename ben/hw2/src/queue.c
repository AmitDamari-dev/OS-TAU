/*
 * queue.c - The shared work queue between the dispatcher and the workers.
 *
 * Shared state (all protected by q_mutex):
 *   head/tail      FIFO list of jobs not yet picked up by a worker
 *   pending        jobs queued OR running. Incremented by the dispatcher on
 *                  push, decremented by a worker only when the job FINISHES.
 *                  (If it were decremented on pop, dispatcher_wait could
 *                  return while jobs are still running.)
 *   shutting_down  set once, at the end, to release idle workers
 *
 * Condition variables (nobody busy-waits; a waiting thread sleeps):
 *   cv_not_empty   workers sleep here while the queue is empty
 *   cv_all_done    the dispatcher sleeps here while pending > 0
 *
 * Every wait is inside a while loop that re-checks its condition, because
 * pthread_cond_wait may wake up spuriously, and because another worker may
 * have taken the job between the signal and this thread re-acquiring the lock.
 */
#include <stddef.h>
#include <pthread.h>
#include "hw2.h"

static pthread_mutex_t q_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv_not_empty = PTHREAD_COND_INITIALIZER;
static pthread_cond_t cv_all_done = PTHREAD_COND_INITIALIZER;

static job_t *head = NULL;
static job_t *tail = NULL;
static long pending = 0;
static int shutting_down = 0;

/* Dispatcher: append a job and wake one sleeping worker. */
void queue_push(job_t *job)
{
    job->next = NULL;
    pthread_mutex_lock(&q_mutex);
    if (tail == NULL)
        head = job;
    else
        tail->next = job;
    tail = job;
    pending++;
    pthread_cond_signal(&cv_not_empty);     /* one job -> wake one worker */
    pthread_mutex_unlock(&q_mutex);
}

/*
 * Worker: take the next job, sleeping while there is none.
 * Returns NULL only when shutting down and the queue is empty.
 */
job_t *queue_pop(void)
{
    job_t *job;

    pthread_mutex_lock(&q_mutex);
    while (head == NULL && !shutting_down)
        pthread_cond_wait(&cv_not_empty, &q_mutex);   /* releases q_mutex while asleep */

    job = head;
    if (job != NULL) {
        head = job->next;
        if (head == NULL)
            tail = NULL;
    }
    pthread_mutex_unlock(&q_mutex);
    return job;
}

/* Worker: a job has completely finished. */
void queue_job_done(void)
{
    pthread_mutex_lock(&q_mutex);
    pending--;
    if (pending == 0)
        pthread_cond_broadcast(&cv_all_done);
    pthread_mutex_unlock(&q_mutex);
}

/* Dispatcher: sleep until every queued job has finished (dispatcher_wait). */
void queue_wait_all(void)
{
    pthread_mutex_lock(&q_mutex);
    while (pending > 0)
        pthread_cond_wait(&cv_all_done, &q_mutex);
    pthread_mutex_unlock(&q_mutex);
}

/* Dispatcher: no more jobs will come. Wake ALL idle workers so they exit. */
void queue_shutdown(void)
{
    pthread_mutex_lock(&q_mutex);
    shutting_down = 1;
    pthread_cond_broadcast(&cv_not_empty);  /* broadcast: every worker must see it */
    pthread_mutex_unlock(&q_mutex);
}
