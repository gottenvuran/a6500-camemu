// Screen: the camera's 640x480 landscape window, used upright (portrait 480x640) by drawing rotated ourselves.
// Portrait P -> landscape L: grip down  L.x = P.y, L.y = 479 - P.x;  flipped  L.x = 639 - P.y, L.y = P.x.
// The game fills P (0,0)-(480,432) at 3x; the panel below it (P.y >= 432) and full-screen pages come from Java.
#ifndef CAMEMU_VIDEO_H
#define CAMEMU_VIDEO_H

#include <android/native_window.h>
#include <stdint.h>

#define SCR_W 640   // landscape window
#define SCR_H 480
#define UI_W 480    // portrait page from Java
#define UI_H 640
#define GAME_PH 432 // game height in portrait

void video_set_window(ANativeWindow *w);       // takes over the reference; NULL drops it
void video_set_flip(int flip);
// A portrait UI_W x UI_H RGB565 page. full: it covers the whole screen and the game is hidden;
// otherwise only its panel part (P.y >= GAME_PH) is used and the game shows above it.
void video_set_ui(const uint16_t *page, int stride_px, int full);
void video_post_frame(const uint16_t *fb);     // a 160x144 game picture
// Writes the screen as it is now: raw RGB565, landscape 640x480 (scripts/shot.py turns it upright).
int video_shot(const char *path);

#endif
