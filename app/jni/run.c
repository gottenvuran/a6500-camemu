// Emulation thread. Task 4: paced by the clock (one frame per 16.742 ms).
#include "run.h"

#include <android/log.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "video.h"

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "CamEmu", __VA_ARGS__)
#define FRAME_NS 16742706LL   // 70224 cycles at 4194304 Hz

static pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static pthread_t thread;
static int started;
static Emu *emu;
static int running;
static int loaded;
static unsigned buttons;

static long long now_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000000LL + t.tv_nsec;
}

static void sleep_until(long long t) {
    struct timespec ts = { (time_t)(t / 1000000000LL), (long)(t % 1000000000LL) };
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, NULL) != 0) {}
}

static void *run_main(void *arg) {
    long long next = 0;
    unsigned last_drawn = 0;
    int frames = 0;
    long long t_log = now_ns();
    for (;;) {
        pthread_mutex_lock(&m);
        if (!running) {
            while (!running) pthread_cond_wait(&cv, &m);
            next = now_ns();
            last_drawn = emu_frames_drawn(emu);
        }
        emu_set_buttons(emu, buttons);
        emu_run_frame(emu);
        unsigned d = emu_frames_drawn(emu);
        if (d != last_drawn) {
            last_drawn = d;
            video_post_frame(emu_frame(emu));
        }
        if (emu_error(emu)) {
            LOG("game stopped: %s", emu_error(emu));
            running = 0;
            pthread_cond_broadcast(&cv);
        }
        pthread_mutex_unlock(&m);

        frames++;
        long long t = now_ns();
        if (t - t_log >= 5000000000LL) {
            LOG("emu fps %.1f", frames * 1e9 / (t - t_log));
            frames = 0;
            t_log = t;
        }
        next += FRAME_NS;
        if (t < next) sleep_until(next);
        else if (t - next > 100000000LL) next = t;   // fell far behind: do not race to catch up
    }
    return NULL;
}

int run_load(const uint8_t *rom, size_t len, char *err, size_t errlen) {
    pthread_mutex_lock(&m);
    running = 0;
    if (!emu) emu = emu_new();
    int r = emu ? emu_load(emu, rom, len, err, errlen) : -1;
    if (r == 0) {
        loaded = 1;
        emu_set_frame_skip(emu, 1);   // the screen shows 30 of the 60 frames
        LOG("loaded \"%s\", %u bytes, battery RAM %u", emu_title(emu), (unsigned)len, (unsigned)emu_save_size(emu));
    }
    if (!started && emu) {
        started = 1;
        pthread_create(&thread, NULL, run_main, NULL);
    }
    pthread_mutex_unlock(&m);
    return r;
}

void run_set_buttons(unsigned pressed) {
    pthread_mutex_lock(&m);
    if (pressed != buttons) LOG("buttons 0x%02X", pressed);
    buttons = pressed;
    pthread_mutex_unlock(&m);
}

unsigned run_buttons(void) {
    pthread_mutex_lock(&m);
    unsigned b = buttons;
    pthread_mutex_unlock(&m);
    return b;
}

void run_set_running(int on) {
    pthread_mutex_lock(&m);
    running = on && loaded && started && !emu_error(emu);
    pthread_cond_broadcast(&cv);
    pthread_mutex_unlock(&m);   // the thread runs frames only while holding m: none is in progress now
}

const char *run_error(char *out, size_t len) {
    pthread_mutex_lock(&m);
    const char *e = emu ? emu_error(emu) : NULL;
    if (e) snprintf(out, len, "%s", e);
    pthread_mutex_unlock(&m);
    return e ? out : NULL;
}

Emu *run_lock(void) {
    pthread_mutex_lock(&m);
    return loaded ? emu : NULL;
}

void run_unlock(void) { pthread_mutex_unlock(&m); }
