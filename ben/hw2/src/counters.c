/*
 * counters.c - the counter files count00.txt .. count99.txt.
 *
 * The assignment requires every increment/decrement to update the file on
 * disk directly (no keeping the value in memory). An update is
 * read -> add -> write back, so two threads updating the same counter at
 * the same time could both read 5 and both write 6, losing one update.
 * To prevent that, each counter has its own mutex around the whole update.
 * A separate mutex per counter means jobs on different counters don't
 * block each other.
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

/* Create the counter files with the value 0 and init their mutexes */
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

/* increment (delta = +1) or decrement (delta = -1) a counter in its file */
int counter_add(int idx, long long delta)
{
    char name[32];
    long long value;
    FILE *f;
    int rc = -1;

    counter_name(idx, name, sizeof(name));

    pthread_mutex_lock(&g_counter_lock[idx]);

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
     * Writing "9\n" over "10\n" leaves an extra "\n" at the end, so cut the
     * file right after what we wrote.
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
    /* single exit point, so the mutex is always released, even on errors */
    pthread_mutex_unlock(&g_counter_lock[idx]);
    return rc;
}

/* Called at the end, after all workers have exited */
void counters_cleanup(void)
{
    int i;

    for (i = 0; i < g_num_counters; i++)
        pthread_mutex_destroy(&g_counter_lock[i]);
}
