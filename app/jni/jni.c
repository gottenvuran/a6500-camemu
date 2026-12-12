// JNI bridge for CamEmu.
#include <jni.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <android/log.h>

#include "emu.h"

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "CamEmu", __VA_ARGS__)

static double now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000.0 + t.tv_nsec / 1e6;
}

static double bench_run(Emu *e, int frames, int skip) {
    int16_t audio[2 * EMU_AUDIO_MAX];
    emu_set_frame_skip(e, skip);
    double t0 = now_ms();
    for (int i = 0; i < frames; i++) { emu_run_frame(e); emu_audio_frame(e, audio); }
    return now_ms() - t0;
}

// Speed test: runs the ROM with sound and picture work on, without showing anything.
JNIEXPORT jstring JNICALL Java_dev_camemu_Native_nativeBench(JNIEnv *env, jclass cls, jbyteArray rom, jint frames) {
    jsize len = (*env)->GetArrayLength(env, rom);
    jbyte *b = (*env)->GetByteArrayElements(env, rom, NULL);
    Emu *e = emu_new();
    char err[128], out[256];
    if (emu_load(e, (const uint8_t *)b, (size_t)len, err, sizeof err) != 0) {
        snprintf(out, sizeof out, "load failed: %s", err);
    } else {
        bench_run(e, 60, 1);  // warm up
        double skip = bench_run(e, frames, 1);
        double full = bench_run(e, frames, 0);
        snprintf(out, sizeof out, "frames %d: skip %.0f ms = %.1f fps; every frame drawn %.0f ms = %.1f fps",
                 frames, skip, frames * 1000.0 / skip, full, frames * 1000.0 / full);
    }
    LOG("bench %s", out);
    emu_free(e);
    (*env)->ReleaseByteArrayElements(env, rom, b, JNI_ABORT);
    return (*env)->NewStringUTF(env, out);
}

JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM *vm, void *reserved) { return JNI_VERSION_1_6; }
