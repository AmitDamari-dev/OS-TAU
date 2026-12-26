/*
 * common.h - helpers shared by the chat server and the chat client.
 *
 * Protocol: every message, in both directions, is one text line ending
 * with '\n'. The first line a client sends is its name.
 */
#ifndef COMMON_H
#define COMMON_H

#include <stddef.h>
#include <sys/types.h>

#define READ_SIZE 4096
#define MAX_NAME 64
#define LINE_LIMIT (16 * 1024 * 1024)
#define INVALID_NAME "server: invalid name"
#define DUPLICATE_NAME "server: name already in use"

struct line_buf {
    char *data;
    size_t start, end, scanned, capacity;
};

struct queue {
    char *data;
    size_t start, len, cap;
};

int parse_port(const char *text);
int valid_name(const char *name);
long long now_ms(void);
int enqueue(struct queue *q, const char *line);
int flush_output(struct queue *q, int sock);
int send_all(int sock, const char *data, size_t len);

void lb_init(struct line_buf *lb);
void lb_free(struct line_buf *lb);
ssize_t lb_fill(struct line_buf *lb, int fd);

/* The returned line belongs to the buffer until the next fill. */
char *lb_next_line(struct line_buf *lb);

#endif
