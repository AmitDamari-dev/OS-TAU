/*
 * test_counters.c - Stress test for counter_add() (stage 3).
 *
 * T threads each do N increments on the shared counter 0, then N decrements
 * and N/2 increments on their own counter (1 + t). Expected final values:
 *   count00.txt = T * N
 *   count01..   = -N + N/2 = -N/2   (crosses 0, so file text gets shorter
 *                                    and longer: tests the ftruncate)
 *
 * Build with -DNO_LOCK to see what happens without the mutex.
 */
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include "../src/hw2.h"

#ifdef NO_LOCK
/* Racy version: same read-modify-write, no mutex. For demonstration only. */
static int racy_add(int idx, long long delta)
{
    char name[32];
    long long v;
    FILE *f;

    snprintf(name, sizeof(name), "count%02d.txt", idx);
    f = fopen(name, "r+");
    if (f == NULL || fscanf(f, "%lld", &v) != 1)
        return -1;
    rewind(f);
    fprintf(f, "%lld\n", v + delta);
    fclose(f);
    return 0;
}
#define ADD racy_add
#else
#define ADD counter_add
#endif

static int g_n;

static void *worker(void *arg)
{
    int t = (int)(long)arg;
    int i;

    for (i = 0; i < g_n; i++)
        ADD(0, +1);
    for (i = 0; i < g_n; i++)
        ADD(1 + t, -1);
    for (i = 0; i < g_n / 2; i++)
        ADD(1 + t, +1);
    return NULL;
}

static long long read_counter(int idx)
{
    char name[32];
    long long v = 0;
    FILE *f;

    snprintf(name, sizeof(name), "count%02d.txt", idx);
    f = fopen(name, "r");
    if (f != NULL) {
        if (fscanf(f, "%lld", &v) != 1)
            v = -999999;
        fclose(f);
    }
    return v;
}

int main(int argc, char *argv[])
{
    int T = (argc > 1) ? atoi(argv[1]) : 8;
    pthread_t th[64];
    int t, ok = 1;

    g_n = (argc > 2) ? atoi(argv[2]) : 200;
    if (T < 1 || T > 64) {
        fprintf(stderr, "threads must be 1..64\n");
        return 2;
    }
    if (counters_init(1 + T) != 0)
        return 2;

    for (t = 0; t < T; t++)
        pthread_create(&th[t], NULL, worker, (void *)(long)t);
    for (t = 0; t < T; t++)
        pthread_join(th[t], NULL);

    printf("count00 = %lld (expected %lld)\n", read_counter(0), (long long)T * g_n);
    if (read_counter(0) != (long long)T * g_n)
        ok = 0;
    for (t = 0; t < T; t++) {
        if (read_counter(1 + t) != -(long long)(g_n - g_n / 2)) {
            printf("count%02d = %lld (expected %lld)\n", 1 + t, read_counter(1 + t),
                   -(long long)(g_n - g_n / 2));
            ok = 0;
        }
    }
    printf("%s\n", ok ? "PASS" : "FAIL");
    counters_cleanup();
    return ok ? 0 : 1;
}
