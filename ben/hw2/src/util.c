/*
 * util.c - Time helpers.
 *
 * All times in HW2 are wall times measured from the start of the program.
 * CLOCK_MONOTONIC is used (not CLOCK_REALTIME) so that a change of the
 * system clock during the run cannot make time go backwards.
 */
#include <time.h>
#include <errno.h>
#include "hw2.h"

static struct timespec g_start;

/* Record the program start time. Call once, first thing in main(). */
void time_init(void)
{
    clock_gettime(CLOCK_MONOTONIC, &g_start);
}

/* Milliseconds elapsed since time_init(). */
long long elapsed_ms(void)
{
    struct timespec now;

    clock_gettime(CLOCK_MONOTONIC, &now);
    return (long long)(now.tv_sec - g_start.tv_sec) * 1000LL +
           (now.tv_nsec - g_start.tv_nsec) / 1000000LL;
}

/*
 * Sleep for ms milliseconds. The thread is blocked by the kernel (no CPU
 * use). nanosleep() can return early with EINTR if a signal arrives; it then
 * stores the remaining time in rem, so we simply sleep again for the rest.
 */
void msleep_ms(long long ms)
{
    struct timespec req, rem;

    req.tv_sec = (time_t)(ms / 1000);
    req.tv_nsec = (long)(ms % 1000) * 1000000L;
    while (nanosleep(&req, &rem) == -1 && errno == EINTR)
        req = rem;
}
