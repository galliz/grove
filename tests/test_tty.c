/* test_tty <grove> <case> - runs the real program in a pseudo-terminal, under a
 * small job-control parent like a shell, and watches what the terminal sees. */
#define _GNU_SOURCE
#include "vt.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

static int failures;
#define CHECK(cond, ...)                                      \
    do {                                                      \
        if (!(cond)) {                                        \
            failures++;                                       \
            printf("FAIL %s:%d ", __FILE__, __LINE__);        \
            printf(__VA_ARGS__);                              \
            putchar('\n');                                    \
        }                                                     \
    } while (0)

static const char *program;
static Vt vt;
static int master, reports, commands;
static pid_t leader, child;
static struct termios original;

typedef struct {
    char kind; /* P pid, S stopped, E exited, K killed */
    int value;
} Report;

static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

static void size(int w, int h) {
    struct winsize ws = {.ws_col = (unsigned short)w, .ws_row = (unsigned short)h};
    ioctl(master, TIOCSWINSZ, &ws);
}

static void start(int w, int h, char *const args[]) {
    int rep[2], cmd[2];
    master = posix_openpt(O_RDWR | O_NOCTTY | O_CLOEXEC);
    grantpt(master);
    unlockpt(master);
    char name[64];
    snprintf(name, sizeof name, "%s", ptsname(master));
    if (pipe2(rep, O_CLOEXEC) || pipe2(cmd, O_CLOEXEC)) exit(3);
    size(w, h);
    vt_init(&vt, w, h);
    tcgetattr(master, &original); /* before the program can change anything */
    leader = fork();
    if (!leader) {
        close(master); /* or closing our copy would not hang up the terminal */
        setsid();
        int s = open(name, O_RDWR); /* becomes the controlling terminal */
        signal(SIGTTOU, SIG_IGN);
        signal(SIGHUP, SIG_IGN);
        pid_t p = fork();
        if (!p) {
            setpgid(0, 0);
            tcsetpgrp(s, getpid());
            signal(SIGTTOU, SIG_DFL);
            signal(SIGHUP, SIG_DFL);
            dup2(s, 0), dup2(s, 1), dup2(s, 2);
            close(s);
            setenv("TERM", "xterm-256color", 1);
            setenv("LANG", "C.UTF-8", 1);
            unsetenv("LC_ALL"), unsetenv("LC_CTYPE"), unsetenv("NO_COLOR"), unsetenv("COLORTERM");
            execv(program, args);
            _exit(127);
        }
        setpgid(p, p);
        Report r = {'P', p};
        if (write(rep[1], &r, sizeof r) < 0) _exit(1);
        for (;;) {
            int st;
            if (waitpid(p, &st, WUNTRACED) < 0) _exit(0);
            bool stopped = WIFSTOPPED(st);
            r = stopped ? (Report){'S', WSTOPSIG(st)} : WIFEXITED(st) ? (Report){'E', WEXITSTATUS(st)} : (Report){'K', WTERMSIG(st)};
            if (stopped) tcsetpgrp(s, getpgrp());
            if (write(rep[1], &r, sizeof r) < 0) _exit(1);
            if (!stopped) _exit(0);
            char go;
            if (read(cmd[0], &go, 1) != 1) _exit(0);
            tcsetpgrp(s, p);
            kill(-p, SIGCONT);
        }
    }
    close(rep[1]);
    close(cmd[0]);
    reports = rep[0];
    commands = cmd[1];
    fcntl(master, F_SETFL, O_NONBLOCK);
    Report r;
    if (read(reports, &r, sizeof r) != sizeof r) exit(3);
    child = r.value;
}

