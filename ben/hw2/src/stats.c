/*
 * stats.c - turnaround statistics, written to stats.txt at the end.
 *
 * As defined in the assignment, a job's turnaround time is from the moment
 * the dispatcher read its line until a worker finished it, so the time it
 * waited in the queue is included. Only worker lines are jobs.
 *
 * Many workers can finish jobs at the same moment, so sum/min/max/count
 * are updated under stats_mutex.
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

/* Worker: add one finished job */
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
 * Dispatcher, after all workers exited. Format as in the assignment
 * (%lld for times, %f for the average). If there were no jobs at all
 * everything is 0, so we don't divide by zero.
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
    pthread_mutex_lock(&stats_mutex);   /* workers are already joined, but it doesn't hurt */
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
