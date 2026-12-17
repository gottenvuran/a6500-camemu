// PC tests for the core wrapper (app/jni/emu.c). Run with scripts/host-test.sh.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../app/jni/emu.h"
#include "test/cpu_instrs.h"
#include "test/instr_timing.h"
#include "test/dmg-acid2.gb.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static uint32_t fnv1a(const void *data, size_t len) {
    const uint8_t *b = data;
    uint32_t h = 2166136261u;
    while (len--) { h ^= *b++; h *= 16777619u; }
    return h;
}
static uint32_t frame_hash(const Emu *e) { return fnv1a(emu_frame(e), EMU_W * EMU_H * 2); }

static Emu *loaded(const uint8_t *rom, size_t len) {
    Emu *e = emu_new();
    char err[128] = "";
    int r = emu_load(e, rom, len, err, sizeof err);
    if (r != 0) printf("load failed: %s\n", err);
    CHECK(r == 0);
    return e;
}

// Runs until the serial text holds want or fail, at most max frames. Returns 1 if want appeared.
static int run_until(Emu *e, const char *want, int max) {
    for (int i = 0; i < max; i++) {
        emu_run_frame(e);
        if (strstr(emu_serial_log(e), want)) return 1;
        if (strstr(emu_serial_log(e), "Failed")) return 0;
    }
    return 0;
}

static void test_cpu_instrs(void) {
    Emu *e = loaded(cpu_instrs_gb, cpu_instrs_gb_len);
    CHECK(run_until(e, "Passed all tests", 4000));
    CHECK(emu_error(e) == NULL);
    printf("cpu_instrs serial: %s\n", emu_serial_log(e));
    emu_free(e);
}

static void test_instr_timing(void) {
    Emu *e = loaded(instr_timing_gb, instr_timing_gb_len);
    CHECK(run_until(e, "Passed", 400));
    printf("instr_timing serial: %s\n", emu_serial_log(e));
    emu_free(e);
}

#define ACID2_HASH 0xFFFE257Eu  // picture checked by eye against the dmg-acid2 reference (build/host/acid2.ppm)

static void test_acid2(void) {
    Emu *e = loaded(dmg_acid2_gb, dmg_acid2_gb_len);
    for (int i = 0; i < 60; i++) emu_run_frame(e);
    uint32_t h = frame_hash(e);
    printf("acid2 hash 0x%08X\n", h);
    FILE *f = fopen("build/host/acid2.ppm", "wb");
    if (f) {
        fprintf(f, "P6 %d %d 255\n", EMU_W, EMU_H);
        const uint16_t *p = emu_frame(e);
        for (int i = 0; i < EMU_W * EMU_H; i++) {
            uint16_t c = p[i];
            uint8_t rgb[3] = { (uint8_t)((c >> 11) << 3), (uint8_t)(((c >> 5) & 63) << 2), (uint8_t)((c & 31) << 3) };
            fwrite(rgb, 1, 3, f);
        }
        fclose(f);
    }
    CHECK(h == ACID2_HASH);
    CHECK(emu_frames_drawn(e) > 0);
    emu_free(e);
}

// A copy of the acid2 ROM with patched header bytes and a fixed header checksum.
static uint8_t *patched(size_t at, uint8_t v, size_t at2, uint8_t v2) {
    uint8_t *r = malloc(dmg_acid2_gb_len);
    memcpy(r, dmg_acid2_gb, dmg_acid2_gb_len);
    r[at] = v;
    r[at2] = v2;
    uint8_t x = 0;
    for (int i = 0x134; i <= 0x14C; i++) x = x - r[i] - 1;
    r[0x14D] = x;
    return r;
}

static void test_bad_rom(void) {
    char err[128];
    Emu *e = emu_new();
    const char *text = "This is not a game, only a text file of one hundred bytes. ............................................";
    err[0] = 0;
    CHECK(emu_load(e, (const uint8_t *)text, 100, err, sizeof err) == -1);
    CHECK(err[0] != 0);
    printf("text file: %s\n", err);

    uint8_t *zeros = calloc(1, 0x150);
    err[0] = 0;
    CHECK(emu_load(e, zeros, 0x150, err, sizeof err) == -1);  // header checksum fails
    CHECK(err[0] != 0);
    free(zeros);

    uint8_t *big_banks = patched(0x148, 0x20, 0x147, 0x00);    // ROM size code past the table
    err[0] = 0;
    CHECK(emu_load(e, big_banks, dmg_acid2_gb_len, err, sizeof err) == -1);
    CHECK(err[0] != 0);
    free(big_banks);

    uint8_t *big_ram = patched(0x149, 0x20, 0x147, 0x03);      // RAM size code past the table
    err[0] = 0;
    CHECK(emu_load(e, big_ram, dmg_acid2_gb_len, err, sizeof err) == -1);
    free(big_ram);

    uint8_t *mbc7 = patched(0x147, 0x22, 0x149, 0x00);         // unsupported cartridge type
    err[0] = 0;
    CHECK(emu_load(e, mbc7, dmg_acid2_gb_len, err, sizeof err) == -1);
    free(mbc7);

    uint8_t *short_rom = patched(0x148, 0x05, 0x147, 0x01);    // header says 1 MB, file is 32 KB: still runs
    CHECK(emu_load(e, short_rom, dmg_acid2_gb_len, err, sizeof err) == 0);
    for (int i = 0; i < 10; i++) emu_run_frame(e);
    free(short_rom);

    // a failed load after a good one leaves nothing half-loaded: the next good load runs
    CHECK(emu_load(e, (const uint8_t *)text, 100, err, sizeof err) == -1);
    CHECK(emu_load(e, dmg_acid2_gb, dmg_acid2_gb_len, err, sizeof err) == 0);
    emu_run_frame(e);
    emu_free(e);
}

