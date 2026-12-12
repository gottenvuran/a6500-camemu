// Core wrapper: Walnut-CGB (MIT) for the CPU and picture, minigb_apu (MIT) for sound.
// Both are compiled here, in this one translation unit, so the core's static functions inline.
#include "emu.h"

#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define AUDIO_SAMPLE_RATE EMU_RATE
#define MINIGB_APU_AUDIO_FORMAT_S16SYS 1
#include "minigb_apu/minigb_apu.c"

#define ENABLE_SOUND 1
#define ENABLE_LCD 1
uint8_t audio_read(uint16_t addr);
void audio_write(uint16_t addr, uint8_t val);
struct gb_s;  // the header declares functions on struct gb_s before defining it
#include "walnut_cgb.h"
#include "extras/sgb.h"

#define CORE_NAME "walnut-1.2.4"
#define STATE_MAGIC "CEMU"
#define STATE_VERSION 1u

// What the core's callbacks read: one cartridge. Kept apart from Emu so a new cartridge can be tried
// without touching the running one.
typedef struct Cart {
    uint8_t *rom;
    size_t rom_len;
    uint8_t *ram;       // battery RAM, NULL when none
    size_t ram_size;
    struct Emu *owner;
} Cart;

struct Emu {
    struct gb_s *gb;    // NULL until a game is loaded
    Cart cart;
    unsigned buttons;
    int frame_skip;
    jmp_buf *trap;      // set while a frame runs: the core's error callback leaves through it
    char error[96];
    uint16_t fb[EMU_H * EMU_W];
    uint16_t dmg_palette[12];   // OBJ0, OBJ1, BG; 4 shades each
    unsigned drawn;
    int16_t audio[2 * EMU_AUDIO_MAX];
    char title[17];
    char serial[1024];
    size_t serial_len;
};

// ---- sound: the core calls these globals, so there is one sound unit -------------------------------
static struct minigb_apu_ctx apu;

uint8_t audio_read(uint16_t addr) { return minigb_apu_audio_read(&apu, addr); }
void audio_write(uint16_t addr, uint8_t val) { minigb_apu_audio_write(&apu, addr, val); }

// ---- cartridge callbacks -----------------------------------------------------------------------------
static uint8_t rom_read(struct gb_s *gb, const uint_fast32_t addr) {
    const Cart *c = gb->direct.priv;
    return addr < c->rom_len ? c->rom[addr] : 0xFF;
}

static uint16_t rom_read16(struct gb_s *gb, const uint_fast32_t addr) {
    const Cart *c = gb->direct.priv;
    if (addr + 1 < c->rom_len) return (uint16_t)(c->rom[addr] | (c->rom[addr + 1] << 8));
    return (uint16_t)(rom_read(gb, addr) | (rom_read(gb, addr + 1) << 8));
}

static uint32_t rom_read32(struct gb_s *gb, const uint_fast32_t addr) {
    const Cart *c = gb->direct.priv;
    if (addr + 3 < c->rom_len) {
        const uint8_t *p = c->rom + addr;
        return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
    }
    return (uint32_t)rom_read16(gb, addr) | ((uint32_t)rom_read16(gb, addr + 2) << 16);
}

static uint8_t ram_read(struct gb_s *gb, const uint_fast32_t addr) {
    const Cart *c = gb->direct.priv;
    return addr < c->ram_size ? c->ram[addr] : 0xFF;
}

static void ram_write(struct gb_s *gb, const uint_fast32_t addr, const uint8_t val) {
    Cart *c = gb->direct.priv;
    if (addr < c->ram_size) c->ram[addr] = val;
}

// The core treats both errors as the end of the road (an invalid read is marked unreachable after this
// call), so we never return into it: the frame is left through the trap and the game stops.
static void core_error(struct gb_s *gb, const enum gb_error_e err, const uint16_t addr) {
    Emu *e = ((Cart *)gb->direct.priv)->owner;
    if (!e || !e->trap) abort();  // only possible during gb_init, which reads nothing that can fail
    snprintf(e->error, sizeof e->error, "Oyun durdu: %s (0x%04X)",
             err == GB_INVALID_OPCODE ? "geçersiz komut" : "geçersiz okuma", addr);
    longjmp(*e->trap, 1);
}

static void serial_tx(struct gb_s *gb, const uint8_t tx) {
    Emu *e = ((Cart *)gb->direct.priv)->owner;
    if (e->serial_len + 1 < sizeof e->serial) {
        e->serial[e->serial_len++] = tx < 32 ? ' ' : (char)tx;
        e->serial[e->serial_len] = 0;
    }
}

static void draw_line(struct gb_s *gb, const uint8_t *pixels, const uint_fast8_t line) {
    Emu *e = ((Cart *)gb->direct.priv)->owner;
    if (line >= EMU_H) return;
    uint16_t *out = e->fb + line * EMU_W;
    if (gb->cgb.cgbMode) {
        const uint16_t *pal = gb->cgb.fixPalette;
        for (int x = 0; x < EMU_W; x++) out[x] = pal[pixels[x] & 0x3F];
    } else {
        const uint16_t *pal = e->dmg_palette;
        for (int x = 0; x < EMU_W; x++) out[x] = pal[((pixels[x] & 0x30) >> 2) | (pixels[x] & 3)];
    }
    if (line == EMU_H - 1) e->drawn++;
}

