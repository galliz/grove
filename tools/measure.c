/* measure <grove> [seconds] - CPU time (user + kernel) and resident memory of
 * every scene, each running in its own pseudo-terminal. The reader only discards
 * output, so terminal rendering is deliberately not part of these numbers. */
#define _GNU_SOURCE
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    char name[24];
    int fd, w, h;
    pid_t pid;
    long long cpu0, bytes;
} Run;

static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

static long long cpu_ns(pid_t p) { /* nanoseconds on a CPU, from the scheduler */
    char path[64];
    long long v = 0;
    snprintf(path, sizeof path, "/proc/%d/schedstat", p);
    FILE *f = fopen(path, "r");
    if (f) {
        if (fscanf(f, "%lld", &v) != 1) v = 0;
        fclose(f);
    }
    return v;
}

static long peak_kib(pid_t p) {
    char path[64], line[256];
    long v = 0;
    snprintf(path, sizeof path, "/proc/%d/status", p);
    FILE *f = fopen(path, "r");
    while (f && fgets(line, sizeof line, f))
        if (sscanf(line, "VmHWM: %ld", &v) == 1) break;
    if (f) fclose(f);
    return v;
}

static void launch(Run *r, const char *program) {
    r->fd = posix_openpt(O_RDWR | O_NOCTTY | O_CLOEXEC | O_NONBLOCK);
    grantpt(r->fd);
    unlockpt(r->fd);
    char pts[64];
    snprintf(pts, sizeof pts, "%s", ptsname(r->fd));
    struct winsize ws = {.ws_col = (unsigned short)r->w, .ws_row = (unsigned short)r->h};
    ioctl(r->fd, TIOCSWINSZ, &ws);
    r->pid = fork();
    if (!r->pid) {
        setsid();
        int s = open(pts, O_RDWR);
        dup2(s, 0), dup2(s, 1), dup2(s, 2);
        setenv("TERM", "xterm-256color", 1);
        setenv("LC_ALL", "C.UTF-8", 1);
        execl(program, "grove", r->name, "--seed", "7", (char *)NULL);
        _exit(127);
    }
}

static void drain(Run *r, int n, double until) {
    static char b[65536];
    struct pollfd p[64];
    while (now() < until) {
        for (int i = 0; i < n; i++) p[i] = (struct pollfd){r[i].fd, POLLIN, 0};
        poll(p, (nfds_t)n, 50);
        for (int i = 0; i < n; i++) {
            ssize_t k;
            while ((k = read(r[i].fd, b, sizeof b)) > 0) r[i].bytes += k;
        }
    }
}

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    double seconds = argc > 2 ? atof(argv[2]) : 25;
    static const int size[2][2] = {{100, 30}, {200, 60}};
    static const double goal[2] = {1.0, 2.0};
    Run run[64];
    int n = 0;
    char cmd[512];
    snprintf(cmd, sizeof cmd, "%s list", argv[1]);
    FILE *f = popen(cmd, "r");
    char name[24];
    while (f && fscanf(f, "%23s", name) == 1)
        for (int k = 0; k < 2; k++) {
            run[n] = (Run){.w = size[k][0], .h = size[k][1]};
            memcpy(run[n++].name, name, sizeof name);
        }
    if (f) pclose(f);
    /* Each process is almost always asleep, so they can share the measuring window. */
    for (int i = 0; i < n; i++) launch(&run[i], argv[1]);
    drain(run, n, now() + 2);
    for (int i = 0; i < n; i++) run[i].cpu0 = cpu_ns(run[i].pid), run[i].bytes = 0;
    double t0 = now();
    drain(run, n, t0 + seconds);
    double took = now() - t0;
    printf("%-15s | %-31s | %-31s\n%-15s | %8s %10s %9s  | %8s %10s %9s\n", "", "100 x 30", "200 x 60", "scene", "CPU %", "peak KiB", "KB/s", "CPU %", "peak KiB", "KB/s");
    int over = 0;
    for (int i = 0; i < n; i++) {
        double cpu = (double)(cpu_ns(run[i].pid) - run[i].cpu0) / 1e7 / took;
        long mem = peak_kib(run[i].pid);
        if (i % 2 == 0) printf("%-15s ", run[i].name);
        printf("| %8.3f %10ld %9.1f  ", cpu, mem, (double)run[i].bytes / took / 1000);
        if (i % 2) putchar('\n');
        over += cpu > goal[i % 2] || mem > 5120 || mem == 0;
        kill(run[i].pid, SIGINT);
    }
    for (int i = 0; i < n; i++) {
        close(run[i].fd);
        waitpid(run[i].pid, NULL, 0);
    }
    printf("%s over %.0f s (goals: 1%% and 2%% of one core, 5120 KiB)\n", over ? "GOALS MISSED" : "all goals met", took);
    return over != 0;
}
