/*
 * hw3server.c - chat server.
 * Usage: hw3server port
 *
 * One thread serves everybody. poll() waits on the listening socket and
 * on all the client sockets together, so new clients can connect while
 * messages keep flowing.
 */
#include "common.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define MAX_CLIENTS  1000
#define SEND_TIMEOUT 2000       /* milliseconds */
#define QUEUE_LIMIT (LINE_LIMIT + MAX_NAME + 3)

struct client {
    int  sock;
    char ip[INET_ADDRSTRLEN];
    char name[MAX_NAME + 1];    /* empty until the client sends its name */
    int  dead;                  /* set when the client should be removed */
    struct line_buf in;
    int eof;
    struct queue out;
    long long deadline;
};

static struct client clients[MAX_CLIENTS];
static int num_clients = 0;

/* Create a TCP socket that listens on the given port. */
static int open_listener(int port)
{
    struct sockaddr_in addr;
    int one = 1;
    int sock = socket(AF_INET, SOCK_STREAM, 0);

    if (sock < 0) {
        perror("socket");
        exit(1);
    }
    /* lets us restart the server on the same port right away */
    if (setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one)) < 0) {
        perror("setsockopt");
        exit(1);
    }

    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons((unsigned short)port);
    if (bind(sock, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind");
        exit(1);
    }
    if (listen(sock, SOMAXCONN) < 0) {
        perror("listen");
        exit(1);
    }
    return sock;
}

/* Accept one connection. Nothing is printed yet, the name is not known. */
static int accept_client(int listener)
{
    struct sockaddr_in addr;
    socklen_t addr_len = sizeof(addr);
    struct client *c;
    int sock = accept(listener, (struct sockaddr *)&addr, &addr_len);

    if (sock < 0) {
        int exhausted = errno == EMFILE || errno == ENFILE;
        perror("accept");
        return exhausted;
    }

    c = &clients[num_clients];
    *c = (struct client){ .sock = sock };
    if (!inet_ntop(AF_INET, &addr.sin_addr, c->ip, sizeof(c->ip))) {
        perror("inet_ntop");
        close(sock);
        return 0;
    }
    num_clients++;
    return 0;
}

/* Find a connected client by name. Returns NULL if there is none. */
static struct client *find_client(const char *name)
{
    int i;

    for (i = 0; i < num_clients; i++)
        if (!clients[i].dead && !clients[i].eof && strcmp(clients[i].name, name) == 0)
            return &clients[i];
    return NULL;
}

static int name_in_use(const char *name)
{
    int i;

    for (i = 0; i < num_clients; i++)
        if (!clients[i].dead && strcmp(clients[i].name, name) == 0)
            return 1;
    return 0;
}

static void send_to(struct client *c, const char *text)
{
    if (c->dead || c->eof)
        return;
    if (!c->out.len)
        c->deadline = now_ms() + SEND_TIMEOUT;
    if (strlen(text) >= QUEUE_LIMIT - c->out.len) {
        c->dead = 1;
        return;
    }
    if (enqueue(&c->out, text) < 0)
        c->dead = 1;
}

/* The first line from a client is its name. */
static void handle_name(struct client *c, const char *name)
{
    const char *error = NULL;

    if (!valid_name(name))
        error = INVALID_NAME;
    else if (name_in_use(name))
        error = DUPLICATE_NAME;

    if (error != NULL) {
        send_to(c, error);
        c->eof = 1;
        c->dead = c->out.len == 0;
        return;
    }
    strcpy(c->name, name);
    printf("client %s connected from %s\n", c->name, c->ip);
}

/* Handle one message: "@friend msg" goes to friend, the rest to everyone. */
static void handle_message(struct client *from, const char *msg)
{
    size_t size = strlen(from->name) + strlen(msg) + 3;
    char *out = malloc(size);
    int i;

    if (!out) {
        from->dead = 1;
        return;
    }
    snprintf(out, size, "%s: %s", from->name, msg);
    if (msg[0] == '@') {
        char friend_name[MAX_NAME + 1];
        size_t len = strcspn(msg + 1, " ");
        struct client *to = NULL;

        if (len > 0 && len <= MAX_NAME) {
            memcpy(friend_name, msg + 1, len);
            friend_name[len] = '\0';
            to = find_client(friend_name);
        }
        if (to)
            send_to(to, out);
        else
            send_to(from, "server: no such client");
    } else {
        for (i = 0; i < num_clients; i++)
            if (clients[i].name[0] != '\0')
                send_to(&clients[i], out);
    }
    free(out);
}

