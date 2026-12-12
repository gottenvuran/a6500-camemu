// Thin wrapper around the Walnut-CGB core and minigb_apu. No JNI here: the same file builds on the PC for tests.
// One Emu at a time: the sound unit's register hooks the core calls are global.
#ifndef CAMEMU_EMU_H
#define CAMEMU_EMU_H

#include <stddef.h>
#include <stdint.h>

#define EMU_W 160
#define EMU_H 144
#define EMU_RATE 48000          // sound sample rate (frames per second, stereo)
#define EMU_AUDIO_MAX 820       // most stereo frames one emulated frame yields (803 at 48 kHz)
#define EMU_MAX_ROM (8u << 20)  // 8 MB, the largest size a cartridge header can declare

// buttons: bit set = pressed
enum { BTN_A = 1, BTN_B = 2, BTN_SELECT = 4, BTN_START = 8, BTN_RIGHT = 16, BTN_LEFT = 32, BTN_UP = 64, BTN_DOWN = 128 };

typedef struct Emu Emu;

Emu *emu_new(void);
void emu_free(Emu *e);
// Copies rom. 0 ok; -1 and a Turkish message in err when the file is not a game this core can run.
int emu_load(Emu *e, const uint8_t *rom, size_t len, char *err, size_t errlen);
void emu_set_buttons(Emu *e, unsigned pressed);
// Draw only every other frame (the camera shows 30 of the 60): saves the drawing work of the hidden frames.
void emu_set_frame_skip(Emu *e, int on);
// Runs one frame; the picture and the sound of that frame are then ready. Does nothing after a core error.
void emu_run_frame(Emu *e);
// NULL while running fine; a message once the core met an invalid opcode.
const char *emu_error(const Emu *e);
const uint16_t *emu_frame(const Emu *e);       // EMU_W*EMU_H RGB565, row major
unsigned emu_frames_drawn(const Emu *e);       // counts frames whose last line was drawn
// Stereo s16 samples of the last frame into out (room for 2*EMU_AUDIO_MAX); returns the number of stereo frames.
int emu_audio_frame(Emu *e, int16_t *out);
size_t emu_save_size(const Emu *e);            // battery RAM size, 0 when the game has none
uint8_t *emu_save_data(Emu *e);
size_t emu_state_size(const Emu *e);
void emu_state_save(const Emu *e, uint8_t *out);            // writes emu_state_size bytes
int emu_state_load(Emu *e, const uint8_t *in, size_t len);  // 0 ok; -1 for another core, version or game (nothing changes)
const char *emu_title(const Emu *e);
const char *emu_serial_log(const Emu *e);      // text the game sent on the link port (the test ROMs report there)

#ifdef EMU_TEST
unsigned emu_joypad_raw(const Emu *e);         // the core's active-low joypad byte
#endif

#endif
