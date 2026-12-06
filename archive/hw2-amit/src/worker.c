// worker.c - worker thread loop and basic command execution.
//
// Operating Systems (0512.4402), Homework 2
// Authors: Ben Kishner (211696083), Amit Damari (326631249)

#include "hw2.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_CMDS 512

static void run_basic_cmd(hw2_state_t *state, const char *cmd) {
    char op[32];
    long long val = 0;

    if (sscanf(cmd, "%31s %lld", op, &val) < 2) {
        return;
    }

    if (strcmp(op, "msleep") == 0) {
        sleep_ms(val);
    } else if (strcmp(op, "increment") == 0) {
        counter_update(state, val, 1);
    } else if (strcmp(op, "decrement") == 0) {
        counter_update(state, val, -1);
    }
}

static void execute_job(hw2_state_t *state, const char *line) {
    // Work on a local copy so job->line stays intact for END logging
    char buf[MAX_LINE_LEN + 1];
    snprintf(buf, sizeof(buf), "%s", line);

    char *p = buf;
    while (*p != '\0' && isspace((unsigned char)*p)) {
        p++;
    }

    // Skip the "worker" prefix token
    if (strncmp(p, "worker", 6) == 0 &&
        (p[6] == '\0' || isspace((unsigned char)p[6]))) {
        p += 6;
    }

    // Split on ';' using strtok_r because multiple workers run at once
    char *cmds[MAX_CMDS];
    int num_cmds = 0;
    char *saveptr = NULL;
    char *tok = strtok_r(p, ";", &saveptr);
    while (tok != NULL && num_cmds < MAX_CMDS) {
        cmds[num_cmds++] = tok;
        tok = strtok_r(NULL, ";", &saveptr);
    }

    for (int i = 0; i < num_cmds; i++) {
        char op[32];
        long long count = 0;

        if (sscanf(cmds[i], "%31s %lld", op, &count) == 2 &&
            strcmp(op, "repeat") == 0) {
            // Repeat everything after this command 'count' times
            if (i + 1 < num_cmds) {
                for (long long r = 0; r < count; r++) {
                    for (int j = i + 1; j < num_cmds; j++) {
                        run_basic_cmd(state, cmds[j]);
                    }
                }
            }
            break;
        }

        run_basic_cmd(state, cmds[i]);
    }
}

static void record_stats(hw2_state_t *state, long long turnaround_ms) {
    pthread_mutex_lock(&state->stats.lock);

    if (state->stats.completed_jobs == 0) {
        state->stats.min_turnaround_ms = turnaround_ms;
        state->stats.max_turnaround_ms = turnaround_ms;
    } else {
        if (turnaround_ms < state->stats.min_turnaround_ms) {
            state->stats.min_turnaround_ms = turnaround_ms;
        }
        if (turnaround_ms > state->stats.max_turnaround_ms) {
            state->stats.max_turnaround_ms = turnaround_ms;
        }
    }

    state->stats.total_turnaround_ms += turnaround_ms;
    state->stats.completed_jobs++;

    pthread_mutex_unlock(&state->stats.lock);
}

static void write_worker_log(hw2_state_t *state, int id, const char *tag,
                             long long time_ms, const char *job_line) {
    char log_name[32];
    snprintf(log_name, sizeof(log_name), "thread%02d.txt", id);

    // Open-append-close under log_lock so 4096 threads never hit ulimit -n
    pthread_mutex_lock(&state->log_lock);
    FILE *fp = fopen(log_name, "a");
    if (fp != NULL) {
        fprintf(fp, "TIME %lld: %s job %s\n", time_ms, tag, job_line);
        fclose(fp);
    } else {
        perror("fopen");
    }
    pthread_mutex_unlock(&state->log_lock);
}

void *worker_main(void *arg) {
    worker_arg_t *warg = (worker_arg_t *)arg;
    int id = warg->id;
    hw2_state_t *state = warg->state;

    while (1) {
        pthread_mutex_lock(&state->queue_lock);

        // Sleep until a job arrives or shutdown is signaled
        while (queue_is_empty(&state->queue) && !state->shutdown) {
            pthread_cond_wait(&state->work_cond, &state->queue_lock);
        }

        if (queue_is_empty(&state->queue) && state->shutdown) {
            pthread_mutex_unlock(&state->queue_lock);
            break;
        }

        job_t *job = queue_pop(&state->queue);
        pthread_mutex_unlock(&state->queue_lock);

        if (state->log_enabled) {
            write_worker_log(state, id, "START",
                             elapsed_ms(&state->start_time), job->line);
        }

        execute_job(state, job->line);

        long long end_ms = elapsed_ms(&state->start_time);
        if (state->log_enabled) {
            write_worker_log(state, id, "END", end_ms, job->line);
        }

        // Record stats before waking dispatcher_wait so stats.txt sees all jobs
        record_stats(state, end_ms - job->read_time_ms);
        free(job);

        pthread_mutex_lock(&state->queue_lock);
        state->pending_jobs--;
        if (state->pending_jobs == 0) {
            pthread_cond_signal(&state->done_cond);
        }
        pthread_mutex_unlock(&state->queue_lock);
    }

    return NULL;
}
