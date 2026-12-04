/*
 * queue.c - the shared job queue between the dispatcher and the workers.
 *
 * Everything here is protected by one mutex, q_mutex:
 *   head/tail      FIFO list of jobs that no worker has taken yet
 *   pending        jobs that were queued and have not FINISHED yet
 *                  (waiting in the queue + currently running).
 *                  It goes down only when a worker finishes a job, not when
 *                  it takes it. Otherwise dispatcher_wait could return while
 *                  jobs are still running, which the assignment forbids.
 *   shutting_down  set once at the end so idle workers can exit
 *
 * The assignment forbids busy waiting, so threads that have nothing to do
 * sleep on a condition variable:
 *   cv_not_empty   workers wait here while the queue is empty
 *   cv_all_done    the dispatcher waits here (dispatcher_wait) while pending > 0
 *
 * Each wait is in a while loop and not an if: a thread can wake up without
 * a signal (spurious wakeup), or another worker may grab the job before
 * this one gets the mutex back. So the condition must be checked again.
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

/* Dispatcher: add a job to the end of the queue */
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
    pthread_cond_signal(&cv_not_empty);     /* one new job, one worker is enough */
    pthread_mutex_unlock(&q_mutex);
}

/*
 * Worker: take the next job, or sleep until there is one.
 * Returns NULL only at shutdown, and shutdown happens only after the queue
 * is empty, so no job is ever left behind.
 */
job_t *queue_pop(void)
{
    job_t *job;

    pthread_mutex_lock(&q_mutex);
    while (head == NULL && !shutting_down)
        pthread_cond_wait(&cv_not_empty, &q_mutex);   /* unlocks q_mutex while sleeping */

    job = head;
    if (job != NULL) {
        head = job->next;
        if (head == NULL)
            tail = NULL;
    }
    pthread_mutex_unlock(&q_mutex);
    return job;
}

/* Worker: called after a job is completely done (including its log and stats) */
void queue_job_done(void)
{
    pthread_mutex_lock(&q_mutex);
    pending--;
    if (pending == 0)
        pthread_cond_broadcast(&cv_all_done);
    pthread_mutex_unlock(&q_mutex);
}

/* Dispatcher: used for dispatcher_wait and at the end of the file */
void queue_wait_all(void)
{
    pthread_mutex_lock(&q_mutex);
    while (pending > 0)
        pthread_cond_wait(&cv_all_done, &q_mutex);
    pthread_mutex_unlock(&q_mutex);
}

/* Dispatcher: end of the run, no more jobs will come */
void queue_shutdown(void)
{
    pthread_mutex_lock(&q_mutex);
    shutting_down = 1;
    /* broadcast and not signal: ALL sleeping workers must wake up and exit,
     * otherwise pthread_join would wait forever for the ones still asleep */
    pthread_cond_broadcast(&cv_not_empty);
    pthread_mutex_unlock(&q_mutex);
}
