// hw2.c - dispatcher, timing helpers, stats output, and program entry point.
//
// Operating Systems (0512.4402), Homework 2
// Authors: Ben Kishner (211696083), Amit Damari (326631249)

#include "hw2.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

long long elapsed_ms(const struct timespec *start) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);

    long long sec = (long long)(now.tv_sec - start->tv_sec);
    long long nsec = (long long)(now.tv_nsec - start->tv_nsec);
    if (nsec < 0) {
        sec--;
        nsec += 1000000000LL;
    }

    long long ms = sec * 1000LL + nsec / 1000000LL;
    return ms < 0 ? 0 : ms;
}

void sleep_ms(long long ms) {
    if (ms <= 0) {
        return;
    }

    struct timespec req;
    req.tv_sec = ms / 1000LL;
    req.tv_nsec = (ms % 1000LL) * 1000000LL;

    // Resume sleeping if interrupted by a signal
    while (nanosleep(&req, &req) == -1 && errno == EINTR) {
    }
}

static int parse_int(const char *s, int *out) {
    if (s == NULL || *s == '\0') {
        return -1;
    }

    char *end = NULL;
    errno = 0;
    long val = strtol(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0' || val < INT_MIN || val > INT_MAX) {
        return -1;
    }

    *out = (int)val;
    return 0;
}

static void wait_for_pending_jobs(hw2_state_t *state) {
    pthread_mutex_lock(&state->queue_lock);
    while (state->pending_jobs > 0) {
        pthread_cond_wait(&state->done_cond, &state->queue_lock);
    }
    pthread_mutex_unlock(&state->queue_lock);
}

static int write_stats(const hw2_state_t *state, long long total_ms) {
    FILE *fp = fopen("stats.txt", "w");
    if (fp == NULL) {
        perror("fopen");
        return -1;
    }

    long long sum = state->stats.total_turnaround_ms;
    long long min_t = state->stats.min_turnaround_ms;
    long long max_t = state->stats.max_turnaround_ms;
    long long count = state->stats.completed_jobs;
    double avg = 0.0;

    if (count > 0) {
        avg = (double)sum / (double)count;
    } else {
        min_t = 0;
        max_t = 0;
    }

    fprintf(fp, "total running time: %lld milliseconds\n", total_ms);
    fprintf(fp, "sum of jobs turnaround time: %lld milliseconds\n", sum);
    fprintf(fp, "min job turnaround time: %lld milliseconds\n", min_t);
    fprintf(fp, "average job turnaround time: %f milliseconds\n", avg);
    fprintf(fp, "max job turnaround time: %lld milliseconds\n", max_t);

    fclose(fp);
    return 0;
}

static int init_state(hw2_state_t *state, int num_threads, int num_counters, int log_enabled) {
    memset(state, 0, sizeof(*state));
    state->num_threads = num_threads;
    state->num_counters = num_counters;
    state->log_enabled = log_enabled;
    clock_gettime(CLOCK_MONOTONIC, &state->start_time);

    queue_init(&state->queue);

    int q_ok = (pthread_mutex_init(&state->queue_lock, NULL) == 0);
    int w_ok = (pthread_cond_init(&state->work_cond, NULL) == 0);
    int d_ok = (pthread_cond_init(&state->done_cond, NULL) == 0);
    int s_ok = (pthread_mutex_init(&state->stats.lock, NULL) == 0);
    int l_ok = (pthread_mutex_init(&state->log_lock, NULL) == 0);

    if (!q_ok || !w_ok || !d_ok || !s_ok || !l_ok) {
        fprintf(stderr, "hw2: failed to initialize sync primitives\n");
        if (q_ok) pthread_mutex_destroy(&state->queue_lock);
        if (w_ok) pthread_cond_destroy(&state->work_cond);
        if (d_ok) pthread_cond_destroy(&state->done_cond);
        if (s_ok) pthread_mutex_destroy(&state->stats.lock);
        if (l_ok) pthread_mutex_destroy(&state->log_lock);
        return -1;
    }

    if (counters_init(state) != 0) {
        pthread_mutex_destroy(&state->queue_lock);
        pthread_cond_destroy(&state->work_cond);
        pthread_cond_destroy(&state->done_cond);
        pthread_mutex_destroy(&state->stats.lock);
        pthread_mutex_destroy(&state->log_lock);
        return -1;
    }

    return 0;
}

static void destroy_state(hw2_state_t *state) {
    queue_destroy(&state->queue);
    counters_destroy(state);
    pthread_mutex_destroy(&state->queue_lock);
    pthread_cond_destroy(&state->work_cond);
    pthread_cond_destroy(&state->done_cond);
    pthread_mutex_destroy(&state->stats.lock);
    pthread_mutex_destroy(&state->log_lock);
}

