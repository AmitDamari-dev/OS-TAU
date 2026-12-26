/* Chat client: read the keyboard and the server without blocking either. */
#include "common.h"

#include <errno.h>
#include <netdb.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define QUEUE_LIMIT (1024 * 1024)
#define EXIT_WAIT_MS 3000

static int connect_to_server(const char *addr, const char *port)
{
    struct addrinfo hints, *list, *ai;
    int sock = -1, err;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    err = getaddrinfo(addr, port, &hints, &list);
    if (err != 0) {
        fprintf(stderr, "%s: %s\n", addr, gai_strerror(err));
        return -1;
    }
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

int main(int argc, char **argv)
{
    struct line_buf keyboard;
    struct queue out = {0};
    struct pollfd fds[2];
    char name[MAX_NAME + 2];
    char response[sizeof(DUPLICATE_NAME)];
    size_t response_len = 0;
    int rejected = 0, exiting = 0, shutdown_done = 0;
    int sock, status = 1;
    long long deadline = 0;

    if (argc != 4) {
        fprintf(stderr, "usage: %s addr port name\n", argv[0]);
        return 1;
    }
    if (parse_port(argv[2]) < 0) {
        fprintf(stderr, "invalid port: %s\n", argv[2]);
        return 1;
    }
    if (!valid_name(argv[3])) {
        fprintf(stderr, "%s\n", INVALID_NAME);
        return 1;
    }
    sock = connect_to_server(argv[1], argv[2]);
    if (sock < 0)
        return 1;
    lb_init(&keyboard);
    snprintf(name, sizeof(name), "%s\n", argv[3]);
    if (send_all(sock, name, strlen(name)) < 0) {
        perror("client setup");
        goto done;
    }
    for (;;) {
        int timeout = -1, ready;
        if (exiting) {
            long long now = now_ms();
            if (now >= deadline) {
                fprintf(stderr, "server did not close in time\n");
                goto done;
            }
            timeout = (int)(deadline - now);
        }
        if (exiting && !out.len && !shutdown_done) {
            if (shutdown(sock, SHUT_WR) < 0 && errno != ENOTCONN) {
                perror("shutdown");
                goto done;
            }
            shutdown_done = 1;
            deadline = now_ms() + EXIT_WAIT_MS;
        }
        fds[0].fd = sock;
        fds[0].events = POLLIN | (out.len ? POLLOUT : 0);
        fds[1].fd = !exiting && out.len < QUEUE_LIMIT ? STDIN_FILENO : -1;
        fds[1].events = POLLIN;
        ready = poll(fds, 2, timeout);
        if (ready < 0) {
            if (errno == EINTR)
                continue;
            perror("poll");
            goto done;
        }
        if (!ready)
            continue;
        if (fds[0].revents & (POLLIN | POLLHUP | POLLERR | POLLNVAL)) {
            char incoming[READ_SIZE];
            ssize_t n = recv(sock, incoming, sizeof(incoming), 0);
            if (n > 0) {
                if (exiting)
                    deadline = now_ms() + EXIT_WAIT_MS;
                /* Only the first reply can reject the name. */
                for (ssize_t i = 0; i < n && response_len < sizeof(response); i++) {
                    response[response_len++] = incoming[i];
                    if (incoming[i] == '\n') {
                        response[response_len - 1] = '\0';
                        rejected = !strcmp(response, INVALID_NAME) ||
                                   !strcmp(response, DUPLICATE_NAME);
                        response_len = sizeof(response);
                    }
                }
                if (fwrite(incoming, 1, (size_t)n, stdout) != (size_t)n ||
                    fflush(stdout) == EOF)
                    goto done;
            } else if (n == 0) {
                status = shutdown_done && !rejected ? 0 : 1;
                break;
            } else if (errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK) {
                perror("recv");
                goto done;
            }
        }
        if ((fds[0].revents & POLLOUT) && out.len) {
            size_t before = out.len;
            if (flush_output(&out, sock) < 0) {
                perror("send");
                goto done;
            }
            if (exiting && out.len && out.len < before)
                deadline = now_ms() + EXIT_WAIT_MS;
        }
        if (fds[1].fd >= 0 && fds[1].revents) {
            ssize_t n = lb_fill(&keyboard, STDIN_FILENO);
            char *line;
            if (n < 0) {
                perror("read");
                goto done;
            }
            if (n == 0) {
                if (keyboard.end) {
                    keyboard.data[keyboard.end] = '\0';
                    if (enqueue(&out, keyboard.data) < 0)
                        goto done;
                }
                exiting = 1;
            } else {
                while ((line = lb_next_line(&keyboard)) != NULL) {
                    if (enqueue(&out, line) < 0) {
                        perror("malloc");
                        goto done;
                    }
                    if (strcmp(line, "!exit") == 0) {
                        exiting = 1;
                        break;
                    }
                }
            }
            if (exiting) {
                deadline = now_ms() + EXIT_WAIT_MS;
            }
        }
    }
    if (exiting && !out.len && !rejected)
        printf("client exiting\n");
    else if (!rejected && !exiting)
        fprintf(stderr, "connection closed by the server\n");
done:
    free(out.data);
    lb_free(&keyboard);
    close(sock);
    return status;
}
