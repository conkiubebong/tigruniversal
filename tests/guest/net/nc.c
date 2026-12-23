/* BusyBox nc as the client of this program's loopback server. argv[1] is the BusyBox binary.
 * nc is never put in listen mode: its -l binds every interface. */
#include "net.h"

static pid_t spawn(const char *box, char *const argv[], int in, int out) {
    pid_t child = fork();
    CHECK(child >= 0);
    if (child == 0) {
        static char *const env[] = { NULL };
        CHECK(dup2(in, 0) == 0 && dup2(out, 1) == 1 && dup2(out, 2) == 2);
        for (int fd = 3; fd < 32; fd++) close(fd);
        execve(box, argv, env);
        _exit(127);
    }
    return child;
}

static size_t drain(int fd, char *buf, size_t cap) {
    size_t got = 0;
    ssize_t n;
    while (got < cap - 1 && (n = read(fd, buf + got, cap - 1 - got)) > 0) got += n;
    buf[got] = 0;
    return got;
}

int main(int argc, char **argv) {
    CHECK(argc == 2);
    int port, lfd = listener(&port), in[2], out[2], status;
    char number[16], buf[8192];
    snprintf(number, sizeof number, "%d", port);
    char *args[] = { "nc", "127.0.0.1", number, NULL };

    CHECK(pipe(in) == 0 && pipe(out) == 0);
    pid_t child = spawn(argv[1], args, in[0], out[1]);
    close(in[0]);
    close(out[1]);
    CHECK(write(in[1], "hello from nc stdin\nsecond line\n", 32) == 32);
    close(in[1]);
    struct pollfd p = { lfd, POLLIN, 0 };
    CHECK(poll(&p, 1, 20000) == 1);
    int fd = accept(lfd, NULL, NULL);
    CHECK(fd >= 0);
    CHECK(recv_all(fd, buf, sizeof buf) == 32);   /* nc half-closes after its stdin ends */
    printf("server got:\n%.32s", buf);
    for (int i = 0; i < 100; i++) {
        char line[32];
        int len = snprintf(line, sizeof line, "reply line %d\n", i);
        send_all(fd, line, len);
    }
    close(fd);
    size_t n = drain(out[0], buf, sizeof buf);
    CHECK(waitpid(child, &status, 0) == child && WIFEXITED(status));
    unsigned long sum = 0;
    for (size_t i = 0; i < n; i++) sum += (unsigned char)buf[i];
    printf("nc printed %zu bytes, sum %lu, status %d\n", n, sum, WEXITSTATUS(status));
    close(out[0]);
    close(lfd);

    int hold = bound(SOCK_STREAM, &port);   /* reserved, not listening */
    snprintf(number, sizeof number, "%d", port);
    CHECK(pipe(in) == 0 && pipe(out) == 0);
    child = spawn(argv[1], args, in[0], out[1]);
    close(in[0]);
    close(out[1]);
    close(in[1]);
    drain(out[0], buf, sizeof buf);
    CHECK(waitpid(child, &status, 0) == child && WIFEXITED(status));
    printf("refused: status %d, message %s\n", WEXITSTATUS(status), strstr(buf, "refused") ? "yes" : "no");
    close(hold);
    return 0;
}
