// JNI bridge for CamEmu.
#include <jni.h>
#include <android/bitmap.h>
#include <android/log.h>
#include <android/native_window_jni.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "emu.h"
#include "run.h"
#include "video.h"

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

JNIEXPORT jstring JNICALL Java_dev_camemu_Native_nativeLoad(JNIEnv *env, jclass cls, jbyteArray rom) {
    jsize len = (*env)->GetArrayLength(env, rom);
    jbyte *b = (*env)->GetByteArrayElements(env, rom, NULL);
    char err[128] = "";
    int r = b ? run_load((const uint8_t *)b, (size_t)len, err, sizeof err) : -1;
    if (b) (*env)->ReleaseByteArrayElements(env, rom, b, JNI_ABORT);
    if (r == 0) return NULL;
    LOG("load refused: %s", err);
    return (*env)->NewStringUTF(env, err[0] ? err : "?");
}

JNIEXPORT void JNICALL Java_dev_camemu_Native_nativeSetSurface(JNIEnv *env, jclass cls, jobject surface) {
    video_set_window(surface ? ANativeWindow_fromSurface(env, surface) : NULL);
}

JNIEXPORT void JNICALL Java_dev_camemu_Native_nativeSetUi(JNIEnv *env, jclass cls, jobject bitmap, jboolean full) {
    AndroidBitmapInfo info;
    void *px;
    if (AndroidBitmap_getInfo(env, bitmap, &info) != 0 || info.format != ANDROID_BITMAP_FORMAT_RGB_565 ||
        info.width != UI_W || info.height != UI_H) {
        LOG("ui bitmap refused");
        return;
    }
    if (AndroidBitmap_lockPixels(env, bitmap, &px) != 0) return;
    video_set_ui(px, (int)(info.stride / 2), full);
    AndroidBitmap_unlockPixels(env, bitmap);
}

JNIEXPORT void JNICALL Java_dev_camemu_Native_nativeSetFlip(JNIEnv *env, jclass cls, jboolean flip) {
    video_set_flip(flip);
}

JNIEXPORT void JNICALL Java_dev_camemu_Native_nativeSetButtons(JNIEnv *env, jclass cls, jint pressed) {
    run_set_buttons((unsigned)pressed & 0xFF);
}

JNIEXPORT void JNICALL Java_dev_camemu_Native_nativeRun(JNIEnv *env, jclass cls, jboolean on) {
    run_set_running(on);
}

JNIEXPORT jint JNICALL Java_dev_camemu_Native_nativeButtons(JNIEnv *env, jclass cls) {
    return (jint)run_buttons();
}

JNIEXPORT jstring JNICALL Java_dev_camemu_Native_nativeError(JNIEnv *env, jclass cls) {
    char buf[128];
    const char *e = run_error(buf, sizeof buf);
    return e ? (*env)->NewStringUTF(env, e) : NULL;
}

JNIEXPORT jboolean JNICALL Java_dev_camemu_Native_nativeShot(JNIEnv *env, jclass cls, jstring path) {
    const char *p = (*env)->GetStringUTFChars(env, path, NULL);
    int ok = video_shot(p);
    (*env)->ReleaseStringUTFChars(env, path, p);
    return ok ? JNI_TRUE : JNI_FALSE;
}

// ---- saves ----
JNIEXPORT jbyteArray JNICALL Java_dev_camemu_Native_nativeSaveRam(JNIEnv *env, jclass cls) {
    jbyteArray out = NULL;
    Emu *e = run_lock();
    if (e && emu_save_size(e) > 0) {
        out = (*env)->NewByteArray(env, (jsize)emu_save_size(e));
        if (out) (*env)->SetByteArrayRegion(env, out, 0, (jsize)emu_save_size(e), (const jbyte *)emu_save_data(e));
    }
    run_unlock();
    return out;
}

JNIEXPORT jboolean JNICALL Java_dev_camemu_Native_nativeLoadSaveRam(JNIEnv *env, jclass cls, jbyteArray b) {
    jboolean ok = JNI_FALSE;
    Emu *e = run_lock();
    jsize len = (*env)->GetArrayLength(env, b);
    if (e && emu_save_size(e) > 0 && (size_t)len == emu_save_size(e)) {
        (*env)->GetByteArrayRegion(env, b, 0, len, (jbyte *)emu_save_data(e));
        ok = JNI_TRUE;
    }
    run_unlock();
    return ok;
}

JNIEXPORT jbyteArray JNICALL Java_dev_camemu_Native_nativeState(JNIEnv *env, jclass cls) {
    jbyteArray out = NULL;
    Emu *e = run_lock();
    size_t n = e ? emu_state_size(e) : 0;
    uint8_t *buf = n ? malloc(n) : NULL;
    if (buf) {
        emu_state_save(e, buf);
        out = (*env)->NewByteArray(env, (jsize)n);
        if (out) (*env)->SetByteArrayRegion(env, out, 0, (jsize)n, (const jbyte *)buf);
        free(buf);
    }
    run_unlock();
    return out;
}

JNIEXPORT jboolean JNICALL Java_dev_camemu_Native_nativeLoadState(JNIEnv *env, jclass cls, jbyteArray b) {
    jsize len = (*env)->GetArrayLength(env, b);
    jbyte *p = (*env)->GetByteArrayElements(env, b, NULL);
    if (!p) return JNI_FALSE;
    Emu *e = run_lock();
    int ok = e && emu_state_load(e, (const uint8_t *)p, (size_t)len) == 0;
    run_unlock();
    (*env)->ReleaseByteArrayElements(env, b, p, JNI_ABORT);
    return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jintArray JNICALL Java_dev_camemu_Native_nativeFrame(JNIEnv *env, jclass cls) {
    static jint px[EMU_W * EMU_H];
    Emu *e = run_lock();
    const uint16_t *fb = e ? emu_frame(e) : NULL;
    for (int i = 0; i < EMU_W * EMU_H; i++) px[i] = fb ? fb[i] : 0;
    run_unlock();
    jintArray out = (*env)->NewIntArray(env, EMU_W * EMU_H);
    if (out) (*env)->SetIntArrayRegion(env, out, 0, EMU_W * EMU_H, px);
    return out;
}

// ---- sound (SonyAudio.java) ----
JNIEXPORT jint JNICALL Java_dev_camemu_SonyAudio_nativeMix(JNIEnv *env, jclass cls, jbyteArray out, jlong marker) {
    static int16_t buf[4096 * 2];
    int frames = (*env)->GetArrayLength(env, out) / 4;
    if (frames > 4096) frames = 4096;
    run_mix(buf, frames, marker);
    (*env)->SetByteArrayRegion(env, out, 0, frames * 4, (const jbyte *)buf);
    return frames;
}

JNIEXPORT void JNICALL Java_dev_camemu_SonyAudio_nativeMarker(JNIEnv *env, jclass cls, jlong m) { run_audio_marker(m); }
JNIEXPORT void JNICALL Java_dev_camemu_SonyAudio_nativeOutput(JNIEnv *env, jclass cls, jboolean on) { run_audio_on(on); }
JNIEXPORT void JNICALL Java_dev_camemu_Native_nativeSetVolume(JNIEnv *env, jclass cls, jint v) { run_set_volume(v); }

JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM *vm, void *reserved) { return JNI_VERSION_1_6; }
