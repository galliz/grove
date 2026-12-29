/* Command line, terminal lifecycle and the frame clock. */
#define _GNU_SOURCE
#include "launcher.h"
#include "output.h"
#include "settings.h"

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

/* ---------- options ---------- */

typedef struct {
    const Scene *scene; /* NULL: the launcher */
    double fps, speed, intensity; /* fps 0: as the scene likes it. The others are 0 until something sets them */
    long frames;
    uint32_t seed;
    ColorMode colors;
    bool seeded, eco, ascii, sync, stepped;
    double moon; /* below zero: follow the clock */
} Options;

static void die(const char *fmt, const char *arg) {
    fputs("grove: ", stderr);
    fprintf(stderr, fmt, arg);
    fputs("\nTry 'grove --help'.\n", stderr);
    exit(2);
}

static void print_scenes(FILE *f, bool about) {
    for (int i = 0; i < grove_scene_count; i++) {
        if (about)
            fprintf(f, "  %-15s %s\n", grove_scenes[i]->name, grove_scenes[i]->about);
        else
            fprintf(f, "%s\n", grove_scenes[i]->name);
    }
}

static void help(void) {
    if (grove_scene_count > 1)
        puts("grove " GROVE_VERSION " - quiet nature animations for the terminal\n\n"
             "Usage:\n"
             "  grove [options]           choose a scene from a page of pictures\n"
             "  grove <scene> [options]   play a scene\n"
             "  grove random [options]    play a scene chosen at launch\n"
             "  grove list                print the scene names\n\nScenes:");
    else
        printf("grove-%s " GROVE_VERSION "\n\nUsage: grove-%s [options]\n\n", grove_scenes[0]->name,
               grove_scenes[0]->name);
    print_scenes(stdout, true);
    puts("\nOptions:\n"
         "  --eco             never exceed 12 frames per second\n"
         "  --fps N           frame rate, 1-60 (default: what each scene needs, 5-18)\n"
         "  --speed X         motion speed, 0.1-5 (default 1)\n"
         "  --intensity X     amount of activity, 0.25-2 (default 1)\n"
         "  --seed N          repeat a particular arrangement\n"
         "  --moon X          moon phase, 0 new, 0.5 full (default: tonight's)\n"
         "  --mono            no colour, only dim, normal and bold\n"
         "  --colors N        8, 16 or 256 (default: detected)\n"
         "  --ascii           plain ASCII only\n"
         "  --sync            mark every frame as one update (default: large ones)\n"
         "  --frames N        stop after N frames, with fixed time steps\n"
         "  --help            show this text\n\n"
         "Esc goes back, q quits, Ctrl+Z suspends.");
}

static double number(const char *name, const char *text, double lo, double hi) {
    char *end;
    errno = 0;
    double v = strtod(text, &end);
    if (end == text || *end || errno || !(v >= lo && v <= hi)) {
        fprintf(stderr, "grove: %s must be a number from %g to %g\n", name, lo, hi);
        exit(2);
    }
    return v;
}

static const Scene *find_scene(const char *name) {
    for (int i = 0; i < grove_scene_count; i++)
        if (!strcmp(grove_scenes[i]->name, name)) return grove_scenes[i];
    return NULL;
}

static uint32_t entropy(void) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return hash2((uint32_t)ts.tv_nsec ^ (uint32_t)ts.tv_sec, (uint32_t)getpid());
}

static const Scene *any_scene(const Scene *but) {
    const Scene *s;
    do s = grove_scenes[entropy() % (uint32_t)grove_scene_count];
    while (s == but && grove_scene_count > 1);
    return s;
}

static void detect_terminal(Options *o) {
    const char *term = getenv("TERM"), *truecolor = getenv("COLORTERM");
    const char *no_color = getenv("NO_COLOR");
    const char *loc = getenv("LC_ALL");
    if (!loc || !*loc) loc = getenv("LC_CTYPE");
    if (!loc || !*loc) loc = getenv("LANG");
    if (!term) term = "";
    o->colors = COLOR_256;
    if (!strcmp(term, "linux") || strstr(term, "16color")) o->colors = COLOR_16;
    else if (!strcmp(term, "dumb") || !strncmp(term, "vt", 2)) o->colors = COLOR_MONO;
    if (truecolor && *truecolor) o->colors = COLOR_256;
    if (no_color && *no_color) o->colors = COLOR_MONO;
    /* An explicit non-UTF-8 locale, or the Linux console font, means plain ASCII. */
    if (loc && *loc && !strcasestr(loc, "utf-8") && !strcasestr(loc, "utf8")) o->ascii = true;
    if (!strcmp(term, "linux")) o->ascii = true;
}

