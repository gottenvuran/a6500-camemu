// Drawing thread: rotates and scales the game picture into a cached copy of the screen, then copies the
// changed columns into the window. Waiting for the window buffer happens outside our lock.
#include "video.h"

#include <android/log.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "emu.h"

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "CamEmu", __VA_ARGS__)
#define GAME_LW GAME_PH            // the game's width in landscape columns
#define PANEL_LW (SCR_W - GAME_LW) // the panel's width in landscape columns

static pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static pthread_t thread;
static int started;

static ANativeWindow *win;
static int flip;
static int game_visible;
static int full_left;           // posts that must still copy the whole screen (each window buffer once)
static int regame;              // compose the shown picture again (the UI changed or the screen flipped)
static uint16_t shown[EMU_W * EMU_H];   // the picture composed last (drawing thread only, or under m)

// The emulator hands pictures over here without ever waiting for m, which the drawing thread holds while it
// copies whole screens: waiting there would starve the sound.
static pthread_mutex_t fm = PTHREAD_MUTEX_INITIALIZER;
static uint16_t pending[EMU_W * EMU_H];
static volatile int frame_ready;

// Takes the newest picture into shown. Returns 1 if there was one.
static int take_frame(void) {
    pthread_mutex_lock(&fm);
    int got = frame_ready;
    if (got) {
        memcpy(shown, pending, sizeof shown);
        frame_ready = 0;
    }
    pthread_mutex_unlock(&fm);
    return got;
}

static void deadline_in(struct timespec *ts, long ns) {
    clock_gettime(CLOCK_REALTIME, ts);
    ts->tv_nsec += ns;
    if (ts->tv_nsec >= 1000000000L) { ts->tv_sec++; ts->tv_nsec -= 1000000000L; }
}
static uint16_t scr[SCR_W * SCR_H] __attribute__((aligned(8)));

