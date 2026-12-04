/*
 * util.c - time measurement and sleeping.
 *
 * All the times in the logs and in stats.txt are in milliseconds since hw2
 * started. We use CLOCK_MONOTONIC and not the wall clock, so a clock change
 * on the machine (e.g. NTP) can't make time jump or go backwards.
 */
#include <time.h>
#include <errno.h>
#include "hw2.h"

static struct timespec g_start;

/* Called first thing in main(), this is "time 0" */
void time_init(void)
{
    clock_gettime(CLOCK_MONOTONIC, &g_start);
}

long long elapsed_ms(void)
{
    struct timespec now;

    clock_gettime(CLOCK_MONOTONIC, &now);
    return (long long)(now.tv_sec - g_start.tv_sec) * 1000LL +
           (now.tv_nsec - g_start.tv_nsec) / 1000000LL;
}

/*
 * Used by both "msleep" and "dispatcher_msleep". nanosleep() blocks the
 * thread in the kernel, so sleeping costs no CPU. If a signal interrupts
 * it, it returns EINTR with the time left in rem, and we sleep again.
 * (usleep() is not available with -D_POSIX_C_SOURCE=200809L.)
 */
void msleep_ms(long long ms)
{
    struct timespec req, rem;

    req.tv_sec = (time_t)(ms / 1000);
    req.tv_nsec = (long)(ms % 1000) * 1000000L;
    while (nanosleep(&req, &rem) == -1 && errno == EINTR)
        req = rem;
}