static void parse(Options *o, int argc, char **argv) {
    static const char *const valued[] = {"--fps", "--speed", "--intensity", "--seed", "--colors", "--frames", "--moon"};
    const char *name = NULL;
    *o = (Options){.frames = -1, .seed = entropy(), .moon = -1};
    detect_terminal(o);
    for (int i = 1; i < argc; i++) {
        char *a = argv[i], *v = NULL;
        if (a[0] != '-') {
            if (name) die("unexpected argument '%s'", a);
            name = a;
            continue;
        }
        char key[16] = {0};
        char *eq = strchr(a, '=');
        size_t n = eq ? (size_t)(eq - a) : strlen(a);
        if (n >= sizeof key) die("unknown option '%s'", a);
        memcpy(key, a, n);
        bool wants = false;
        for (size_t k = 0; k < sizeof valued / sizeof *valued; k++) wants |= !strcmp(key, valued[k]);
        if (wants) {
            v = eq ? eq + 1 : i + 1 < argc ? argv[++i] : NULL;
            if (!v) die("%s needs a value", key);
        } else if (eq) {
            die("unknown option '%s'", a);
        }
        if (!strcmp(key, "--fps")) o->fps = number(key, v, 1, 60);
        else if (!strcmp(key, "--speed")) o->speed = number(key, v, 0.1, 5);
        else if (!strcmp(key, "--intensity")) o->intensity = number(key, v, 0.25, 2);
        else if (!strcmp(key, "--seed")) o->seed = (uint32_t)number(key, v, 0, 4294967295.0), o->seeded = true;
        else if (!strcmp(key, "--moon")) o->moon = number(key, v, 0, 1);
        else if (!strcmp(key, "--frames")) o->frames = (long)number(key, v, 1, 1e9), o->stepped = true;
        else if (!strcmp(key, "--colors")) {
            int c = (int)number(key, v, 8, 256);
            if (c != 8 && c != 16 && c != 256) die("--colors must be 8, 16 or 256, not '%s'", v);
            o->colors = (ColorMode)c;
        } else if (!strcmp(key, "--eco")) o->eco = true;
        else if (!strcmp(key, "--mono")) o->colors = COLOR_MONO;
        else if (!strcmp(key, "--ascii")) o->ascii = true;
        else if (!strcmp(key, "--sync")) o->sync = true;
        else if (!strcmp(key, "--help") || !strcmp(key, "-h")) {
            help();
            exit(0);
        } else die("unknown option '%s'", a);
    }
    if (name && !strcmp(name, "list")) {
        print_scenes(stdout, false);
        exit(0);
    }
    if (!name) return;
    if (!strcmp(name, "random")) o->scene = any_scene(NULL);
    else if (!(o->scene = find_scene(name))) die("no scene called '%s'; 'grove list' prints the names", name);
}

/* Seconds until the next frame. Recordings keep one rate throughout. */
static double pause_after(const Options *o, const Grove *g) {
    if (!o->scene) return 1; /* nothing moves in the launcher */
    double fps = o->fps > 0 ? o->fps : o->stepped ? o->scene->fps : g->fps;
    return 1.0 / (o->eco && fps > 12 ? 12 : fps);
}

/* ---------- terminal ---------- */

static struct {
    int fd;
    bool tty, have_termios, mouse;
    volatile sig_atomic_t active;
    struct termios saved;
} term = {.fd = STDOUT_FILENO};

static volatile sig_atomic_t got_quit, got_winch, got_stop, got_cont;

/* CAN aborts any half-written sequence, then every mode grove changed is undone. */
static const char LEAVE[] = "\x18\x1b[?2026l\x1b[0m\x1b[?7h\x1b[?1049l\x1b[?25h";
/* Clicks, and movement where the terminal can report it, as plain numbers. Only the launcher asks for them. */
static const char MOUSE_ON[] = "\x1b[?1000h\x1b[?1003h\x1b[?1006h", MOUSE_OFF[] = "\x18\x1b[?1003l\x1b[?1000l\x1b[?1006l";