/* Feeds the emulator for a while; returns early with a report if one arrives. */
static Report watch(double seconds) {
    double end = now() + seconds;
    Report r = {0};
    char b[65536];
    for (;;) {
        struct pollfd p[2] = {{master, POLLIN, 0}, {reports, POLLIN, 0}};
        double left = end - now();
        if (left <= 0) break;
        poll(p, 2, (int)(left * 1000) + 1);
        ssize_t n;
        while ((n = read(master, b, sizeof b)) > 0) vt_feed(&vt, b, (size_t)n);
        if (p[1].revents & POLLIN) {
            if (read(reports, &r, sizeof r) != sizeof r) r.kind = '?';
            /* the report can overtake the last output, which the kernel passes on by itself */
            while (poll(p, 1, 60) > 0 && (n = read(master, b, sizeof b)) > 0) vt_feed(&vt, b, (size_t)n);
            break;
        }
    }
    return r;
}

static void type(const char *s, size_t n) {
    while (n) {
        ssize_t k = write(master, s, n);
        if (k > 0) s += k, n -= (size_t)k;
        else if (errno == EAGAIN) watch(0.02);
        else break;
    }
}

static int painted(void) {
    int n = 0;
    for (int i = 0; i < vt.w * vt.h; i++) n += vt.cell[i] != 0xFFFFFFFF && (vt.cell[i] & 0xFFFF) != ' ';
    return n;
}
static int unpainted(void) {
    int n = 0;
    for (int i = 0; i < vt.w * vt.h; i++) n += vt.cell[i] == 0xFFFFFFFF;
    return n;
}

static void check_running(const char *when) {
    CHECK(vt.alt && !vt.cursor && !vt.wrap, "%s: alternate screen %d, cursor %d, wrap %d", when, vt.alt, vt.cursor, vt.wrap);
    CHECK(vt.bg_set, "%s: no black background", when);
    CHECK(painted() > 15, "%s: only %d inked cells", when, painted());
    CHECK(unpainted() == 0, "%s: %d cells were never filled", when, unpainted());
    CHECK(!vt.bad, "%s: %s", when, vt.why);
}

static void check_restored(const char *when) {
    CHECK(!vt.alt && vt.cursor && vt.wrap && !vt.sync && !vt.mouse, "%s: alternate screen %d, cursor %d, wrap %d, sync %d, mouse %d", when, vt.alt, vt.cursor, vt.wrap, vt.sync, vt.mouse);
    CHECK(vt.fg == -1 && !vt.bg_set, "%s: colours were not reset", when);
    CHECK(vt.entered == vt.left, "%s: entered %d times, left %d", when, vt.entered, vt.left);
    CHECK(!vt.bad, "%s: %s", when, vt.why);
    struct termios t;
    tcgetattr(master, &t);
    CHECK(t.c_lflag == original.c_lflag && t.c_iflag == original.c_iflag && t.c_oflag == original.c_oflag, "%s: tty modes changed", when);
}

static Report finish(const char *when, int want_kind, int want) {
    Report r = watch(3);
    CHECK(r.kind == want_kind && r.value == want, "%s: ended with %c %d, expected %c %d", when, r.kind ? r.kind : '-', r.value, want_kind, want);
    if (r.kind != 'E' && r.kind != 'K') kill(child, SIGKILL);
    waitpid(leader, NULL, 0);
    return r;
}

static void lifecycle(void) {
    static const int s[][2] = {{80, 24}, {100, 30}, {200, 60}, {34, 46}, {18, 6}};
    for (int i = 0; i < 5; i++) {
        char *args[] = {"grove", "lake", i == 1 ? NULL : "--sync", NULL};
        start(s[i][0], s[i][1], args);
        double t0 = now();
        while (vt.cell[0] == 0xFFFFFFFF && now() - t0 < 2) watch(0.005);
        CHECK(now() - t0 < 0.5, "first frame took %.0f ms", (now() - t0) * 1000);
        watch(0.5);
        check_running("running");
        type("\x03", 1);
        finish("Ctrl+C", 'E', 130);
        check_restored("after Ctrl+C");
    }
}

