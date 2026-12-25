/*
 * hw3client.c - chat client.
 * Usage: hw3client addr port name
 *
 * poll() waits on the keyboard and on the server together, so incoming
 * messages are displayed even while the user is in the middle of a line.
 */
#include "common.h"

#include <errno.h>
#include <netdb.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

/* Connect to the server. Returns the socket, or -1 on error. */
static int connect_to_server(const char *addr, const char *port)
{
    struct addrinfo hints, *list, *ai;
    int sock = -1;
    int err;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    /* accepts both an IP address and a host name like "localhost" */
    err = getaddrinfo(addr, port, &hints, &list);
    if (err != 0) {
        fprintf(stderr, "%s: %s\n", addr, gai_strerror(err));
        return -1;
    }

    /* a host name can have several addresses, take the first that works */
    for (ai = list; ai != NULL; ai = ai->ai_next) {
        sock = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (sock < 0)
            continue;
        if (connect(sock, ai->ai_addr, ai->ai_addrlen) == 0)
            break;
        close(sock);
        sock = -1;
    }
    if (sock < 0)
        perror("connect");
    freeaddrinfo(list);
    return sock;
}

/* Send one line, adding the '\n' that ends every message. */
static int send_line(int sock, const char *line)
{
    char out[MAX_LINE + 2];
    int len = snprintf(out, sizeof(out), "%s\n", line);

    return send_all(sock, out, (size_t)len);
}

/*
 * Read what the user typed and send every complete line.
 * Returns 1 to go on, 0 if the user wants to exit, -1 on error.
 */
static int handle_keyboard(int sock, struct line_buf *keyboard)
{
    char line[MAX_LINE + 1];

    /* read() and not fgets(): fgets() may keep extra lines in its own
     * buffer, where poll() cannot see them */
    if (lb_fill(keyboard, STDIN_FILENO) <= 0)
        return 0;               /* Ctrl+D, or the end of an input file */

    while (lb_next_line(keyboard, line)) {
        if (send_line(sock, line) < 0) {
            perror("send");
            return -1;
        }
        if (strcmp(line, "!exit") == 0)
            return 0;           /* it was already sent like any message */
    }
    return 1;
}

int main(int argc, char **argv)
{
    struct pollfd fds[2];       /* 0 is the server, 1 is the keyboard */
    struct line_buf keyboard;
    char incoming[MAX_LINE];
    int exiting = 0;
    int sock;

    if (argc != 4) {
        fprintf(stderr, "usage: %s addr port name\n", argv[0]);
        return 1;
    }
    if (strlen(argv[3]) > MAX_LINE) {
        fprintf(stderr, "name is too long\n");
        return 1;
    }

    sock = connect_to_server(argv[1], argv[2]);
    if (sock < 0)
        return 1;

    /* the server expects our name as the first line */
    if (send_line(sock, argv[3]) < 0) {
        perror("send");
        return 1;
    }

    lb_init(&keyboard);
    fds[0].fd = sock;
    fds[0].events = POLLIN;
    fds[1].fd = STDIN_FILENO;
    fds[1].events = POLLIN;

    for (;;) {
        /* sleep until the server or the user has something for us */
        if (poll(fds, 2, -1) < 0) {
            if (errno == EINTR)
                continue;
            perror("poll");
            return 1;
        }

        if (fds[0].revents != 0) {
            ssize_t n = read(sock, incoming, sizeof(incoming));

            if (n <= 0)
                break;          /* the server closed the connection */
            /* display it as is, the server already added the prefix */
            fwrite(incoming, 1, (size_t)n, stdout);
            fflush(stdout);
            /* Empty the socket before sending more. Otherwise a long
             * pasted text could fill it up and block the server. */
            continue;
        }

        if (fds[1].revents != 0) {
            int result = handle_keyboard(sock, &keyboard);

            if (result < 0)
                return 1;
            if (result == 0) {
                /* Say that we will not send anything more, but keep
                 * displaying until the server closes its side. Closing
                 * right away could lose the messages still on the way. */
                shutdown(sock, SHUT_WR);
                exiting = 1;
                fds[1].fd = -1; /* poll() ignores a negative fd */
            }
        }
    }

    close(sock);
    if (!exiting) {
        fprintf(stderr, "connection closed by the server\n");
        return 1;
    }
    printf("client exiting\n");
    return 0;
}
