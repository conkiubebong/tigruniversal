/* What socket() answers, in the main thread and in a worker. Without --net the runtime must say
 * EACCES for internet sockets, while eventfd and epoll keep working. */
#include "net.h"

static void probe(const char *who) {
    static const struct { int family, type; const char *name; } k[] = {
        { AF_INET, SOCK_STREAM, "tcp4" }, { AF_INET, SOCK_DGRAM, "udp4" },
        { AF_INET6, SOCK_STREAM, "tcp6" }, { AF_INET6, SOCK_DGRAM, "udp6" },
    };
    for (int i = 0; i < 4; i++) {
        int fd = socket(k[i].family, k[i].type, 0);
        if (fd >= 0) { printf("%s %s: open\n", who, k[i].name); close(fd); }
        else printf("%s %s: %s\n", who, k[i].name, errno == EACCES ? "EACCES" : strerror(errno));
    }
}

static void *in_thread(void *arg) {
    probe("thread");
    return arg;
}

int main(void) {
    pthread_t t;
    probe("main");
    OK(pthread_create(&t, NULL, in_thread, NULL));
    OK(pthread_join(t, NULL));
    int ev = eventfd(1, EFD_NONBLOCK), ep = epoll_create1(0);
    struct epoll_event e = { .events = EPOLLIN }, got;
    CHECK(ev >= 0 && ep >= 0 && epoll_ctl(ep, EPOLL_CTL_ADD, ev, &e) == 0);
    CHECK(epoll_wait(ep, &got, 1, 0) == 1);
    printf("eventfd and epoll ok\n");
    return 0;
}