static void resize(void) {
    char *args[] = {"grove", "fire", NULL};
    start(100, 30, args);
    watch(0.4);
    for (int i = 0; i < 40; i++) { /* a drag: many sizes in quick succession */
        size(40 + i * 4, 12 + i);
        usleep(4000);
        char b[65536];
        while (read(master, b, sizeof b) > 0) {}
    }
    static const int s[][2] = {{160, 50}, {20, 6}, {3, 2}, {1, 1}, {30, 60}, {200, 60}, {80, 24}};
    for (int i = 0; i < 7; i++) {
        size(s[i][0], s[i][1]);
        /* output for the previous size may still be queued: let it drain, then judge */
        char b[65536];
        double end = now() + 0.15;
        while (now() < end) {
            if (read(master, b, sizeof b) <= 0) usleep(2000);
        }
        vt_size(&vt, s[i][0], s[i][1]);
        vt.bad = 0;
        vt.esc_len = -1;
        vt.alt = true, vt.cursor = vt.wrap = false;
        kill(child, SIGWINCH); /* asks for a full repaint at an unchanged size */
        watch(0.3);
        if (s[i][0] >= 20) check_running("after resize");
        else CHECK(!vt.bad && !unpainted(), "%dx%d: %s", s[i][0], s[i][1], vt.why);
    }
    vt.entered = vt.left + 1;
    type("\x03", 1);
    finish("Ctrl+C", 'E', 130);
    check_restored("after resizing");
}

static void suspend(void) {
    char *args[] = {"grove", "deep", NULL};
    start(100, 30, args);
    watch(0.5);
    for (int i = 0; i < 3; i++) {
        type("\x1a", 1);
        Report r = watch(3);
        CHECK(r.kind == 'S', "Ctrl+Z did not suspend (%c %d)", r.kind ? r.kind : '-', r.value);
        check_restored("suspended");
        if (i == 1) size(72, 20), vt_size(&vt, 72, 20); /* resized while asleep */
        if (write(commands, "c", 1) != 1) exit(3);
        r = watch(0.5);
        CHECK(!r.kind, "did not survive resuming (%c %d)", r.kind, r.value);
        check_running("resumed");
    }
    kill(child, SIGSTOP); /* cannot be caught; the screen must recover afterwards */
    Report r = watch(3);
    CHECK(r.kind == 'S', "SIGSTOP");
    if (write(commands, "c", 1) != 1) exit(3);
    watch(0.5);
    check_running("after SIGSTOP");
    type("\x03", 1);
    finish("Ctrl+C", 'E', 130);
    check_restored("after resuming");
}

static void signals(void) {
    static const int s[] = {SIGTERM, SIGHUP, SIGQUIT, SIGSEGV, SIGABRT};
    for (int i = 0; i < 5; i++) {
        char *args[] = {"grove", "snow", NULL};
        start(80, 24, args);
        watch(0.3);
        kill(child, s[i]);
        finish(strsignal(s[i]), 'K', s[i]);
        check_restored(strsignal(s[i]));
    }
}

static void hangup(void) { /* closing the window must not leave a process behind */
    char *args[] = {"grove", "ocean", NULL};
    start(80, 24, args);
    watch(0.3);
    close(master);
    Report r = {0};
    struct pollfd p = {reports, POLLIN, 0};
    poll(&p, 1, 3000);
    if (p.revents & POLLIN && read(reports, &r, sizeof r) != sizeof r) r.kind = 0;
    CHECK(r.kind == 'E' || r.kind == 'K', "still running after the terminal closed");
    if (!r.kind) kill(child, SIGKILL);
    waitpid(leader, NULL, 0);
}