// ---- palette for black-and-white games ------------------------------------------------------------
static uint16_t rgb888_to_565(uint32_t c) {
    return (uint16_t)(((c >> 8) & 0xF800) | ((c >> 5) & 0x07E0) | ((c >> 3) & 0x001F));
}

// The same title-checksum table as Walnut-CGB's SDL example (auto_assign_palette), with the SGB palettes
// from extras/sgb.h. Other games get a soft green.
static void pick_dmg_palette(Emu *e, uint8_t sum) {
    int idx = -1;
    switch (sum) {
    case 0x71: case 0xFF: idx = 0; break;                       // Balloon Kid, Tetris Blast
    case 0x15: case 0xDB: case 0x95: idx = 16; break;           // Tetris and others
    case 0x19: idx = 7; break;
    case 0x61: case 0x45: case 0xD8: idx = 12; break;
    case 0x14: idx = 7; break;
    case 0x8B: idx = 7; break;
    case 0x27: case 0x49: case 0x5C: case 0xB3: idx = 2; break;
    case 0x18: case 0x6A: case 0x4B: case 0x6B: case 0x86: idx = 7; break;
    case 0x70: idx = 4; break;
    case 0x01: case 0x10: case 0x29: case 0x52: case 0x5D: case 0x68: case 0x6D: case 0xF6: idx = 36; break;
    }
    if (idx >= 0) {
        for (int i = 0; i < 12; i++) e->dmg_palette[i] = rgb888_to_565(default32sgb_palettes[idx * 12 + i]);
    } else {
        static const uint32_t green[4] = { 0xE0F8D0, 0x88C070, 0x346856, 0x081820 };
        for (int i = 0; i < 12; i++) e->dmg_palette[i] = rgb888_to_565(green[i & 3]);
    }
}

// ---- public API ---------------------------------------------------------------------------------------
Emu *emu_new(void) {
    Emu *e = calloc(1, sizeof *e);
    return e;
}

static void free_cart(Cart *c) {
    free(c->rom);
    free(c->ram);
    memset(c, 0, sizeof *c);
}

void emu_free(Emu *e) {
    if (!e) return;
    free(e->gb);
    free_cart(&e->cart);
    free(e);
}

static int fail(char *err, size_t errlen, const char *msg) {
    if (err && errlen) snprintf(err, errlen, "%s", msg);
    return -1;
}

int emu_load(Emu *e, const uint8_t *rom, size_t len, char *err, size_t errlen) {
    if (len < 0x150) return fail(err, errlen, "Dosya bir oyun için çok küçük");
    if (len > EMU_MAX_ROM) return fail(err, errlen, "Dosya çok büyük (en çok 8 MB)");
    // The core indexes its tables with these two header bytes without checking them.
    if (rom[0x148] > 8) return fail(err, errlen, "Oyun başlığı bozuk (ROM boyutu)");
    if (rom[0x149] > 5) return fail(err, errlen, "Oyun başlığı bozuk (RAM boyutu)");

    Cart c = { 0 };
    c.rom = malloc(len);
    struct gb_s *gb = calloc(1, sizeof *gb);
    if (!c.rom || !gb) { free(c.rom); free(gb); return fail(err, errlen, "Bellek yetmedi"); }
    memcpy(c.rom, rom, len);
    c.rom_len = len;

    enum gb_init_error_e r = gb_init(gb, rom_read, rom_read16, rom_read32, ram_read, ram_write, core_error, &c);
    if (r != GB_INIT_NO_ERROR) {
        free(c.rom);
        free(gb);
        return fail(err, errlen, r == GB_INIT_INVALID_CHECKSUM ? "Oyun başlığı bozuk (sağlama toplamı)"
                                                                : "Bu kartuş türü desteklenmiyor");
    }
    size_t ram_size = 0;
    if (gb_get_save_size_s(gb, &ram_size) != 0) ram_size = 0;
    if (ram_size) {
        c.ram = malloc(ram_size);
        if (!c.ram) { free(c.rom); free(gb); return fail(err, errlen, "Bellek yetmedi"); }
        memset(c.ram, 0xFF, ram_size);
        c.ram_size = ram_size;
    }

    // success: replace the old game
    free(e->gb);
    free_cart(&e->cart);
    e->cart = c;
    e->cart.owner = e;
    e->gb = gb;
    gb->direct.priv = &e->cart;
    gb_init_lcd(gb, draw_line);
    gb_init_serial(gb, serial_tx, NULL);
    gb->direct.frame_skip = e->frame_skip ? 1 : 0;
    gb->direct.joypad = (uint8_t)~e->buttons;
    gb_get_rom_name(gb, e->title);
    pick_dmg_palette(e, gb_colour_hash(gb));
    minigb_apu_audio_init(&apu);
    memset(e->fb, 0, sizeof e->fb);
    e->error[0] = 0;
    e->serial[0] = 0;
    e->serial_len = 0;
    e->drawn = 0;
    return 0;
}

