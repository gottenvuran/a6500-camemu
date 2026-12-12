package dev.camemu;

import android.graphics.Bitmap;
import android.view.Surface;

/** Native bindings (libcamemu.so). Button bits: see BTN_* below. */
final class Native {
    static { System.loadLibrary("camemu"); }

    static final int BTN_A = 1, BTN_B = 2, BTN_SELECT = 4, BTN_START = 8,
            BTN_RIGHT = 16, BTN_LEFT = 32, BTN_UP = 64, BTN_DOWN = 128;

    private Native() {}

    /** Speed test: runs rom for the given frames twice (every other frame drawn, every frame drawn). */
    static native String nativeBench(byte[] rom, int frames);
    /** null when loaded, else why not. Stop the game (nativeRun(false)) first. */
    static native String nativeLoad(byte[] rom);
    static native void nativeSetSurface(Surface s);
    /** A 480x640 RGB_565 portrait page; full: the whole screen, else only its panel (y >= 432) under the game. */
    static native void nativeSetUi(Bitmap b, boolean full);
    static native void nativeSetFlip(boolean flip);
    static native void nativeSetButtons(int pressed);
    static native void nativeRun(boolean on);
    static native int nativeButtons();
    /** The core's message once the game stopped on an error, else null. */
    static native String nativeError();
    /** The game's battery RAM, or null when it has none. Stop the game first. */
    static native byte[] nativeSaveRam();
    /** false when the size does not match the game's battery RAM (nothing changes). */
    static native boolean nativeLoadSaveRam(byte[] b);
    static native byte[] nativeState();
    /** false for a state of another game or build (nothing changes). */
    static native boolean nativeLoadState(byte[] b);
    /** The last game picture, 160x144 RGB565 values. */
    static native int[] nativeFrame();
    /** Sound level 0..10. */
    static native void nativeSetVolume(int v);
    /** The screen now, raw RGB565 landscape 640x480 (scripts/shot.py turns it upright). */
    static native boolean nativeShot(String path);
}
