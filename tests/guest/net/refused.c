/* Connecting to a port nobody listens on. The port stays reserved by a bound, unlistened socket. */
#include "net.h"

int main(void) {
    int port, hold = bound(SOCK_STREAM, &port);
    struct sockaddr_in a = loop4(port);

    int fd = socket(AF_INET, SOCK_STREAM, 0);
    CHECK(fd >= 0 && connect(fd, (struct sockaddr *)&a, sizeof a) == -1);
    printf("blocking connect: %s\n", errno == ECONNREFUSED ? "ECONNREFUSED" : strerror(errno));
    close(fd);

    fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0);
    CHECK(fd >= 0 && connect(fd, (struct sockaddr *)&a, sizeof a) == -1);
    CHECK(errno == EINPROGRESS || errno == ECONNREFUSED);
    if (errno == EINPROGRESS) {
        struct pollfd p = { fd, POLLOUT, 0 };
        CHECK(poll(&p, 1, 10000) == 1);
        printf("poll: out %d err %d hup %d\n", !!(p.revents & POLLOUT), !!(p.revents & POLLERR), !!(p.revents & POLLHUP));
        int err = 0;
        socklen_t n = sizeof err;
        CHECK(getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &n) == 0);
        printf("SO_ERROR: %s\n", err == ECONNREFUSED ? "ECONNREFUSED" : strerror(err));
        CHECK(getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &n) == 0 && err == 0);
    }
    close(fd);
    close(hold);
    return 0;
}
