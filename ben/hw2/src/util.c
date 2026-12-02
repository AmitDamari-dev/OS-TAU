/*
 * util.c - Time helpers.
 *
 * All times in HW2 are wall times measured from the start of the program.
 * CLOCK_MONOTONIC is used (not CLOCK_REALTIME) so that a change of the
 * system clock during the run cannot make time go backwards.
 */
#include <time.h>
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
