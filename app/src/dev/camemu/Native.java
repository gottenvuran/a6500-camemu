package dev.camemu;

/** Native bindings (libcamemu.so). */
final class Native {
    static { System.loadLibrary("camemu"); }

    private Native() {}

    /** Speed test: runs rom for the given frames twice (every other frame drawn, every frame drawn). */
    static native String nativeBench(byte[] rom, int frames);
}
