// Emulation thread. With the Sony sound session playing, the sound ring paces it: frames run while the ring holds
// less than RING_TARGET, so emulation follows the speaker's clock. Without sound, the clock paces it.
#include "run.h"

#include <android/log.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "video.h"

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "CamEmu", __VA_ARGS__)
#define FRAME_NS 16742706LL   // 70224 cycles at 4194304 Hz
#define RING 16384            // stereo frames
#define RING_TARGET 3000      // frames kept ready: the speaker sometimes takes two 1440-frame units back to back
#define MIX_WAIT_NS 20000000LL  // how long the speaker thread waits for frames still being made

static pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static pthread_t thread;
static int started;
static Emu *emu;
static volatile int running;
static int loaded;
static unsigned buttons;

// sound ring, its own lock so the speaker thread never waits for a frame to finish
static pthread_mutex_t am = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t acv = PTHREAD_COND_INITIALIZER;   // the speaker took samples
static pthread_cond_t pcv = PTHREAD_COND_INITIALIZER;   // the emulator added samples
static int16_t ring[RING * 2];
static int r_head, r_fill;          // read position and frames held
static volatile int audio_on;       // the speaker is taking samples
static int volume = 7;              // 0..10
static int underruns;
static long long marker_r, marker_w;

static long long now_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000000LL + t.tv_nsec;
}

static void sleep_until(long long t) {
    struct timespec ts = { (time_t)(t / 1000000000LL), (long)(t % 1000000000LL) };
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, NULL) != 0) {}
}

static void ring_push(const int16_t *s, int n) {
    pthread_mutex_lock(&am);
    if (n > RING) { s += (n - RING) * 2; n = RING; }
    int over = r_fill + n - RING;
    if (over > 0) {             // only without the speaker pacing us: drop the oldest
        r_head = (r_head + over) % RING;
        r_fill -= over;
    }
    int w = (r_head + r_fill) % RING;
    for (int i = 0; i < n; i++) {
        ring[w * 2] = s[i * 2];
        ring[w * 2 + 1] = s[i * 2 + 1];
        if (++w == RING) w = 0;
    }
    r_fill += n;
    pthread_cond_signal(&pcv);
    pthread_mutex_unlock(&am);
}

static void deadline_in(struct timespec *ts, long long ns) {
    clock_gettime(CLOCK_REALTIME, ts);
    long long t = ts->tv_nsec + ns;
    ts->tv_sec += (time_t)(t / 1000000000LL);
    ts->tv_nsec = (long)(t % 1000000000LL);
}

// Waits while the ring is full enough and the speaker is playing. Returns 1 if the speaker paced us.
static int wait_for_speaker(void) {
    pthread_mutex_lock(&am);
    int paced = audio_on;
    while (audio_on && running && r_fill >= RING_TARGET) {
        struct timespec ts;
        deadline_in(&ts, 50000000LL);
        pthread_cond_timedwait(&acv, &am, &ts);
    }
    pthread_mutex_unlock(&am);
    return paced;
}

static void *run_main(void *arg) {
    long long next = 0;
    unsigned last_drawn = 0;
    int frames = 0;
    long long t_log = now_ns();
    static int16_t audio[2 * EMU_AUDIO_MAX];
    for (;;) {
        pthread_mutex_lock(&m);
        if (!running) {
            while (!running) pthread_cond_wait(&cv, &m);
            next = now_ns();
            last_drawn = emu_frames_drawn(emu);
        }
        emu_set_buttons(emu, buttons);
        emu_run_frame(emu);
        int n = emu_audio_frame(emu, audio);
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
        ring_push(audio, n);

        frames++;
        long long t = now_ns();
        if (t - t_log >= 5000000000LL) {
            pthread_mutex_lock(&am);
            double lag = audio_on ? (marker_w - marker_r) * 30.0 + r_fill / 48.0 : 0;
            int u = underruns;
            pthread_mutex_unlock(&am);
            LOG("emu fps %.1f, audio %s, lag %.0f ms, underruns %d", frames * 1e9 / (t - t_log),
                audio_on ? "on" : "off", lag, u);
            frames = 0;
            t_log = t;
        }
        if (wait_for_speaker()) {
            next = now_ns();
        } else {
            next += FRAME_NS;
            t = now_ns();
            if (t < next) sleep_until(next);
            else if (t - next > 100000000LL) next = t;   // fell far behind: do not race to catch up
        }
    }
    return NULL;
}

void run_mix(int16_t *out, int frames, long long write_marker) {
    pthread_mutex_lock(&am);
    marker_w = write_marker;
    if (r_fill < frames && audio_on && running) {   // the next frame is on its way: a short wait beats a gap
        struct timespec ts;
        deadline_in(&ts, MIX_WAIT_NS);
        pthread_cond_signal(&acv);
        while (r_fill < frames && audio_on && running)
            if (pthread_cond_timedwait(&pcv, &am, &ts) == ETIMEDOUT) break;
    }
    int n = frames < r_fill ? frames : r_fill;
    int v = volume;
    for (int i = 0; i < n; i++) {
        out[i * 2] = (int16_t)(ring[r_head * 2] * v / 10);
        out[i * 2 + 1] = (int16_t)(ring[r_head * 2 + 1] * v / 10);
        if (++r_head == RING) r_head = 0;
    }
    r_fill -= n;
    if (n < frames) {
        memset(out + n * 2, 0, (size_t)(frames - n) * 4);
        if (audio_on && running) underruns++;
    }
    pthread_cond_signal(&acv);
    pthread_mutex_unlock(&am);
}

void run_audio_marker(long long read_marker) {
    pthread_mutex_lock(&am);
    marker_r = read_marker;
    pthread_mutex_unlock(&am);
}

void run_audio_on(int on) {
    pthread_mutex_lock(&am);
    audio_on = on;
    if (on && r_fill > RING_TARGET) {   // start with as little queued as pacing needs
        r_head = (r_head + r_fill - RING_TARGET) % RING;
        r_fill = RING_TARGET;
    }
    underruns = 0;
    pthread_cond_broadcast(&acv);
    pthread_cond_broadcast(&pcv);
    pthread_mutex_unlock(&am);
    LOG("sound %s", on ? "on" : "off");
}

void run_set_volume(int v) {
    pthread_mutex_lock(&am);
    volume = v < 0 ? 0 : v > 10 ? 10 : v;
    pthread_mutex_unlock(&am);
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
    pthread_mutex_lock(&am);
    pthread_cond_broadcast(&acv);   // threads waiting on each other re-check running
    pthread_cond_broadcast(&pcv);
    pthread_mutex_unlock(&am);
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
