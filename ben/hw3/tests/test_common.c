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
    char line[MAX_LINE + 1];
    struct line_buf lb;
    int sv[2];
    size_t total = 0;
    ssize_t n;

    socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
    lb_init(&lb);

    send_all(sv[0], "hel", 3);
    lb_fill(&lb, sv[1]);
    check(lb_next_line(&lb, line) == 0, "half a line is not returned");

    send_all(sv[0], "lo\nsecond\n\nthi", 14);
    lb_fill(&lb, sv[1]);
    check(lb_next_line(&lb, line) && !strcmp(line, "hello"), "line joined from two reads");
    check(lb_next_line(&lb, line) && !strcmp(line, "second"), "second line from the same read");
    check(lb_next_line(&lb, line) && !strcmp(line, ""), "empty line");
    check(lb_next_line(&lb, line) == 0, "leftover half line is kept");

    lb_init(&lb);
    memset(big, 'x', sizeof(big));
    big[MAX_LINE] = '\n';
    send_all(sv[0], big, MAX_LINE + 1);
    lb_fill(&lb, sv[1]);
    check(lb_next_line(&lb, line) && strlen(line) == MAX_LINE && lb.len == 0, "line of exactly MAX_LINE");

    big[MAX_LINE] = 'x';
    send_all(sv[0], big, MAX_LINE + 1);
    send_all(sv[0], "end\n", 4);
    lb_fill(&lb, sv[1]);
    check(lb_next_line(&lb, line) && strlen(line) == MAX_LINE, "too long line is split");
    lb_fill(&lb, sv[1]);
    check(lb_next_line(&lb, line) && !strcmp(line, "xend"), "rest of the long line");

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
