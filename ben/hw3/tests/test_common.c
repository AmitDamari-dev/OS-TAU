/* test_common.c - checks for common.c. Not part of the submission. */
#include "common.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

static void check(int ok, const char *what)
{
    printf("%s: %s\n", ok ? "OK  " : "FAIL", what);
    if (!ok)
        exit(1);
}

int main(void)
{
    static char big[5000000], got[65536];
    char *line;
    struct line_buf lb;
    int sv[2];
    size_t total = 0;
    ssize_t n;

    socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
    lb_init(&lb);

    send_all(sv[0], "hel", 3);
    lb_fill(&lb, sv[1]);
    check((line = lb_next_line(&lb)) == 0, "half a line is not returned");

    send_all(sv[0], "lo\nsecond\n\nthi", 14);
    lb_fill(&lb, sv[1]);
    check((line = lb_next_line(&lb)) && !strcmp(line, "hello"), "line joined from two reads");
    check((line = lb_next_line(&lb)) && !strcmp(line, "second"), "second line from the same read");
    check((line = lb_next_line(&lb)) && !strcmp(line, ""), "empty line");
    check((line = lb_next_line(&lb)) == 0, "leftover half line is kept");

    lb_free(&lb);
    memset(big, 'x', sizeof(big));
    check(lb_next_line(&lb) == NULL, "empty buffer has no line");
    send_all(sv[0], big, READ_SIZE);
    lb_fill(&lb, sv[1]);
    check(!lb_next_line(&lb), "full buffer waits for a newline");
    send_all(sv[0], "xend\r\nnext\n", 11);
    lb_fill(&lb, sv[1]);
    line = lb_next_line(&lb);
    check(line && strlen(line) == READ_SIZE + 4 && !strcmp(line + READ_SIZE, "xend"),
          "long line stays whole across reads");
    check((line = lb_next_line(&lb)) && !strcmp(line, "next"), "next line stays separate");
    lb_free(&lb);

    if (fork() == 0) {
        close(sv[1]);
        _exit(send_all(sv[0], big, sizeof(big)) != 0);
    }
    close(sv[0]);
    while ((n = read(sv[1], got, sizeof(got))) > 0)
        total += (size_t)n;
    wait(NULL);
    check(total == sizeof(big), "send_all sends 5MB completely");

    socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
    close(sv[1]);
    check(send_all(sv[0], "x", 1) == -1, "send to a closed peer returns -1");
    printf("all tests passed\n");
    return 0;
}