static bool write_all(void *ctx, const char *p, size_t n) {
    (void)ctx;
    while (n) {
        ssize_t k = write(term.fd, p, n);
        if (k > 0) {
            p += k;
            n -= (size_t)k;
        } else if (k < 0 && errno == EINTR) {
            if (got_quit) return false;
        } else if (k < 0 && errno == EAGAIN) {
            struct pollfd pf = {.fd = term.fd, .events = POLLOUT};
            poll(&pf, 1, 100);
            if (got_quit) return false;
        } else {
            return false;
        }
    }
    return true;
}

/* This and term_leave() make only async-signal-safe calls: they are also used when crashing. */
static void restore(const char *p, size_t n) {
    for (int tries = 0; n && tries < 50; tries++) {
        ssize_t k = write(term.fd, p, n);
        if (k > 0) p += k, n -= (size_t)k;
        else if (k < 0 && errno != EINTR && errno != EAGAIN) break;
    }
}

static void term_leave(void) {
    if (!term.active) return;
    term.active = 0;
    if (term.mouse) restore(MOUSE_OFF, sizeof MOUSE_OFF - 1);
    restore(LEAVE, sizeof LEAVE - 1);
    if (term.mouse) poll(NULL, 0, 30); /* reports still on their way are dropped with the rest of the input */
    term.mouse = false;
    if (term.have_termios) tcsetattr(term.fd, TCSAFLUSH, &term.saved);
}

static void mouse(bool on) {
    if (on == term.mouse) return;
    term.mouse = on;
    if (on) write_all(NULL, MOUSE_ON, sizeof MOUSE_ON - 1);
    else write_all(NULL, MOUSE_OFF, sizeof MOUSE_OFF - 1);
}

static void term_enter(const Options *o) {
    if (term.tty && tcgetattr(term.fd, &term.saved) == 0) {
        struct termios raw = term.saved;
        raw.c_lflag &= ~(tcflag_t)(ECHO | ECHONL | ICANON); /* ISIG stays: Ctrl+C and Ctrl+Z work */
        raw.c_iflag &= ~(tcflag_t)(IXON);                   /* Ctrl+S must not freeze the picture */
        raw.c_oflag &= ~(tcflag_t)(OPOST);                  /* no search for line breaks: none are sent */
        raw.c_cc[VMIN] = raw.c_cc[VTIME] = 0;               /* reading never waits */
        tcsetattr(term.fd, TCSANOW, &raw);
        term.have_termios = true;
    }
    char b[64];
    int n = snprintf(b, sizeof b, "\x1b[?1049h\x1b[?25l\x1b[?7l\x1b[0;%sm\x1b[2J\x1b[H",
                     output_background(o->colors));
    term.active = 1;
    write_all(NULL, b, (size_t)n);
    mouse(!o->scene);
}

/* The next key that was typed; false if there is none. Never waits, except for a moment after an Esc:
 * the keys with an arrow on them send one too, and more behind it. Every key is read, also those that
 * mean nothing: left alone they would fill the queue and block Ctrl+C. */
static bool next_key(Key *k) {
    static char typed[256];
    static size_t have;
    for (;;) {
        size_t used = key_decode(typed, have, k);
        if (used) {
            memmove(typed, typed + used, have -= used);
            return true;
        }
        struct pollfd pf = {.fd = term.fd, .events = POLLIN};
        if (have && poll(&pf, 1, 40) <= 0) {
            bool esc = have == 1;
            have = 0;
            if (esc) k->code = KEY_BACK;
            return esc;
        }
        ssize_t n = read(term.fd, typed + have, sizeof typed - have);
        if (n <= 0) return false;
        have += (size_t)n;
    }
}

static void term_size(int *w, int *h) {
    struct winsize ws = {0};
    if (term.tty && ioctl(term.fd, TIOCGWINSZ, &ws) == 0 && ws.ws_col && ws.ws_row) {
        *w = ws.ws_col;
        *h = ws.ws_row;
    } else {
        const char *c = getenv("COLUMNS"), *l = getenv("LINES");
        *w = c && atoi(c) > 0 ? atoi(c) : 80;
        *h = l && atoi(l) > 0 ? atoi(l) : 24;
    }
    *w = imin(*w, GROVE_MAX_W);
    *h = imin(*h, GROVE_MAX_H);
}