static void keys(void) { /* stray typing changes nothing and cannot block Ctrl+C; q and Esc end a scene */
    char *args[] = {"grove", "night", NULL};
    start(80, 24, args);
    watch(0.3);
    char junk[256];
    memset(junk, 'x', sizeof junk);
    junk[100] = '\n';
    junk[200] = 0x13; /* Ctrl+S must not freeze the picture */
    for (int i = 0; i < 30; i++) {
        type(junk, sizeof junk);
        watch(0.1);
    }
    CHECK(!vt.bad, "typed keys disturbed the screen: %s", vt.why);
    type("\x03", 1);
    finish("Ctrl+C", 'E', 130);
    check_restored("after typing");

    static const struct { const char *keys; int len; const char *name; } out[] = {{"q", 1, "q"}, {"Q", 1, "Q"}, {"\x1b", 1, "Esc"}, {"xx\x1b[Aq", 6, "q after others"}};
    for (size_t i = 0; i < sizeof out / sizeof *out; i++) {
        char *snow[] = {"grove", "snow", "--sync", NULL};
        start(80, 24, snow);
        watch(0.5);
        int before = vt.updates;
        for (int k = 0; k < 100; k++) type("x\x1b[B\x1bq \r", 8), watch(0.01); /* arrows, Alt+q, Enter: none of it ends a scene, or speeds it up */
        CHECK(vt.updates - before >= 6 && vt.updates - before <= 18, "%d frames in a second of typing", vt.updates - before);
        check_running("typing");
        double t0 = now();
        type(out[i].keys, (size_t)out[i].len);
        finish(out[i].name, 'E', 0);
        CHECK(now() - t0 < 0.5, "%s took %.0f ms", out[i].name, (now() - t0) * 1000);
        check_restored(out[i].name);
    }
    char *slow[] = {"grove", "night", "--fps", "1", NULL}; /* not only when the next frame is due */
    start(80, 24, slow);
    watch(0.3);
    double t0 = now();
    type("q", 1);
    finish("q between frames", 'E', 0);
    CHECK(now() - t0 < 0.3, "q between frames took %.0f ms", (now() - t0) * 1000);
}

/* Looks for a text on the screen and tells where it begins. */
static bool shows(const char *s, int *x, int *y) {
    int n = (int)strlen(s);
    for (int i = 0; i + n <= vt.w * vt.h; i++) {
        int k = 0;
        while (k < n && (vt.cell[i + k] & 0xFFFF) == (unsigned char)s[k]) k++;
        if (k == n && i % vt.w + n <= vt.w) {
            if (x) *x = i % vt.w, *y = i / vt.w;
            return true;
        }
    }
    return false;
}

static void press(const char *keys, const char *expect, bool launcher) {
    type(keys, strlen(keys));
    double end = now() + 2;
    while (now() < end && (shows("enter", NULL, NULL) != launcher || (expect && !shows(expect, NULL, NULL)))) watch(0.02);
    CHECK(shows("enter", NULL, NULL) == launcher, "'%s' shows the %s", expect ? expect : "a key", launcher ? "scene" : "launcher");
    if (expect) CHECK(shows(expect, NULL, NULL), "'%s' does not appear", expect);
    CHECK(vt.mouse == launcher, "mouse reports are %s", vt.mouse ? "on in a scene" : "off in the launcher");
    CHECK(!vt.bad && vt.alt && !unpainted(), "'%s': %s", expect ? expect : "a key", vt.why);
}

