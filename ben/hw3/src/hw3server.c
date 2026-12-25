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
#include <sys/time.h>
#include <unistd.h>

#define MAX_CLIENTS  1000
#define MAX_NAME     64
#define SEND_TIMEOUT 2          /* seconds */

struct client {
    int  sock;
    char ip[INET_ADDRSTRLEN];
    char name[MAX_NAME + 1];    /* empty until the client sends its name */
    int  dead;                  /* set when the client should be removed */
    struct line_buf in;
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
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));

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
static void accept_client(int listener)
{
    struct sockaddr_in addr;
    socklen_t addr_len = sizeof(addr);
    struct timeval timeout = { SEND_TIMEOUT, 0 };
    struct client *c;
    int sock = accept(listener, (struct sockaddr *)&addr, &addr_len);

    if (sock < 0) {
        perror("accept");
        return;
    }
    /* A client that stops reading must not block the server forever.
     * After the timeout send() fails and that client is dropped. */
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));

    c = &clients[num_clients++];
    c->sock = sock;
    c->name[0] = '\0';
    c->dead = 0;
    lb_init(&c->in);
    inet_ntop(AF_INET, &addr.sin_addr, c->ip, sizeof(c->ip));
}

/* Find a connected client by name. Returns NULL if there is none. */
static struct client *find_client(const char *name)
{
    int i;

    for (i = 0; i < num_clients; i++)
        if (!clients[i].dead && strcmp(clients[i].name, name) == 0)
            return &clients[i];
    return NULL;
}

/* Send text to one client. If it fails, the client is marked for removal. */
static void send_to(struct client *c, const char *text)
{
    if (!c->dead && send_all(c->sock, text, strlen(text)) < 0)
        c->dead = 1;
}

/* The first line from a client is its name. */
static void handle_name(struct client *c, const char *name)
{
    const char *error = NULL;

    /* a name with a space could never be the target of a whisper */
    if (name[0] == '\0' || strlen(name) > MAX_NAME || strchr(name, ' '))
        error = "server: invalid name\n";
    else if (find_client(name) != NULL)
        error = "server: name already in use\n";

    if (error != NULL) {
        send_to(c, error);
        c->dead = 1;
        return;
    }
    strcpy(c->name, name);
    printf("client %s connected from %s\n", c->name, c->ip);
}

/* Handle one message: "@friend msg" goes to friend, the rest to everyone. */
static void handle_message(struct client *from, const char *msg)
{
    char out[MAX_NAME + MAX_LINE + 4];      /* "name: msg\n" */
    int i;

    sprintf(out, "%s: %s\n", from->name, msg);

    if (msg[0] == '@') {
        char friend_name[MAX_LINE + 1];
        size_t len = strcspn(msg + 1, " "); /* the name ends at the space */
        struct client *to;

        memcpy(friend_name, msg + 1, len);
        friend_name[len] = '\0';

        /* an empty name would match a client that has no name yet */
        to = len > 0 ? find_client(friend_name) : NULL;
        if (to != NULL)
            send_to(to, out);
        else
            send_to(from, "server: no such client\n");
        return;
    }

    for (i = 0; i < num_clients; i++)
        if (clients[i].name[0] != '\0')
            send_to(&clients[i], out);
}

/* poll() says this client has something: data, a disconnection or an error. */
static void handle_input(struct client *c)
{
    char line[MAX_LINE + 1];

    if (lb_fill(&c->in, c->sock) <= 0) {
        c->dead = 1;            /* 0 = disconnected, -1 = error */
        return;
    }
    /* one read can bring several lines, or only a part of one */
    while (!c->dead && lb_next_line(&c->in, line)) {
        if (c->name[0] == '\0')
            handle_name(c, line);
        else
            handle_message(c, line);
    }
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
    char *end;
    long port;
    int listener;

    if (argc != 2) {
        fprintf(stderr, "usage: %s port\n", argv[0]);
        return 1;
    }
    port = strtol(argv[1], &end, 10);
    if (*end != '\0' || port < 1 || port > 65535) {
        fprintf(stderr, "invalid port: %s\n", argv[1]);
        return 1;
    }

    /* show every line immediately, even if the output goes to a file */
    setvbuf(stdout, NULL, _IOLBF, 0);
    listener = open_listener((int)port);

    for (;;) {
        int i;
        int polled = num_clients;   /* clients accepted below are not in fds */

        fds[0].fd = listener;
        /* when the table is full, new connections wait in the queue */
        fds[0].events = num_clients < MAX_CLIENTS ? POLLIN : 0;
        for (i = 0; i < polled; i++) {
            fds[i + 1].fd = clients[i].sock;
            fds[i + 1].events = POLLIN;
        }

        /* sleep until something happens on at least one socket */
        if (poll(fds, (nfds_t)polled + 1, -1) < 0) {
            if (errno == EINTR)
                continue;
            perror("poll");
            return 1;
        }

        for (i = 0; i < polled; i++)
            if (fds[i + 1].revents != 0 && !clients[i].dead)
                handle_input(&clients[i]);
        if (fds[0].revents & POLLIN)
            accept_client(listener);

        remove_dead_clients();
    }
}
