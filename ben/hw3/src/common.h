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

/* Longest line we handle in one piece, not counting the '\n'. */
#define MAX_LINE 4096

/* Bytes that were read from a descriptor but not yet handled as lines. */
struct line_buf {
    char   data[MAX_LINE + 1];
    size_t len;                 /* number of valid bytes in data */
};

/* Send exactly len bytes. Returns 0 on success, -1 on error. */
int send_all(int sock, const char *data, size_t len);

/* Make the buffer empty. */
void lb_init(struct line_buf *lb);

/*
 * Do one read() from fd into the free space of the buffer.
 * Returns the number of bytes read, 0 on end of file, -1 on error.
 * Call lb_next_line() until it returns 0 before calling this again.
 */
ssize_t lb_fill(struct line_buf *lb, int fd);

/*
 * Take the next complete line out of the buffer. It is copied to out
 * without the '\n' and with a terminating '\0'.
 * Returns 1 if a line was copied, 0 if there is no complete line yet.
 */
int lb_next_line(struct line_buf *lb, char out[MAX_LINE + 1]);

#endif