static void launcher(void) { /* choosing by keys and by mouse, there and back, and every way out */
    char *args[] = {"grove", NULL}, click[64];
    int x = 0, y = 0;
    start(100, 30, args);
    press("", "[ night ]", true);
    CHECK(shows("g r o v e", NULL, NULL) && shows(" settings ", NULL, NULL), "the page is incomplete");
    press("\x1b[C", "[ aurora ]", true);
    press("\x1bOB", "[ fireflies ]", true); /* the other way terminals send arrows */
    press("\x1b[A\x1b[D", "[ night ]", true);
    press("p", "[ pond ]", true);
    press("\r", NULL, false);
    watch(0.3);
    int before = painted();
    CHECK(before > 60, "pond shows %d cells", before);
    press("x\x1b[A\x1b[<35;5;5M", NULL, false); /* nothing that a scene reacts to */
    press("\x1b", "[ pond ]", true);
    CHECK(shows(" ocean ", &x, &y), "ocean");
    snprintf(click, sizeof click, "\x1b[<35;%d;%dM", x + 1, y - 1); /* only passing over it */
    press(click, "[ ocean ]", true);
    snprintf(click, sizeof click, "\x1b[<0;%d;%dM\x1b[<0;%d;%dm", x + 1, y - 1, x + 1, y - 1);
    press(click, NULL, false);
    press("q", "[ ocean ]", true); /* like Esc: back, not out */
    press("\x1b[F", "[ settings ]", true);
    type("\r", 1);
    watch(0.2);
    CHECK(shows("S e t t i n g s", NULL, NULL) && !shows(" ocean ", NULL, NULL), "the settings page");
    press("q", "[ settings ]", true);
    press("\x1b[D", "[ random ]", true);
    press("\n", NULL, false);

    type("\x1a", 1); /* sleeping in a scene, then in the launcher */
    Report r = watch(3);
    CHECK(r.kind == 'S', "Ctrl+Z in a scene");
    check_restored("suspended in a scene");
    if (write(commands, "c", 1) != 1) exit(3);
    watch(0.4);
    press("\x1b", "[ random ]", true);
    type("\x1a", 1);
    r = watch(3);
    CHECK(r.kind == 'S', "Ctrl+Z in the launcher");
    check_restored("suspended in the launcher");
    size(60, 20), vt_size(&vt, 60, 20);
    if (write(commands, "c", 1) != 1) exit(3);
    watch(0.4);
    press("\x1b[D", "[ deep ]", true); /* still listens, at the new size */
    CHECK(!shows("|  settings", NULL, NULL), "frames in a small window");
    type("q", 1);
    finish("q", 'E', 0);
    check_restored("after q");

    static const struct { const char *keys; int code; } out[] = {{"\x1b", 0}, {"q", 0}, {"\x03", 130}, {"\rqq", 0}, {"\r\x03", 130}};
    for (size_t i = 0; i < sizeof out / sizeof *out; i++) {
        char *eco[] = {"grove", "--eco", "--seed", "3", NULL};
        start(i & 1 ? 40 : 120, i & 1 ? 12 : 30, eco);
        press("", "night", true);
        for (const char *k = out[i].keys; *k; k++) type(k, 1), watch(k[1] ? 0.3 : 0);
        finish("leaving", 'E', out[i].code);
        check_restored("after leaving");
    }

    start(80, 24, args); /* closing the window */
    press("", "[ night ]", true);
    close(master);
    struct pollfd p = {reports, POLLIN, 0};
    poll(&p, 1, 3000);
    r.kind = 0;
    if (p.revents & POLLIN && read(reports, &r, sizeof r) != sizeof r) r.kind = 0;
    CHECK(r.kind == 'E' || r.kind == 'K', "the launcher still runs after the terminal closed");
    if (r.kind != 'E' && r.kind != 'K') kill(child, SIGKILL);
    waitpid(leader, NULL, 0);
}

