package dev.camemu;

import android.util.Log;
import java.lang.reflect.Method;

/**
 * Plays the emulator's sound through Sony's com.sony.scalar.media.AudioTrack (the Android audio HAL on this camera
 * is a null sink), reached by reflection, and tells the emulator which unit is playing.
 *
 * Firmware behaviour this relies on (from the Doom port, github.com/gottenvuran/a6500-doom docs/NOTES.md):
 *  - 48 kHz stereo 16-bit only; 1 access unit (AU) = 1440 frames = 30 ms; buffer = 35 AUs.
 *  - play() is only honoured if >= 32 AUs were written beforehand, so we prefill ~1 s of silence.
 *  - Writing more than 35 AUs ahead of the read marker overwrites unplayed audio.
 * The session MUST be closed (stop / release) before the process ends, or the camera has no sound until restarted.
 */
final class SonyAudio implements Runnable {
    private static final String TAG = "CamEmu";
    private static final int AU = 1440, BUFFER_AUS = 35, PREFILL_AUS = 34;
    /** AUs we keep written ahead of the speaker: the sound delay is about TARGET_LAG * 30 ms. Tuned on the camera: 3 and 4 starve the speaker, 5 and 6 rarely (once a minute or less). */
    static volatile int TARGET_LAG = 5;

    static native int nativeMix(byte[] out, long marker);
    static native void nativeMarker(long marker);
    static native void nativeOutput(boolean on);

    private volatile boolean running;
    private Thread thread;

    /** Copied from CamTube (dev.camtube.SonyAudio); only the package, the log tag and TARGET_LAG differ. */
    void start() {
        running = true;
        thread = new Thread(this, "sonyaudio");
        thread.start();
    }

    /** Stops playback and releases the firmware audio session; waits for that to finish. */
    void stop() {
        running = false;
        if (thread != null) {
            try { thread.join(3000); } catch (InterruptedException e) {}
            if (thread.isAlive()) Log.e(TAG, "audio thread did not stop in time");
            thread = null;
        }
    }

    private static int constant(Class<?> c, String name) throws Exception {
        return c.getField(name).getInt(null);
    }

    public void run() {
        android.os.Process.setThreadPriority(android.os.Process.THREAD_PRIORITY_URGENT_AUDIO);
        Object am = null, track = null, dsp = null, db = null;
        Class<?> c = null, dbc = null, dspc = null, amc = null;
        try {
            c = Class.forName("com.sony.scalar.media.AudioTrack");
            dbc = Class.forName("com.sony.scalar.hardware.DeviceBuffer");
            dspc = Class.forName("com.sony.scalar.hardware.DSP");
            amc = Class.forName("com.sony.scalar.media.AudioManager");
            am = amc.getConstructor().newInstance();
            track = c.getConstructor(int.class, int.class, int.class, int.class).newInstance(48000,
                    constant(c, "CHANNEL_STEREO"), constant(c, "FORMAT_PCM_16BIT"), constant(c, "MODE_STREAM"));
            int size = (Integer) c.getMethod("getAudioBufferSize", long.class).invoke(track, (long) BUFFER_AUS);
            dsp = dspc.getMethod("createProcessor", String.class).invoke(null, "sony-di-dsp");
            db = dspc.getMethod("createBuffer", int.class).invoke(dsp, size);
            if (db == null || !(Boolean) dbc.getMethod("isValid").invoke(db)) throw new IllegalStateException("no device buffer");
            Object ab = c.getMethod("createAudioBuffer", dbc, int.class, int.class).invoke(track, db, 0, size);
            c.getMethod("setAudioBuffer", ab.getClass()).invoke(track, ab);

            Method write = c.getMethod("write", byte[].class, int.class, int.class, boolean.class);
            Method readPos = c.getMethod("getReadMarkerPosition"), writePos = c.getMethod("getWriteMarkerPosition");
            byte[] buf = new byte[AU * 4];

            for (int i = 0; i < PREFILL_AUS && running; i++) write.invoke(track, buf, 0, buf.length, false);
            Thread.sleep(300);
            c.getMethod("play").invoke(track);

            long start = System.currentTimeMillis(), lastLog = start;
            long firstRead = ((Number) readPos.invoke(track)).longValue();
            boolean active = false;
            int underruns = 0;
            while (running) {
                long r = ((Number) readPos.invoke(track)).longValue();
                long w = ((Number) writePos.invoke(track)).longValue();
                if (!active) {
                    if (r != firstRead) { active = true; nativeOutput(true); Log.i(TAG, "PCM audio running"); }
                    else if (System.currentTimeMillis() - start > 2000) throw new IllegalStateException("firmware never started reading");
                }
                nativeMarker(r);
                long lag = w - r;
                int target = TARGET_LAG;
                if (active && lag <= 0) underruns++;
                if (lag < target) {
                    nativeMix(buf, w);
                    write.invoke(track, buf, 0, buf.length, false);
                } else {
                    Thread.sleep(4);
                }
                long now = System.currentTimeMillis();
                if (now - lastLog > 30000) {
                    Log.i(TAG, "audio ok: read=" + r + " write=" + w + " underruns=" + underruns);
                    lastLog = now;
                }
            }
        } catch (java.lang.reflect.InvocationTargetException e) {
            Log.e(TAG, "Sony audio failed, playing without sound", e.getCause());
        } catch (Throwable e) {
            Log.e(TAG, "Sony audio failed, playing without sound", e);
        } finally {
            nativeOutput(false);
            try { if (track != null) c.getMethod("stop").invoke(track); } catch (Throwable e) { Log.e(TAG, "track stop", e); }
            try { if (track != null) c.getMethod("release").invoke(track); } catch (Throwable e) { Log.e(TAG, "track release", e); }
            try { if (db != null) dbc.getMethod("release").invoke(db); } catch (Throwable e) { Log.e(TAG, "buffer release", e); }
            try { if (dsp != null) dspc.getMethod("release").invoke(dsp); } catch (Throwable e) { Log.e(TAG, "dsp release", e); }
            try { if (am != null) amc.getMethod("release").invoke(am); } catch (Throwable e) { Log.e(TAG, "am release", e); }
            Log.i(TAG, "Sony audio closed");
        }
    }
}
