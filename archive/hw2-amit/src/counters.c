// counters.c - disk-backed counter files (count00.txt .. count99.txt).
//
// Operating Systems (0512.4402), Homework 2
// Authors: Ben Kishner (211696083), Amit Damari (326631249)

#include "hw2.h"

#include <stdio.h>

static void counter_filename(int index, char *buf, size_t size) {
    snprintf(buf, size, "count%02d.txt", index);
}

int counters_init(hw2_state_t *state) {
    char path[32];

    for (int i = 0; i < state->num_counters; i++) {
        if (pthread_mutex_init(&state->counter_locks[i], NULL) != 0) {
            fprintf(stderr, "hw2: failed to init mutex for counter %d\n", i);
            for (int j = 0; j < i; j++) {
                pthread_mutex_destroy(&state->counter_locks[j]);
            }
            return -1;
        }

        counter_filename(i, path, sizeof(path));
        FILE *fp = fopen(path, "w");
        if (fp == NULL) {
            perror("fopen");
            for (int j = 0; j <= i; j++) {
                pthread_mutex_destroy(&state->counter_locks[j]);
            }
            return -1;
        }

        fprintf(fp, "%lld\n", 0LL);
        fclose(fp);
    }

    return 0;
}

void counters_destroy(hw2_state_t *state) {
    for (int i = 0; i < state->num_counters; i++) {
        pthread_mutex_destroy(&state->counter_locks[i]);
    }
}

int counter_update(hw2_state_t *state, long long index, long long delta) {
    if (index < 0 || index >= state->num_counters) {
        fprintf(stderr, "hw2: counter index %lld out of range\n", index);
        return -1;
    }

    int idx = (int)index;
    char path[32];
    counter_filename(idx, path, sizeof(path));

    // Lock only this counter so other counters can still run in parallel
    pthread_mutex_lock(&state->counter_locks[idx]);

    FILE *fp = fopen(path, "r");
    if (fp == NULL) {
        perror("fopen");
        pthread_mutex_unlock(&state->counter_locks[idx]);
        return -1;
    }

    long long val = 0;
    if (fscanf(fp, "%lld", &val) != 1) {
        fprintf(stderr, "hw2: failed to read %s\n", path);
        fclose(fp);
        pthread_mutex_unlock(&state->counter_locks[idx]);
        return -1;
    }
    fclose(fp);

    val += delta;

    // Reopen with "w" to truncate old digits (e.g. 10 -> 9)
    fp = fopen(path, "w");
    if (fp == NULL) {
        perror("fopen");
        pthread_mutex_unlock(&state->counter_locks[idx]);
        return -1;
    }

    fprintf(fp, "%lld\n", val);
    fclose(fp);

    pthread_mutex_unlock(&state->counter_locks[idx]);
    return 0;
}