int main(int argc, char **argv) {
    if (argc != 5) {
        fprintf(stderr, "Usage: %s cmdfile.txt num_threads num_counters log_enabled\n", argv[0]);
        return 1;
    }

    int num_threads = 0;
    int num_counters = 0;
    int log_enabled = 0;

    if (parse_int(argv[2], &num_threads) != 0 || num_threads < 0 || num_threads > MAX_THREADS ||
        parse_int(argv[3], &num_counters) != 0 || num_counters < 0 || num_counters > MAX_COUNTERS ||
        parse_int(argv[4], &log_enabled) != 0 || (log_enabled != 0 && log_enabled != 1)) {
        fprintf(stderr, "hw2: invalid command line arguments\n");
        return 1;
    }

    FILE *cmd_fp = fopen(argv[1], "r");
    if (cmd_fp == NULL) {
        perror("fopen");
        return 1;
    }

    hw2_state_t state;
    if (init_state(&state, num_threads, num_counters, log_enabled) != 0) {
        fclose(cmd_fp);
        return 1;
    }

    FILE *dispatcher_log = NULL;
    if (log_enabled) {
        dispatcher_log = fopen("dispatcher.txt", "w");
        if (dispatcher_log == NULL) {
            perror("fopen");
            fclose(cmd_fp);
            destroy_state(&state);
            return 1;
        }

        // Pre-create thread logs serially so we never hold 4096 open FDs at once
        for (int i = 0; i < num_threads; i++) {
            char log_name[32];
            snprintf(log_name, sizeof(log_name), "thread%02d.txt", i);
            FILE *tfp = fopen(log_name, "w");
            if (tfp == NULL) {
                perror("fopen");
                fclose(dispatcher_log);
                fclose(cmd_fp);
                destroy_state(&state);
                return 1;
            }
            fclose(tfp);
        }
    }

    pthread_t *threads = NULL;
    worker_arg_t *worker_args = NULL;
    if (num_threads > 0) {
        threads = malloc((size_t)num_threads * sizeof(pthread_t));
        worker_args = malloc((size_t)num_threads * sizeof(worker_arg_t));
        if (threads == NULL || worker_args == NULL) {
            fprintf(stderr, "hw2: out of memory\n");
            free(threads);
            free(worker_args);
            if (dispatcher_log != NULL) {
                fclose(dispatcher_log);
            }
            fclose(cmd_fp);
            destroy_state(&state);
            return 1;
        }

        for (int i = 0; i < num_threads; i++) {
            worker_args[i].id = i;
            worker_args[i].state = &state;
            if (pthread_create(&threads[i], NULL, worker_main, &worker_args[i]) != 0) {
                fprintf(stderr, "hw2: pthread_create failed at thread %d\n", i);
                pthread_mutex_lock(&state.queue_lock);
                state.shutdown = 1;
                pthread_cond_broadcast(&state.work_cond);
                pthread_mutex_unlock(&state.queue_lock);
                for (int j = 0; j < i; j++) {
                    pthread_join(threads[j], NULL);
                }
                free(threads);
                free(worker_args);
                if (dispatcher_log != NULL) {
                    fclose(dispatcher_log);
                }
                fclose(cmd_fp);
                destroy_state(&state);
                return 1;
            }
        }
    }

    char line[MAX_LINE_LEN + 4];
    while (fgets(line, sizeof(line), cmd_fp) != NULL) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
            line[--len] = '\0';
        }

        // Skip empty or whitespace-only lines
        char *p = line;
        while (*p != '\0' && isspace((unsigned char)*p)) {
            p++;
        }
        if (*p == '\0') {
            continue;
        }

        long long read_ms = elapsed_ms(&state.start_time);
        if (dispatcher_log != NULL) {
            fprintf(dispatcher_log, "TIME %lld: read cmd line: %s\n", read_ms, line);
            fflush(dispatcher_log);
        }

        char cmd[64];
        if (sscanf(p, "%63s", cmd) != 1) {
            continue;
        }

        if (strcmp(cmd, "dispatcher_msleep") == 0) {
            long long ms = 0;
            if (sscanf(p, "%63s %lld", cmd, &ms) == 2) {
                sleep_ms(ms);
            }
        } else if (strcmp(cmd, "dispatcher_wait") == 0) {
            wait_for_pending_jobs(&state);
        } else if (strcmp(cmd, "worker") == 0) {
            if (num_threads == 0) {
                fprintf(stderr, "hw2: cannot run worker job with 0 threads\n");
                continue;
            }
            pthread_mutex_lock(&state.queue_lock);
            if (queue_push(&state.queue, line, read_ms) == 0) {
                state.pending_jobs++;
                pthread_cond_signal(&state.work_cond);
            } else {
                fprintf(stderr, "hw2: failed to enqueue job\n");
            }
            pthread_mutex_unlock(&state.queue_lock);
        }
    }

    fclose(cmd_fp);

    // Wait for all queued jobs to finish before waking threads to exit
    wait_for_pending_jobs(&state);

    pthread_mutex_lock(&state.queue_lock);
    state.shutdown = 1;
    pthread_cond_broadcast(&state.work_cond);
    pthread_mutex_unlock(&state.queue_lock);

    for (int i = 0; i < num_threads; i++) {
        pthread_join(threads[i], NULL);
    }

    long long total_ms = elapsed_ms(&state.start_time);
    write_stats(&state, total_ms);

    if (dispatcher_log != NULL) {
        fclose(dispatcher_log);
    }
    free(threads);
    free(worker_args);
    destroy_state(&state);

    return 0;
}