static void on_signal(int s) {
    switch (s) {
    case SIGWINCH: got_winch = 1; break;
    case SIGTSTP: got_stop = 1; break;
    case SIGCONT: got_cont = 1; break;
    default: got_quit = s;
    }
}

static void on_crash(int s) {
    term_leave();
    signal(s, SIG_DFL);
    raise(s);
}

static void handle(int s, void (*fn)(int)) {
    struct sigaction sa = {.sa_handler = fn}; /* no SA_RESTART: signals interrupt waits */
    sigemptyset(&sa.sa_mask);
    sigaction(s, &sa, NULL);
}

static void suspend(const Options *o) {
    got_stop = 0;
    term_leave();
    handle(SIGTSTP, SIG_DFL);
    raise(SIGTSTP);
    /* The process is stopped here until SIGCONT. */
    handle(SIGTSTP, on_signal);
    got_cont = 0;
    if (!got_quit) term_enter(o); /* in the background, tcsetattr stops us again */
}

/* ---------- main loop ---------- */

static double now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

/* Sleeps until the deadline, a signal or, if asked, a key; the mask swap leaves no lost-wakeup window.
 * Returns whether there is something to read. */
static bool sleep_until(double deadline, bool keys) {
    struct pollfd pf = {.fd = term.fd, .events = POLLIN};
    bool typed = false;
    sigset_t block, old;
    sigfillset(&block);
    sigprocmask(SIG_BLOCK, &block, &old);
    if (!got_quit && !got_winch && !got_stop && !got_cont) {
        double left = deadline - now();
        if (left > 0) {
            struct timespec ts = {.tv_sec = (time_t)left};
            ts.tv_nsec = (long)((left - (double)ts.tv_sec) * 1e9);
            typed = ppoll(&pf, keys, &ts, &old) > 0;
        }
    }
    sigprocmask(SIG_SETMASK, &old, NULL);
    if (typed && pf.revents & (POLLHUP | POLLERR | POLLNVAL)) got_quit = SIGHUP; /* the terminal is gone */
    return typed;
}

/* The phase follows the clock, but the scene is only redrawn once it has visibly moved. */
static bool moon_moved(const Options *o) {
    float now_at = o->moon >= 0 ? (float)o->moon : moon_phase((double)time(NULL)), by = now_at - grove_moon;
    if (by > -0.01f && by < 0.01f) return false;
    grove_moon = now_at;
    return true;
}

static Grove grove;
static Output out;

/* Takes over what the launcher's settings page says in one row. */
static void use_setting(Options *o, int row) {
    double v = settings[row].means[settings[row].now];
    switch (row) {
    case SET_SPEED: o->speed = v; break;
    case SET_ACTIVITY: o->intensity = v; break;
    case SET_MOON: o->moon = v, moon_moved(o); break;
    case SET_ECO: o->eco = v > 0; break;
    }
}

/* Does what the typed keys say, in the launcher and in a scene. False: leave grove. Esc goes back to
 * the launcher, if the scene was started there. */
static bool obey_keys(Options *o, bool menu) {
    static const Scene *last;
    Key k;
    while (next_key(&k)) {
        if (o->scene) {
            if (k.code == 'q' || (k.code == KEY_BACK && !menu)) return false;
            if (k.code == KEY_BACK) o->scene = NULL;
            continue;
        }
        Choice c = launcher_key(grove.w, grove.h, k);
        if (c == QUIT) return false;
        if (c == CHANGED) use_setting(o, launcher_setting()), settings_save();
        if (c != PLAY) continue;
        o->scene = find_scene(launcher_name());
        if (!o->scene) o->scene = any_scene(last);
        last = o->scene;
        if (!o->seeded) o->seed = entropy();
    }
    return true;
}

static bool open_scene(const Options *o, int w, int h) {
    grove_close(&grove);
    return grove_open(&grove, o->scene ? o->scene : &launcher, w, h, o->seed, (float)o->intensity);
}

