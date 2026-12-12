// Emulation thread: runs frames while asked to, hands every drawn picture to video.c.
#ifndef CAMEMU_RUN_H
#define CAMEMU_RUN_H

#include <stddef.h>
#include <stdint.h>

#include "emu.h"

// Loads a game (the thread must be stopped). 0 ok; -1 and a message.
int run_load(const uint8_t *rom, size_t len, char *err, size_t errlen);
void run_set_buttons(unsigned pressed);
unsigned run_buttons(void);
void run_set_running(int on);  // returns once a frame in progress has finished when stopping
// The core's error message once the game stopped on one, else NULL. Copied into out.
const char *run_error(char *out, size_t len);
// Sound, called from the Sony sound thread: fill out with frames stereo samples (silence when short).
void run_mix(int16_t *out, int frames, long long write_marker);
void run_audio_marker(long long read_marker);
void run_audio_on(int on);      // the speaker started / stopped taking samples
void run_set_volume(int v);     // 0..10

// For saving: the emulator, with the thread kept off it until run_unlock.
Emu *run_lock(void);
void run_unlock(void);

#endif
