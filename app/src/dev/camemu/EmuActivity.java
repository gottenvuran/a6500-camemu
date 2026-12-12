package dev.camemu;

import android.app.Activity;
import android.os.Bundle;
import android.util.Log;

import java.io.ByteArrayOutputStream;
import java.io.FileInputStream;
import java.io.InputStream;

/** Main screen. Task 3: only the speed test (am start ... --es bench /data/local/tmp/x.gb). */
public class EmuActivity extends Activity {
    static final String TAG = "CamEmu";

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        final String benchPath = getIntent().getStringExtra("bench");
        if (benchPath != null) {
            new Thread(new Runnable() {
                public void run() {
                    try {
                        byte[] rom = readFile(benchPath);
                        Log.i(TAG, "bench result: " + Native.nativeBench(rom, 600));
                    } catch (Exception ex) {
                        Log.e(TAG, "bench failed", ex);
                    }
                }
            }).start();
        }
    }

    private static byte[] readFile(String path) throws Exception {
        InputStream in = new FileInputStream(path);
        try {
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            byte[] buf = new byte[16384];
            for (int n; (n = in.read(buf)) > 0; ) out.write(buf, 0, n);
            return out.toByteArray();
        } finally {
            in.close();
        }
    }
}