static double now_s(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

// First landscape column of the game region.
static int game_x0(void) { return flip ? PANEL_LW : 0; }

// Game pixel (gx, gy) covers portrait (3gx..3gx+2, 3gy..3gy+2): landscape rows from gx, columns from gy.
static void compose_game(const uint16_t *fb) {
    uint16_t row[GAME_LW] __attribute__((aligned(8)));
    int x0 = game_x0();
    for (int gx = 0; gx < EMU_W; gx++) {
        if (!flip) {
            for (int gy = 0, j = 0; gy < EMU_H; gy++, j += 3) {
                uint16_t v = fb[gy * EMU_W + gx];
                row[j] = v; row[j + 1] = v; row[j + 2] = v;
            }
        } else {
            for (int gy = 0, j = GAME_LW - 3; gy < EMU_H; gy++, j -= 3) {
                uint16_t v = fb[gy * EMU_W + gx];
                row[j] = v; row[j + 1] = v; row[j + 2] = v;
            }
        }
        int ly = flip ? 3 * gx : SCR_H - 3 - 3 * gx;  // the three rows of this column, lowest index first
        for (int k = 0; k < 3; k++) memcpy(scr + (ly + k) * SCR_W + x0, row, sizeof row);
    }
}

static void *video_main(void *arg) {
    int posts = 0;
    double t_log = now_s();
    for (;;) {
        pthread_mutex_lock(&m);
        // timed: a picture handed over while we were busy may have missed its wake-up
        while (!win || !(frame_ready || regame || full_left > 0)) {
            struct timespec ts;
            deadline_in(&ts, 20000000L);
            pthread_cond_timedwait(&cv, &m, &ts);
        }
        ANativeWindow *w = win;
        ANativeWindow_acquire(w);
        pthread_mutex_unlock(&m);

        ANativeWindow_Buffer b;
        if (ANativeWindow_lock(w, &b, NULL) == 0) {
            pthread_mutex_lock(&m);
            if (w == win && b.format == WINDOW_FORMAT_RGB_565 && b.width == SCR_W && b.height == SCR_H) {
                int got = take_frame();
                if ((got || regame) && game_visible) compose_game(shown);
                regame = 0;
                uint16_t *dst = b.bits;
                if (full_left > 0) {
                    for (int y = 0; y < SCR_H; y++) memcpy(dst + y * b.stride, scr + y * SCR_W, SCR_W * 2);
                    full_left--;
                } else if (game_visible) {
                    int x0 = game_x0();
                    for (int y = 0; y < SCR_H; y++)
                        memcpy(dst + y * b.stride + x0, scr + y * SCR_W + x0, GAME_LW * 2);
                }
            } else {
                take_frame();
                regame = 0;
                if (full_left > 0) full_left--;
            }
            pthread_mutex_unlock(&m);
            ANativeWindow_unlockAndPost(w);
            posts++;
        } else {
            pthread_mutex_lock(&m);  // window gone: drop the work instead of spinning
            take_frame();
            regame = 0;
            full_left = 0;
            pthread_mutex_unlock(&m);
        }
        ANativeWindow_release(w);
        double t = now_s();
        if (t - t_log >= 5) {
            LOG("video fps %.1f", posts / (t - t_log));
            posts = 0;
            t_log = t;
        }
    }
    return NULL;
}

static void start_locked(void) {
    if (started) return;
    started = 1;
    pthread_create(&thread, NULL, video_main, NULL);
}

void video_set_window(ANativeWindow *w) {
    pthread_mutex_lock(&m);
    if (win) ANativeWindow_release(win);
    win = w;
    if (win) {
        ANativeWindow_setBuffersGeometry(win, 0, 0, WINDOW_FORMAT_RGB_565);
        full_left = 4;
        start_locked();
        pthread_cond_signal(&cv);
    }
    pthread_mutex_unlock(&m);
}

void video_set_flip(int f) {
    pthread_mutex_lock(&m);
    flip = f ? 1 : 0;
    pthread_mutex_unlock(&m);
}

void video_set_ui(const uint16_t *page, int stride, int full) {
    pthread_mutex_lock(&m);
    int y0 = full ? 0 : GAME_PH;
    for (int py = y0; py < UI_H; py++) {
        const uint16_t *src = page + py * stride;
        if (!flip) {   // L.x = P.y, L.y = 479 - P.x
            uint16_t *col = scr + py;
            for (int px = 0; px < UI_W; px++) col[(SCR_H - 1 - px) * SCR_W] = src[px];
        } else {       // L.x = 639 - P.y, L.y = P.x
            uint16_t *col = scr + (SCR_W - 1 - py);
            for (int px = 0; px < UI_W; px++) col[px * SCR_W] = src[px];
        }
    }
    game_visible = !full;
    if (game_visible) regame = 1;  // redraw the game region too: a flip moves it
    full_left = 4;
    pthread_cond_signal(&cv);
    pthread_mutex_unlock(&m);
}

void video_post_frame(const uint16_t *fb) {
    pthread_mutex_lock(&fm);
    memcpy(pending, fb, sizeof pending);
    frame_ready = 1;
    pthread_mutex_unlock(&fm);
    if (pthread_mutex_trylock(&m) == 0) {   // busy drawing: it looks again within 20 ms
        pthread_cond_signal(&cv);
        pthread_mutex_unlock(&m);
    }
}

int video_shot(const char *path) {
    pthread_mutex_lock(&m);
    take_frame();
    if (game_visible) compose_game(shown);
    unlink(path);  // an old file may belong to another writer and refuse overwriting
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    int ok = 0;
    if (fd >= 0) {
        ok = write(fd, scr, sizeof scr) == (ssize_t)sizeof scr;
        fchmod(fd, 0644);
        close(fd);
    }
    pthread_mutex_unlock(&m);
    LOG("shot %s %s", path, ok ? "written" : "failed");
    return ok;
}
