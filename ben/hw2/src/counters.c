/*
 * counters.c - Counter files (countxx.txt) on disk.
 *
 * Every increment/decrement is a read-modify-write of a disk file:
 *     read value -> compute value+delta -> write value back
 * If two threads do this at the same time on the same file, both can read
 * the same old value and one update is lost. Each counter therefore has its
 * own mutex that makes the whole read-modify-write atomic.
 *
 * One mutex per counter (not one global lock) lets jobs that touch
 * different counters run in parallel.
 */
#include <stdio.h>
#include <errno.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include "hw2.h"

static pthread_mutex_t g_counter_lock[MAX_COUNTERS];
static int g_num_counters;

static void counter_name(int idx, char *name, size_t size)
{
    snprintf(name, size, "count%02d.txt", idx);
}

/*
 * Create count00.txt .. count<N-1>.txt, each holding the single line "0",
 * and initialize one mutex per counter.
 * Returns 0 on success, -1 on failure (an error message is printed).
 */
int counters_init(int num_counters)
{
    char name[32];
    int i;

    g_num_counters = num_counters;
    for (i = 0; i < num_counters; i++) {
        FILE *f;

        pthread_mutex_init(&g_counter_lock[i], NULL);
        counter_name(i, name, sizeof(name));
        f = fopen(name, "w");
        if (f == NULL) {
            int saved_errno = errno;
            fprintf(stderr, "hw2: cannot create %s: %s\n", name, strerror(saved_errno));
            return -1;
        }
        fprintf(f, "%lld\n", 0LL);
        fclose(f);
    }
    return 0;
}

/*
 * Add delta (+1 or -1) to counter idx, directly in its file.
 * Thread-safe. Returns 0 on success, -1 on I/O error.
 */
int counter_add(int idx, long long delta)
{
    char name[32];
    long long value;
    FILE *f;
    int rc = -1;

    counter_name(idx, name, sizeof(name));

    pthread_mutex_lock(&g_counter_lock[idx]);       /* ---- critical section ---- */

    f = fopen(name, "r+");
    if (f == NULL) {
        int saved_errno = errno;
        fprintf(stderr, "hw2: cannot open %s: %s\n", name, strerror(saved_errno));
        goto out;
    }
    if (fscanf(f, "%lld", &value) != 1) {
        fprintf(stderr, "hw2: bad content in %s\n", name);
        fclose(f);
        goto out;
    }
    value += delta;
    rewind(f);
    fprintf(f, "%lld\n", value);
    /*
     * The new text can be shorter than the old one (10 -> 9, -10 -> -9).
     * Cut the file at the current position so no old characters remain.
     */
    fflush(f);
    if (ftruncate(fileno(f), ftell(f)) != 0) {
        int saved_errno = errno;
        fprintf(stderr, "hw2: ftruncate %s: %s\n", name, strerror(saved_errno));
        fclose(f);
        goto out;
    }
    fclose(f);
    rc = 0;

out:
    pthread_mutex_unlock(&g_counter_lock[idx]);     /* ---- end critical section ---- */
    return rc;
}

/* Destroy the counter mutexes. Call once, after all worker threads exited. */
void counters_cleanup(void)
{
    int i;

    for (i = 0; i < g_num_counters; i++)
        pthread_mutex_destroy(&g_counter_lock[i]);
}
