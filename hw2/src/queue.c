// queue.c - FIFO work queue for pending worker jobs.
//
// Operating Systems (0512.4402), Homework 2
// Authors: Ben Kishner (211696083), Amit Damari (326631249)
//
// Callers must hold state->queue_lock around every queue operation.

#include "hw2.h"

#include <stdio.h>
#include <stdlib.h>

void queue_init(job_queue_t *q) {
    q->head = NULL;
    q->tail = NULL;
}

int queue_is_empty(const job_queue_t *q) {
    return q->head == NULL;
}

int queue_push(job_queue_t *q, const char *line, long long read_time_ms) {
    job_t *node = malloc(sizeof(job_t));
    if (node == NULL) {
        return -1;
    }

    snprintf(node->line, sizeof(node->line), "%s", line);
    node->read_time_ms = read_time_ms;
    node->next = NULL;

    if (q->tail == NULL) {
        q->head = node;
        q->tail = node;
    } else {
        q->tail->next = node;
        q->tail = node;
    }

    return 0;
}

job_t *queue_pop(job_queue_t *q) {
    if (q->head == NULL) {
        return NULL;
    }

    job_t *node = q->head;
    q->head = node->next;
    if (q->head == NULL) {
        q->tail = NULL;
    }
    node->next = NULL;

    return node;
}

void queue_destroy(job_queue_t *q) {
    job_t *curr = q->head;
    while (curr != NULL) {
        job_t *next = curr->next;
        free(curr);
        curr = next;
    }
    q->head = NULL;
    q->tail = NULL;
}