int main(int argc, char **argv) {
    Options o;
    parse(&o, argc, argv);
    term.tty = isatty(term.fd);
    if (!term.tty && o.frames < 0) die("standard output is not a terminal%s (use --frames N to record)", "");
    bool keys = term.tty && (fcntl(term.fd, F_GETFL) & O_ACCMODE) == O_RDWR; /* or it was opened for writing only */
    /* Without a scene: the launcher, if someone is there to choose. */
    bool menu = !o.scene && keys && o.frames < 0 && grove_scene_count > 1;
    if (!o.scene && !menu) o.scene = grove_scenes[0];
    if (menu) { /* only the launcher looks at the settings, and what the command line says comes first */
        settings_load();
        if (!o.speed) use_setting(&o, SET_SPEED);
        if (!o.intensity) use_setting(&o, SET_ACTIVITY);
        if (o.moon < 0) use_setting(&o, SET_MOON);
        if (!o.eco) use_setting(&o, SET_ECO);
    }
    if (!o.speed) o.speed = 1;
    if (!o.intensity) o.intensity = 1;

    static const int quits[] = {SIGINT, SIGTERM, SIGHUP, SIGQUIT};
    static const int crashes[] = {SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT};
    for (size_t i = 0; i < sizeof quits / sizeof *quits; i++) handle(quits[i], on_signal);
    for (size_t i = 0; i < sizeof crashes / sizeof *crashes; i++) handle(crashes[i], on_crash);
    handle(SIGWINCH, on_signal);
    handle(SIGTSTP, on_signal);
    handle(SIGCONT, on_signal);
    handle(SIGPIPE, SIG_IGN);

    int w, h;
    term_size(&w, &h);
    moon_moved(&o);
    if (!open_scene(&o, w, h)) die("out of memory%s", "");
    output_init(&out, o.colors, o.ascii, o.sync, write_all, NULL);
    term_enter(&o);

    double last = now(), due = last, housekeeping = last + 1.0;
    double dt = 0;
    bool ok = true;
    for (long n = 0; ok && !got_quit;) {
        if (got_stop) {
            suspend(&o);
            output_invalidate(&out);
            last = due = now(); /* time asleep does not count */
            got_winch = 1;
            continue;
        }
        if (got_cont) { /* stopped and resumed behind our back */
            got_cont = 0;
            term_leave();
            term_enter(&o);
            output_invalidate(&out);
            last = due = now();
            got_winch = 1;
        }
        if (got_winch) {
            got_winch = 0;
            term_size(&w, &h);
            if (w != grove.w || h != grove.h) {
                ok = grove_resize(&grove, w, h);
                if (!ok) break;
            }
            output_invalidate(&out);
            due = now(); /* a burst of resizes must not push the schedule ahead */
        }
        grove_frame(&grove, dt * o.speed);
        ok = output_frame(&out, &grove);
        if (!ok) break;
        n++;
        if (o.frames > 0 && n >= o.frames) break;

        double step = pause_after(&o, &grove), t = now();
        due += step;
        if (due < t - step) due = t; /* fell behind: skip, do not race to catch up */
        const Scene *was = o.scene;
        bool stay = true, typed;
        do { /* a key is obeyed at once; only the launcher shows a new picture for it */
            typed = (term.tty || !o.stepped) && sleep_until(due, keys);
            if (keys) stay = obey_keys(&o, menu);
        } while (stay && o.scene == was && !(typed && !was) && (term.tty || !o.stepped) && !got_quit && !got_winch && !got_stop && !got_cont && now() < due);
        if (!stay) break;
        due = fmin(due, now());
        if (o.scene != was) {
            mouse(!o.scene);
            if (!(ok = open_scene(&o, w, h))) break;
            last = due = now();
        }
        t = now();
        dt = o.stepped ? step : t - last;
        if (dt > 0.25) dt = 0.25;
        last = t;
        if (term.tty && t >= housekeeping) {
            housekeeping = t + 1.0;
            if (!keys) tcflush(term.fd, TCIFLUSH); /* they cannot be read, only dropped */
            int nw, nh;
            term_size(&nw, &nh); /* in case a SIGWINCH went missing */
            if (nw != grove.w || nh != grove.h) got_winch = 1;
            if (moon_moved(&o) && !grove_resize(&grove, w, h)) break;
        }
    }
    term_leave();
    output_close(&out);
    grove_close(&grove);
    if (got_quit && got_quit != SIGINT) {
        signal(got_quit, SIG_DFL);
        raise(got_quit);
    }
    return got_quit ? 130 : ok ? 0 : 1;
}
