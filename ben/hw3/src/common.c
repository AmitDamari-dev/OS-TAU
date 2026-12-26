/*
 * common.c - helpers shared by the chat server and the chat client.
 */
#include "common.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <stdio.h>
#include <unistd.h>

int parse_port(const char *text)
{
    long port;

    if (!*text || text[strspn(text, "0123456789")] != '\0')
        return -1;
    port = strtol(text, NULL, 10);
    return port >= 1 && port <= 65535 ? (int)port : -1;
}

int valid_name(const char *name)
{
    const unsigned char *p = (const unsigned char *)name;

    if (!*name || strlen(name) > MAX_NAME || strcmp(name, "server") == 0)
        return 0;
    for (; *p; p++)
        if (*p <= ' ' || *p == 127 || *p == ':')
            return 0;
    return 1;
}

long long now_ms(void)
{
    struct timespec t;

    if (clock_gettime(CLOCK_MONOTONIC, &t) < 0) {
        perror("clock_gettime");
        exit(1);
    }
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

int enqueue(struct queue *q, const char *line)
{
    size_t n = strlen(line), need = q->len + n + 1;
    char *p;

    if (need < q->len || need == (size_t)-1)
        return -1;
    if (q->start && need > q->cap - q->start) {
        memmove(q->data, q->data + q->start, q->len);
        q->start = 0;
    }
    if (need > q->cap - q->start) {
        size_t cap = q->cap ? q->cap : READ_SIZE;
        while (cap < need) {
            if (cap > (size_t)-1 / 2) {
                cap = need;
                break;
            }
            cap *= 2;
        }
        p = realloc(q->data, cap);
        if (p == NULL)
            return -1;
        q->data = p;
        q->cap = cap;
    }
    memcpy(q->data + q->start + q->len, line, n);
    q->data[q->start + q->len + n] = '\n';
    q->len = need;
    return 0;
}

/* Leave unsent bytes in order for the next POLLOUT. */
int flush_output(struct queue *q, int sock)
{
    ssize_t n = send(sock, q->data + q->start, q->len, MSG_DONTWAIT | MSG_NOSIGNAL);

    if (n < 0)
        return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR ? 0 : -1;
    if (n == 0) {
        errno = EPIPE;
        return -1;
    }
    q->start += (size_t)n;
    q->len -= (size_t)n;
    if (!q->len) {
        q->start = 0;
        if (q->cap > 4 * READ_SIZE) {
            free(q->data);
            *q = (struct queue){0};
        }
    }
    return 0;
}

int send_all(int sock, const char *data, size_t len)
{
    /* send() may accept only part of the data, so loop until all is sent */
    while (len > 0) {
        /* MSG_NOSIGNAL: if the peer is gone, return an error instead of
         * killing our process with SIGPIPE */
        ssize_t n = send(sock, data, len, MSG_NOSIGNAL);

        if (n == 0) {
            errno = EPIPE;
            return -1;
        }
        if (n < 0) {
            if (errno == EINTR)
                continue;       /* interrupted by a signal, try again */
            return -1;
        }
        data += n;
        len -= (size_t)n;
    }
    return 0;
}

void lb_init(struct line_buf *lb)
{
    *lb = (struct line_buf){0};
}

void lb_free(struct line_buf *lb)
{
    free(lb->data);
    lb_init(lb);
}

ssize_t lb_fill(struct line_buf *lb, int fd)
{
    ssize_t n;

    if (lb->start) {
        lb->end -= lb->start;
        lb->scanned -= lb->start;
        memmove(lb->data, lb->data + lb->start, lb->end);
        lb->start = 0;
    }
    if (!lb->end && lb->capacity > 4 * READ_SIZE)
        lb_free(lb);
    if (lb->end == lb->capacity) {
        size_t capacity = lb->capacity ? 2 * lb->capacity : READ_SIZE;
        char *data;

        if (lb->end >= LINE_LIMIT + 2) {
            errno = EMSGSIZE;
            return -1;
        }
        if (capacity > LINE_LIMIT + 2)
            capacity = LINE_LIMIT + 2;
        data = realloc(lb->data, capacity);
        if (!data)
            return -1;
        lb->data = data;
        lb->capacity = capacity;
    }
    do {
        size_t space = lb->capacity - lb->end;
        n = read(fd, lb->data + lb->end, space < READ_SIZE ? space : READ_SIZE);
    } while (n < 0 && errno == EINTR);

    if (n > 0) {
        if (memchr(lb->data + lb->end, '\0', (size_t)n)) {
            errno = EINVAL;
            return -1;
        }
        lb->end += (size_t)n;
        if (lb->end > LINE_LIMIT) {
            char *nl = memchr(lb->data, '\n', lb->end);
            if (nl) {
                size_t len = (size_t)(nl - lb->data);
                if (len > 0 && nl[-1] == '\r')
                    len--;
                if (len > LINE_LIMIT) {
                    errno = EMSGSIZE;
                    return -1;
                }
            } else if (lb->end > LINE_LIMIT + 1 || lb->data[LINE_LIMIT] != '\r') {
                errno = EMSGSIZE;
                return -1;
            }
        }
    }
    return n;
}

char *lb_next_line(struct line_buf *lb)
{
    char *line, *newline;

    if (lb->scanned == lb->end)
        return NULL;
    newline = memchr(lb->data + lb->scanned, '\n', lb->end - lb->scanned);
    if (!newline) {
        lb->scanned = lb->end;
        return NULL;
    }
    line = lb->data + lb->start;
    lb->start = lb->scanned = (size_t)(newline - lb->data) + 1;
    if (newline > line && newline[-1] == '\r')
        newline--;
    *newline = '\0';
    return line;
}
