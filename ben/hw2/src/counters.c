/*
 * counters.c - Counter files (countxx.txt) on disk.
 */
#include <stdio.h>
#include <errno.h>
#include <string.h>
#include "hw2.h"

/*
 * Create count00.txt .. count<N-1>.txt, each holding the single line "0".
 * Returns 0 on success, -1 on failure (an error message is printed).
 */
int counters_init(int num_counters)
{
    char name[32];
    int i;

    for (i = 0; i < num_counters; i++) {
        FILE *f;

        snprintf(name, sizeof(name), "count%02d.txt", i);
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
