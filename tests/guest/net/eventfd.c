/* eventfd counters, semaphore mode, blocking between threads, readiness through epoll and poll. */
#include "net.h"

static int work, reply;

static void *worker(void *arg) {
    uint64_t v, total = 0;
    while (total < 5050) {
        CHECK(read(work, &v, 8) == 8);   /* blocks until the main thread writes */
        total += v;
        uint64_t one = 1;
        CHECK(write(reply, &one, 8) == 8);
    }
    return (void *)(intptr_t)total;
}

int main(void) {
    uint64_t v = 0;
    int fd = eventfd(7, EFD_NONBLOCK);
    CHECK(fd >= 0);
    CHECK(read(fd, &v, 8) == 8);
    printf("initial %llu\n", (unsigned long long)v);
    CHECK(read(fd, &v, 8) == -1 && errno == EAGAIN);
    CHECK(eventfd_write(fd, 3) == 0 && eventfd_write(fd, 4) == 0);
    CHECK(read(fd, &v, 8) == 8);
    printf("summed %llu\n", (unsigned long long)v);
    CHECK(read(fd, &v, 4) == -1 && errno == EINVAL);
    v = UINT64_MAX;
    CHECK(write(fd, &v, 8) == -1 && errno == EINVAL);
    CHECK(eventfd_write(fd, UINT64_MAX - 1) == 0);
    v = 1;
    CHECK(write(fd, &v, 8) == -1 && errno == EAGAIN);
    struct pollfd p = { fd, POLLIN | POLLOUT, 0 };
    CHECK(poll(&p, 1, 0) == 1 && p.revents == POLLIN);
    printf("limits ok\n");
    close(fd);

    fd = eventfd(3, EFD_SEMAPHORE | EFD_NONBLOCK);
    CHECK(fd >= 0);
    int n = 0;
    while (read(fd, &v, 8) == 8) { CHECK(v == 1); n++; }
    CHECK(errno == EAGAIN);
    printf("semaphore reads %d\n", n);

    int ep = epoll_create1(0);
    struct epoll_event e = { .events = EPOLLIN, .data.u32 = 99 }, got;
    CHECK(ep >= 0 && epoll_ctl(ep, EPOLL_CTL_ADD, fd, &e) == 0);
    CHECK(epoll_wait(ep, &got, 1, 0) == 0);
    CHECK(eventfd_write(fd, 1) == 0);
    CHECK(epoll_wait(ep, &got, 1, 0) == 1 && got.events == EPOLLIN && got.data.u32 == 99);
    printf("epoll sees eventfd\n");
    close(ep);
    close(fd);

    work = eventfd(0, 0);
    reply = eventfd(0, EFD_CLOEXEC);
    CHECK(work >= 0 && reply >= 0);
    pthread_t t;
    void *total;
    OK(pthread_create(&t, NULL, worker, NULL));
    for (uint64_t i = 1; i <= 100; i++) {
        CHECK(write(work, &i, 8) == 8);
        CHECK(read(reply, &v, 8) == 8 && v == 1);
    }
    OK(pthread_join(t, &total));
    printf("worker total %ld\n", (long)(intptr_t)total);
    return 0;
}