void emu_set_buttons(Emu *e, unsigned pressed) {
    e->buttons = pressed & 0xFF;
    if (e->gb) e->gb->direct.joypad = (uint8_t)~e->buttons;
}

void emu_set_frame_skip(Emu *e, int on) {
    e->frame_skip = on ? 1 : 0;
    if (e->gb) e->gb->direct.frame_skip = e->frame_skip;
}

void emu_run_frame(Emu *e) {
    if (!e->gb || e->error[0]) return;
    jmp_buf trap;
    if (setjmp(trap)) {
        e->trap = NULL;
        return;
    }
    e->trap = &trap;
    gb_run_frame_dualfetch(e->gb);
    e->trap = NULL;
    minigb_apu_audio_callback(&apu, e->audio);
}

const char *emu_error(const Emu *e) { return e->error[0] ? e->error : NULL; }
const uint16_t *emu_frame(const Emu *e) { return e->fb; }
unsigned emu_frames_drawn(const Emu *e) { return e->drawn; }

int emu_audio_frame(Emu *e, int16_t *out) {
    memcpy(out, e->audio, sizeof(int16_t) * AUDIO_SAMPLES_TOTAL);
    return (int)AUDIO_SAMPLES;
}

size_t emu_save_size(const Emu *e) { return e->cart.ram_size; }
uint8_t *emu_save_data(Emu *e) { return e->cart.ram; }
const char *emu_title(const Emu *e) { return e->title; }
const char *emu_serial_log(const Emu *e) { return e->serial; }

#ifdef EMU_TEST
unsigned emu_joypad_raw(const Emu *e) { return e->gb ? e->gb->direct.joypad : 0xFFu; }
#endif

// ---- state: header, core, sound unit, battery RAM -------------------------------------------------
typedef struct StateHeader {
    char magic[4];
    uint32_t version;
    char core[16];
    uint32_t gb_size, apu_size, ram_size;
    uint32_t rom_len;
    uint8_t rom_header[0x50];   // 0x100..0x14F: title, type and checksums: which game this belongs to
} StateHeader;

static void fill_header(const Emu *e, StateHeader *h) {
    memset(h, 0, sizeof *h);
    memcpy(h->magic, STATE_MAGIC, 4);
    h->version = STATE_VERSION;
    strncpy(h->core, CORE_NAME, sizeof h->core - 1);
    h->gb_size = sizeof(struct gb_s);
    h->apu_size = sizeof(struct minigb_apu_ctx);
    h->ram_size = (uint32_t)e->cart.ram_size;
    h->rom_len = (uint32_t)e->cart.rom_len;
    memcpy(h->rom_header, e->cart.rom + 0x100, sizeof h->rom_header);
}

size_t emu_state_size(const Emu *e) {
    if (!e->gb) return 0;
    return sizeof(StateHeader) + sizeof(struct gb_s) + sizeof(struct minigb_apu_ctx) + e->cart.ram_size;
}

void emu_state_save(const Emu *e, uint8_t *out) {
    if (!e->gb) return;
    StateHeader h;
    fill_header(e, &h);
    memcpy(out, &h, sizeof h);
    out += sizeof h;
    memcpy(out, e->gb, sizeof(struct gb_s));
    out += sizeof(struct gb_s);
    memcpy(out, &apu, sizeof apu);
    out += sizeof apu;
    if (e->cart.ram_size) memcpy(out, e->cart.ram, e->cart.ram_size);
}

int emu_state_load(Emu *e, const uint8_t *in, size_t len) {
    if (!e->gb || len != emu_state_size(e)) return -1;
    StateHeader want, got;
    fill_header(e, &want);
    memcpy(&got, in, sizeof got);
    if (memcmp(&want, &got, sizeof want) != 0) return -1;
    in += sizeof got;

    // The saved struct carries this build's function pointers too; keep the live ones.
    struct gb_s *gb = e->gb;
    struct gb_s live = *gb;
    memcpy(gb, in, sizeof *gb);
    gb->gb_rom_read = live.gb_rom_read;
    gb->gb_rom_read_16bit = live.gb_rom_read_16bit;
    gb->gb_rom_read_32bit = live.gb_rom_read_32bit;
    gb->gb_cart_ram_read = live.gb_cart_ram_read;
    gb->gb_cart_ram_write = live.gb_cart_ram_write;
    gb->gb_error = live.gb_error;
    gb->gb_serial_tx = live.gb_serial_tx;
    gb->gb_serial_rx = live.gb_serial_rx;
    gb->gb_bootrom_read = live.gb_bootrom_read;
    gb->display.lcd_draw_line = live.display.lcd_draw_line;
    gb->direct.priv = live.direct.priv;
    gb->direct.frame_skip = live.direct.frame_skip;
    gb->direct.joypad = live.direct.joypad;
    in += sizeof *gb;
    memcpy(&apu, in, sizeof apu);
    in += sizeof apu;
    if (e->cart.ram_size) memcpy(e->cart.ram, in, e->cart.ram_size);
    e->error[0] = 0;
    return 0;
}