/* Runs a command line without a terminal; returns the exit code and its output. */
static int run(const char *line, char *text, size_t cap) {
    char cmd[512];
    snprintf(cmd, sizeof cmd, "%s %s 2>&1", program, line);
    FILE *f = popen(cmd, "r");
    size_t n = fread(text, 1, cap - 1, f);
    text[n] = 0;
    char rest[4096];
    while (fread(rest, 1, sizeof rest, f) > 0) {}
    int st = pclose(f);
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

static void records(const char *line, Vt *into) { /* what a recording of 100 by 30 ends with */
    static char t[1 << 20];
    CHECK(run(line, t, sizeof t) == 0, "'%s'", line);
    vt_init(into, 100, 30);
    vt_feed(into, t, strlen(t));
}

static int unlike(const Vt *v) {
    int n = 0;
    for (int i = 0; i < 100 * 30; i++) n += (vt.cell[i] & 0xFFFF) != (v->cell[i] & 0xFFFF) || ((v->cell[i] & 0xFFFF) != ' ' && vt.cell[i] != v->cell[i]);
    return n;
}

static int to_scene(char *const args[], const char *keys, double seconds) { /* from the launcher, if there are keys */
    start(100, 30, args);
    if (keys) press("", "[ night ]", true), press(keys, NULL, false);
    int before = vt.updates;
    watch(seconds);
    before = vt.updates - before;
    type("\x03", 1);
    finish("Ctrl+C", 'E', 130);
    return before;
}

/* Settings reach the scenes, last until the next time, and leave the command line alone. */
static void chosen_settings(void) {
    static Vt plain, set, mixed;
    static const char want[] = "speed = slow\nactivity = less\nmoon = crescent\neco mode = on\n";
    char *slow[] = {"grove", "--seed", "3", "--fps", "1", NULL}, path[4096], got[256] = "";
    setenv("COLUMNS", "100", 1), setenv("LINES", "30", 1);
    /* the second frame, a quarter of a second later: at one per second there is time to look at it */
    records("ocean --seed 3 --fps 4 --frames 2 --moon 0.5", &plain);
    records("ocean --seed 3 --fps 4 --frames 2 --moon 0.12 --speed 0.5 --intensity 0.5", &set);
    records("ocean --seed 3 --fps 4 --frames 2 --moon 0.5 --speed 2 --intensity 0.5", &mixed);

    start(100, 30, slow);
    press("", "[ night ]", true);
    press("\x1b[F", "[ settings ]", true);
    type("\r", 1), watch(0.2);
    CHECK(shows("[ live ]", NULL, NULL) && shows("[ off ]", NULL, NULL), "settings are not normal at first");
    type("\x1b[D\x1b[B\x1b[D\x1b[B\x1b[C\x1b[B ", 19), watch(0.2);
    static const char *const now_set[] = {"[ slow ]", "[ less ]", "[ crescent ]", "[ on ]"};
    for (int i = 0; i < 4; i++) CHECK(shows(now_set[i], NULL, NULL), "%s is missing", now_set[i]);
    press("\x1b", "[ settings ]", true);
    press("o", "[ ocean ]", true);
    press("\r", NULL, false);
    watch(1.4);
    CHECK(unlike(&set) == 0, "%d cells of ocean are not as the settings say", unlike(&set));
    CHECK(unlike(&plain) > 100, "the settings change only %d cells", unlike(&plain));
    press("q", "[ ocean ]", true);
    type("q", 1);
    finish("q", 'E', 0);
    check_restored("after setting");
    snprintf(path, sizeof path, "%s/grove/settings", getenv("XDG_CONFIG_HOME"));
    FILE *f = fopen(path, "r");
    if (f) got[fread(got, 1, sizeof got - 1, f)] = 0, fclose(f);
    CHECK(!strcmp(got, want), "saved: %s", got);

    to_scene(slow, "o\r", 1.4); /* the next day */
    CHECK(unlike(&set) == 0, "%d cells differ after starting again", unlike(&set));
    char *faster[] = {"grove", "--seed", "3", "--fps", "1", "--speed", "2", "--moon", "0.5", NULL};
    to_scene(faster, "o\r", 1.4);
    CHECK(unlike(&mixed) == 0, "%d cells differ although the command line comes first", unlike(&mixed));
    char *named[] = {"grove", "ocean", "--seed", "3", "--fps", "1", "--moon", "0.5", NULL};
    to_scene(named, NULL, 1.4);
    CHECK(unlike(&plain) == 0, "%d cells differ because settings reach a scene started by name", unlike(&plain));

    char *fire[] = {"grove", "--sync", NULL}, *alone[] = {"grove", "fire", "--sync", NULL};
    int less = to_scene(fire, "f\r", 2), usual = to_scene(alone, NULL, 2);
    CHECK(less >= 20 && less <= 26, "eco mode draws %d frames in 2 seconds", less);
    CHECK(usual >= 31, "fire by name draws %d frames in 2 seconds", usual);
}

static void options(void) {
    static char t[1 << 20];
    CHECK(run("list", t, sizeof t) == 0, "list");
    int lines = 0;
    for (char *p = t; *p; p++) lines += *p == '\n';
    CHECK(lines == 14 && !strncmp(t, "fire\nrain\nstorm\n", 16), "list printed %d lines", lines);
    CHECK(run("--help", t, sizeof t) == 0, "--help");
    static const char *const opt[] = {"--eco", "--fps", "--speed", "--intensity", "--seed", "--mono", "--ascii", "--colors", "--sync", "--frames", "--moon", "--help"};
    for (size_t i = 0; i < sizeof opt / sizeof *opt; i++) CHECK(strstr(t, opt[i]) != NULL, "help omits %s", opt[i]);
    static const char *const bad[] = {"nosuch", "aurora-curtains", "--nosuch", "--fps", "--fps 0", "--fps abc", "--fps 61", "--colors 12", "--colors=", "--speed -1", "--intensity nan", "--moon 1.2", "--moon full", "--frames 0", "--eco=1", "fire rain", ""};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) CHECK(run(bad[i], t, sizeof t) == 2, "'%s' should be refused", bad[i]);
    static const char *const good[] = {"random --frames 2", "rain --frames=3 --fps=24 --speed 2 --intensity 0.5", "lake --frames 2 --eco --mono --ascii --sync", "--frames 2", "ocean --frames 2 --moon 0.2"};
    for (size_t i = 0; i < sizeof good / sizeof *good; i++) CHECK(run(good[i], t, sizeof t) == 0, "'%s' should work", good[i]);
    CHECK(run("fire --frames 4 --colors 8 --ascii --seed 1", t, sizeof t) == 0 && !strstr(t, "38;5") && !strstr(t, "48;5"), "8-colour output uses 256-colour codes");
    for (char *p = t; *p; p++)
        if (*p & 0x80) {
            CHECK(0, "--ascii printed a non-ASCII byte");
            break;
        }
    run("fire --frames 4 --mono --seed 1", t, sizeof t);
    vt_init(&vt, 80, 24);
    vt_feed(&vt, t, strlen(t));
    for (int i = 0; i < 80 * 24; i++) /* 0xFFFF: the default foreground */
        if (vt.cell[i] != ' ' && vt.cell[i] >> 16 != 0xFFFF) {
            CHECK(0, "--mono set a foreground colour");
            break;
        }
}

