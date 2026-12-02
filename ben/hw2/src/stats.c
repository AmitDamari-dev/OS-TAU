/*
 * stats.c - Job turnaround statistics and stats.txt.
 *
 * Turnaround of a job = time it ends on a worker - time the dispatcher read
 * its line. So it includes the time the job waited in the queue.
 * Only worker jobs are counted (dispatcher_* lines are not jobs).
 *
 * Several workers finish jobs at the same time, so the accumulators are
 * protected by stats_mutex.
 */
#include <stdio.h>
#include <errno.h>
#include <string.h>
#include <pthread.h>
#include "hw2.h"

static pthread_mutex_t stats_mutex = PTHREAD_MUTEX_INITIALIZER;
static long long g_count = 0;
static long long g_sum = 0;
static long long g_min = 0;
static long long g_max = 0;

/* Worker: record the turnaround time of one finished job. */
void stats_add(long long turnaround_ms)
{
    pthread_mutex_lock(&stats_mutex);
    if (g_count == 0 || turnaround_ms < g_min)
        g_min = turnaround_ms;
    if (g_count == 0 || turnaround_ms > g_max)
        g_max = turnaround_ms;
    g_sum += turnaround_ms;
    g_count++;
    pthread_mutex_unlock(&stats_mutex);
}

/*
 * Dispatcher, after all workers exited: write stats.txt.
 * With no jobs at all, min/max/sum are 0 and the average is 0.000000
 * (avoids dividing by zero).
 */
int stats_write(long long total_ms)
{
    FILE *f = fopen("stats.txt", "w");
    double avg;

    if (f == NULL) {
        int saved_errno = errno;
        fprintf(stderr, "hw2: cannot create stats.txt: %s\n", strerror(saved_errno));
        return -1;
    }
    pthread_mutex_lock(&stats_mutex);   /* not strictly needed (threads joined), but cheap */
    avg = (g_count > 0) ? (double)g_sum / (double)g_count : 0.0;
    fprintf(f, "total running time: %lld milliseconds\n", total_ms);
    fprintf(f, "sum of jobs turnaround time: %lld milliseconds\n", g_sum);
    fprintf(f, "min job turnaround time: %lld milliseconds\n", g_min);
    fprintf(f, "average job turnaround time: %f milliseconds\n", avg);
    fprintf(f, "max job turnaround time: %lld milliseconds\n", g_max);
    pthread_mutex_unlock(&stats_mutex);
    fclose(f);
    return 0;
}
