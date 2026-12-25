/*
 * common.c - helpers shared by the chat server and the chat client.
 */
#include "common.h"

#include <errno.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

int send_all(int sock, const char *data, size_t len)
{
    /* send() may accept only part of the data, so loop until all is sent */
    while (len > 0) {
        /* MSG_NOSIGNAL: if the peer is gone, return an error instead of
         * killing our process with SIGPIPE */
        ssize_t n = send(sock, data, len, MSG_NOSIGNAL);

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
    lb->len = 0;
}

ssize_t lb_fill(struct line_buf *lb, int fd)
{
    ssize_t n;

    /* append after the bytes that are already waiting in the buffer */
    do {
        n = read(fd, lb->data + lb->len, sizeof(lb->data) - lb->len);
    } while (n < 0 && errno == EINTR);

    if (n > 0)
        lb->len += (size_t)n;
    return n;
}

int lb_next_line(struct line_buf *lb, char out[MAX_LINE + 1])
{
    char  *newline = memchr(lb->data, '\n', lb->len);
    size_t line_len;            /* length of the line without '\n' */
    size_t used;                /* bytes to remove from the buffer */

    if (newline != NULL) {
        line_len = (size_t)(newline - lb->data);
        used = line_len + 1;
    } else if (lb->len == sizeof(lb->data)) {
        /* The buffer is full and has no '\n': the line is too long.
         * Hand it over in pieces, so the buffer never gets stuck. */
        line_len = MAX_LINE;
        used = MAX_LINE;
    } else {
        return 0;               /* the rest of the line has not arrived */
    }

    memcpy(out, lb->data, line_len);
    out[line_len] = '\0';

    /* move the remaining bytes to the start of the buffer */
    lb->len -= used;
    memmove(lb->data, lb->data + used, lb->len);
    return 1;
}