/* poll() says this client has something: data, a disconnection or an error. */
static void handle_input(struct client *c)
{
    char *line;
    ssize_t n = lb_fill(&c->in, c->sock);

    if (n <= 0) {
        c->eof = 1;
        c->dead = n < 0 || c->out.len == 0;
        return;
    }
    while (!c->dead && !c->eof && (line = lb_next_line(&c->in)) != NULL) {
        if (c->name[0] == '\0')
            handle_name(c, line);
        else
            handle_message(c, line);
    }
    if (!c->name[0] && !c->eof && c->in.end - c->in.start > MAX_NAME + 1)
        handle_name(c, "");
}

/* Close and remove all the clients that were marked as dead. */
static void remove_dead_clients(void)
{
    int i = 0;

    while (i < num_clients) {
        if (!clients[i].dead) {
            i++;
            continue;
        }
        if (clients[i].name[0] != '\0')
            printf("client %s disconnected\n", clients[i].name);
        lb_free(&clients[i].in);
        free(clients[i].out.data);
        close(clients[i].sock);
        /* the last client takes the free place, and is checked next */
        num_clients--;
        if (i != num_clients)
            clients[i] = clients[num_clients];
    }
}

int main(int argc, char **argv)
{
    static struct pollfd fds[MAX_CLIENTS + 1];  /* fds[0] is the listener */
    long long retry_at = 0;
    int port;
    int listener;

    if (argc != 2) {
        fprintf(stderr, "usage: %s port\n", argv[0]);
        return 1;
    }
    port = parse_port(argv[1]);
    if (port < 0) {
        fprintf(stderr, "invalid port: %s\n", argv[1]);
        return 1;
    }

    /* show every line immediately, even if the output goes to a file */
    setvbuf(stdout, NULL, _IOLBF, 0);
    listener = open_listener(port);

    for (;;) {
        int i;
        int polled = num_clients;   /* clients accepted below are not in fds */

        long long now = now_ms();
        int timeout = -1;

        fds[0].fd = listener;
        fds[0].events = num_clients < MAX_CLIENTS ? POLLIN : 0;
        if (retry_at > now) {
            fds[0].events = 0;
            timeout = (int)(retry_at - now);
        }
        for (i = 0; i < polled; i++) {
            struct client *c = &clients[i];
            fds[i + 1].fd = c->sock;
            fds[i + 1].events = c->eof ? 0 : POLLIN;
            if (c->out.len) {
                int left = c->deadline > now ? (int)(c->deadline - now) : 0;
                fds[i + 1].events |= POLLOUT;
                if (timeout < 0 || left < timeout)
                    timeout = left;
            }
        }

        if (poll(fds, (nfds_t)polled + 1, timeout) < 0) {
            if (errno == EINTR)
                continue;
            perror("poll");
            return 1;
        }

        now = now_ms();
        for (i = 0; i < polled; i++) {
            struct client *c = &clients[i];
            short events = fds[i + 1].revents;

            if (c->dead)
                continue;
            if (c->out.len && now >= c->deadline)
                c->dead = 1;
            else if ((events & (POLLERR | POLLNVAL)) || (c->eof && (events & POLLHUP)))
                c->dead = 1;
            else {
                if (events & POLLOUT) {
                    size_t before = c->out.len;
                    if (flush_output(&c->out, c->sock) < 0 || (c->eof && !c->out.len))
                        c->dead = 1;
                    else if (c->out.len < before)
                        c->deadline = now + SEND_TIMEOUT;
                }
                if (!c->dead && !c->eof && (events & (POLLIN | POLLHUP)))
                    handle_input(c);
            }
        }
        if ((fds[0].revents & POLLIN) && accept_client(listener))
            retry_at = now_ms() + 1000;

        remove_dead_clients();
    }
}
