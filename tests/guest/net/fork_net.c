/* Forking TCP server: inherited listener and connections across processes. */
#include "net.h"

int main(void) {
    int port, lfd = listener(&port), status;
    pid_t server = fork();
    CHECK(server >= 0);
    if (server == 0) {
        for (int i = 0; i < 4; i++) {
            int fd = accept(lfd, NULL, NULL);
            CHECK(fd >= 0);
            pid_t handler = fork();
            CHECK(handler >= 0);
            if (handler == 0) {
                close(lfd);
                char buf[256];
                ssize_t n;
                while ((n = recv(fd, buf, sizeof buf, 0)) > 0) send_all(fd, buf, n);
                _exit(n == 0 ? 0 : 1);
            }
            close(fd);
            CHECK(waitpid(handler, &status, 0) == handler && WIFEXITED(status) && !WEXITSTATUS(status));
        }
        _exit(11);
    }
    close(lfd);
    for (int i = 0; i < 4; i++) {
        int fd = dial(port);
        char msg[32], back[32] = { 0 };
        int len = snprintf(msg, sizeof msg, "forked request %d", i);
        send_all(fd, msg, len);
        CHECK(recv_all(fd, back, len) == (size_t)len);
        CHECK(shutdown(fd, SHUT_WR) == 0 && recv(fd, msg, 1, 0) == 0);
        printf("%s\n", back);
        close(fd);
    }
    CHECK(waitpid(server, &status, 0) == server && WIFEXITED(status));
    printf("server status %d\n", WEXITSTATUS(status));
    return 0;
}