static void pipes(void) { /* recording is reproducible and leaves the terminal clean */
    static char a[1 << 21], b[1 << 21];
    CHECK(run("ocean --frames 30 --seed 42", a, sizeof a) == 0, "record");
    CHECK(run("ocean --frames 30 --seed 42", b, sizeof b) == 0, "record again");
    CHECK(!strcmp(a, b), "the same seed recorded different frames");
    vt_init(&vt, 80, 24);
    vt_feed(&vt, a, strlen(a));
    CHECK(!vt.alt && vt.cursor && vt.wrap && !vt.bad && painted() > 40, "recording is not self-contained: %s", vt.why);
}

int main(int argc, char **argv) {
    static const struct {
        const char *name;
        void (*fn)(void);
    } test[] = {{"lifecycle", lifecycle}, {"resize", resize}, {"suspend", suspend}, {"signals", signals},
                {"hangup", hangup},       {"keys", keys},     {"launcher", launcher}, {"settings", chosen_settings}, {"options", options}, {"pipe", pipes}};
    if (argc < 3) return 2;
    program = argv[1];
    signal(SIGPIPE, SIG_IGN);
    char home[] = "/tmp/grove-tty-XXXXXX", file[64]; /* nobody's own settings are read or changed here */
    if (!mkdtemp(home)) return 3;
    setenv("XDG_CONFIG_HOME", home, 1);
    for (size_t i = 0; i < sizeof test / sizeof *test; i++)
        if (!strcmp(test[i].name, argv[2])) {
            test[i].fn();
            snprintf(file, sizeof file, "%s/grove/settings", home), remove(file);
            snprintf(file, sizeof file, "%s/grove", home), remove(file);
            remove(home);
            printf("%-4s tty-%s\n", failures ? "FAIL" : "ok", argv[2]);
            return failures != 0;
        }
    return 2;
}
