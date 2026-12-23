/* Process identity, clocks, randomness and the standard descriptors (pipes in the test script). */
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

static long long ns(clockid_t clock) {
    struct timespec t;
    clock_gettime(clock, &t);
    return t.tv_sec * 1000000000LL + t.tv_nsec;
}

int main(void) {
    printf("pid %d tid %d\n", getpid() > 0, syscall(SYS_gettid) == getpid());
    struct utsname u;
    printf("uname %d %s %s\n", uname(&u), u.sysname, u.machine);

    long long a = ns(CLOCK_MONOTONIC);
    struct timespec pause = {0, 30000000};
    printf("nanosleep %d\n", nanosleep(&pause, 0));
    long long b = ns(CLOCK_MONOTONIC);
    printf("elapsed %d\n", b - a >= 30000000 && b - a < 5000000000LL);
    printf("usleep %d\n", usleep(1000));
    struct timeval tv;
    gettimeofday(&tv, 0);
    time_t now = time(0);
    printf("time %d %d\n", now > 1600000000, now - tv.tv_sec <= 1 && tv.tv_sec - now <= 1);
    printf("cpu %d %d\n", ns(CLOCK_PROCESS_CPUTIME_ID) >= 0, clock() >= 0);
    errno = 0;
    struct timespec bad = {0, 2000000000};
    printf("bad sleep %d %d\n", nanosleep(&bad, 0), errno == EINVAL);
    printf("bad clock %d %d\n", clock_gettime(12345, &pause), errno == EINVAL);

    unsigned char r[64] = {0}, s[64] = {0};
    printf("random %zd %zd %d\n", getrandom(r, 64, 0), getrandom(s, 64, 0), memcmp(r, s, 64) != 0);

    struct stat st;
    for (int fd = 0; fd < 2; fd++) {
        int rc = fstat(fd, &st);
        printf("fstat %d %d fifo %d\n", fd, rc, S_ISFIFO(st.st_mode) != 0);
    }
    printf("isatty %d %d\n", isatty(0), isatty(1));
    struct winsize w;
    errno = 0;
    printf("winsize %d %d\n", ioctl(1, TIOCGWINSZ, &w), errno == ENOTTY);
    errno = 0;
    printf("lseek %d %d\n", (int)lseek(0, 0, SEEK_CUR), errno == ESPIPE);
    errno = 0;
    printf("fstat bad %d %d\n", fstat(77, &st), errno == EBADF);
    errno = 0;
    printf("write stdin... %d\n", write(77, "x", 1) < 0 && errno == EBADF);
    printf("page %ld\n", sysconf(_SC_PAGESIZE));

    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    static pthread_key_t key;
    printf("mutex %d %d %d\n", pthread_mutex_lock(&lock), pthread_mutex_unlock(&lock), pthread_key_create(&key, 0));
    pthread_setspecific(key, &once);
    printf("tls %d\n", pthread_getspecific(key) == &once);
    static __thread int local = 5;
    printf("thread local %d errno %d\n", ++local, (errno = 3, errno));

    fflush(stdout);
    printf("close %d\n", close(2));
    errno = 0;
    printf("closed %d\n", write(2, "x", 1) < 0 && errno == EBADF);
    return 0;
}