static void test_state(void) {
    Emu *e = loaded(cpu_instrs_gb, cpu_instrs_gb_len);
    for (int i = 0; i < 300; i++) emu_run_frame(e);
    size_t n = emu_state_size(e);
    CHECK(n > 0);
    uint8_t *s = malloc(n);
    emu_state_save(e, s);
    for (int i = 0; i < 200; i++) emu_run_frame(e);
    uint32_t a = frame_hash(e);
    CHECK(emu_state_load(e, s, n) == 0);
    for (int i = 0; i < 200; i++) emu_run_frame(e);
    CHECK(frame_hash(e) == a);

    uint8_t *bad = malloc(n);
    memcpy(bad, s, n);
    bad[0] ^= 0xFF;
    CHECK(emu_state_load(e, s, n) == 0);
    CHECK(emu_state_load(e, bad, n) == -1);     // wrong magic
    CHECK(emu_state_load(e, s, n - 1) == -1);   // wrong length
    for (int i = 0; i < 200; i++) emu_run_frame(e);
    CHECK(frame_hash(e) == a);

    char err[128];
    CHECK(emu_load(e, dmg_acid2_gb, dmg_acid2_gb_len, err, sizeof err) == 0);
    CHECK(emu_state_load(e, s, n) == -1 || emu_state_size(e) != n);  // another game's state
    if (emu_state_size(e) == n) CHECK(emu_state_load(e, s, n) == -1);
    free(bad);
    free(s);
    emu_free(e);
}

static void test_battery(void) {
    Emu *e = emu_new();
    char err[128];
    CHECK(emu_load(e, cpu_instrs_gb, cpu_instrs_gb_len, err, sizeof err) == 0);
    CHECK(emu_save_size(e) == 0);
    uint8_t *r = patched(0x147, 0x03, 0x149, 0x02);  // MBC1 + RAM + battery, 8 KB
    CHECK(emu_load(e, r, dmg_acid2_gb_len, err, sizeof err) == 0);
    CHECK(emu_save_size(e) == 8192);
    uint8_t *ram = emu_save_data(e);
    CHECK(ram != NULL);
    memset(ram, 0x5A, 8192);
    size_t n = emu_state_size(e);
    uint8_t *s = malloc(n);
    emu_state_save(e, s);
    memset(ram, 0x00, 8192);
    CHECK(emu_state_load(e, s, n) == 0);
    CHECK(emu_save_data(e)[0] == 0x5A && emu_save_data(e)[8191] == 0x5A);
    free(s);
    free(r);
    emu_free(e);
}

static void test_audio(void) {
    Emu *e = loaded(instr_timing_gb, instr_timing_gb_len);
    int16_t buf[2 * EMU_AUDIO_MAX];
    for (int i = 0; i < 10; i++) {
        emu_run_frame(e);
        int n = emu_audio_frame(e, buf);
        CHECK(n == 803);
    }
    emu_free(e);
}

static void test_buttons(void) {
    Emu *e = loaded(dmg_acid2_gb, dmg_acid2_gb_len);
    emu_set_buttons(e, BTN_A | BTN_UP);
    CHECK(emu_joypad_raw(e) == (~(0x01u | 0x40u) & 0xFFu));
    emu_set_buttons(e, 0);
    CHECK(emu_joypad_raw(e) == 0xFFu);
    emu_free(e);
}

static void bench(void) {
    Emu *e = loaded(cpu_instrs_gb, cpu_instrs_gb_len);
    emu_set_frame_skip(e, 1);
    int16_t buf[2 * EMU_AUDIO_MAX];
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    for (int i = 0; i < 600; i++) { emu_run_frame(e); emu_audio_frame(e, buf); }
    clock_gettime(CLOCK_MONOTONIC, &t1);
    double s = (t1.tv_sec - t0.tv_sec) + (t1.tv_nsec - t0.tv_nsec) / 1e9;
    printf("bench: 600 frames in %.3f s, %.0f frames/s, %u drawn\n", s, 600 / s, emu_frames_drawn(e));
    CHECK(emu_frames_drawn(e) >= 290 && emu_frames_drawn(e) <= 310);  // frame skip draws every other frame
    emu_free(e);
}

int main(void) {
    test_bad_rom();
    test_buttons();
    test_audio();
    test_battery();
    test_acid2();
    test_instr_timing();
    test_state();
    test_cpu_instrs();
    bench();
    if (failures) { printf("%d FAILED\n", failures); return 1; }
    printf("ALL OK\n");
    return 0;
}
