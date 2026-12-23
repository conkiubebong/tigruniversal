/* fork, vfork via posix_spawn, execve, wait, pipes larger than their buffer, and SIGCHLD. */
#define _GNU_SOURCE
#include <errno.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;
static volatile sig_atomic_t children;
static void on_child(int sig) { (void)sig; children++; }

static void show(const char *what, pid_t pid)
{
    int status = 0;
    pid_t got = waitpid(pid, &status, 0);
    printf("%s reaped %d exited %d code %d signalled %d sig %d\n", what, got == pid,
           WIFEXITED(status), WIFEXITED(status) ? WEXITSTATUS(status) : -1,
           WIFSIGNALED(status), WIFSIGNALED(status) ? WTERMSIG(status) : 0);
    fflush(stdout);
}

int main(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "child") == 0) {
        printf("execed %s env %s\n", argv[2], getenv("MARK") ? getenv("MARK") : "-");
        return 17;
    }
    setvbuf(stdout, NULL, _IOLBF, 0);
    signal(SIGCHLD, on_child);

    static int shared = 1;
    pid_t pid = fork();
    if (pid == 0) {
        shared = 2;
        printf("child sees parent %d\n", getppid() > 1);
        _exit(3);
    }
    show("fork", pid);
    printf("parent memory %d\n", shared);

    pid = fork();
    if (pid == 0) {
        char *args[] = { argv[0], "child", "by-execv", NULL };
        setenv("MARK", "set", 1);
        execv("/proc/self/exe", args);
        _exit(99);
    }
    show("exec", pid);

    char *args[] = { argv[0], "child", "by-spawn", NULL };
    int rc = posix_spawn(&pid, "/proc/self/exe", NULL, NULL, args, environ);
    show("spawn", pid);
    printf("spawn %d\n", rc);
    rc = posix_spawn(&pid, "/no/such/file", NULL, NULL, args, environ);
    printf("spawn missing %s\n", strerror(rc));

    int fd[2];
    if (pipe(fd))
        return 1;
    pid = fork();
    if (pid == 0) {
        close(fd[0]);
        static char block[300000];
        for (size_t i = 0; i < sizeof block; i++)
            block[i] = (char)(i % 251);
        size_t done = write(fd[1], block, sizeof block);
        _exit(done == sizeof block ? 0 : 1);
    }
    close(fd[1]);
    static char buf[1000];
    long total = 0, sum = 0;
    ssize_t n;
    while ((n = read(fd[0], buf, sizeof buf)) != 0) {
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return 2;
        }
        total += n;
        for (ssize_t i = 0; i < n; i++)
            sum += (unsigned char)buf[i];
    }
    close(fd[0]);
    printf("pipe %ld sum %ld\n", total, sum);
    show("writer", pid);

    pid = fork();
    if (pid == 0) {
        for (;;)
            pause();
    }
    kill(pid, SIGTERM);
    show("killed", pid);
    pid = waitpid(-1, NULL, 0);
    printf("no child %d %d\n", (int)pid, errno == ECHILD);

    int back[2];
    if (pipe(back))
        return 1;
    pid = fork();
    if (pid == 0) {
        signal(SIGPIPE, SIG_DFL);
        close(back[0]);
        for (;;)
            if (write(back[1], "y\n", 2) < 0)
                _exit(5);
    }
    close(back[1]);
    n = read(back[0], buf, 2);
    close(back[0]);
    printf("first %zd %c\n", n, buf[0]);
    show("sigpipe", pid);
    printf("sigchld %d\n", children > 0);
    return 0;
}
