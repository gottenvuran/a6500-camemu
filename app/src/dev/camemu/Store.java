package dev.camemu;

import android.os.Environment;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Comparator;
import java.util.List;
import java.util.Locale;

/** The memory card: the game list in GBC/, ROM reading, and save files written whole or not at all. */
final class Store {
    static final int MAX_ROM = 8 << 20;

    private Store() {}

    static boolean cardReady() {
        return Environment.MEDIA_MOUNTED.equals(Environment.getExternalStorageState());
    }

    static File folder() {
        return new File(Environment.getExternalStorageDirectory(), "GBC");
    }

    /** .gb and .gbc files, sorted by name ignoring case; empty when the folder is missing. */
    static List<File> listGames() {
        List<File> out = new ArrayList<File>();
        File[] all = folder().listFiles();
        if (all == null) return out;
        for (File f : all) {
            String n = f.getName().toLowerCase(Locale.ROOT);
            if (f.isFile() && (n.endsWith(".gb") || n.endsWith(".gbc"))) out.add(f);
        }
        Collections.sort(out, new Comparator<File>() {
            public int compare(File a, File b) { return a.getName().compareToIgnoreCase(b.getName()); }
        });
        return out;
    }

    /** The name without .gb / .gbc. */
    static String baseName(File f) {
        String n = f.getName();
        int dot = n.lastIndexOf('.');
        return dot > 0 ? n.substring(0, dot) : n;
    }

    static byte[] readRom(File f) throws IOException {
        long len = f.length();
        if (len > MAX_ROM) throw new IOException("too big: " + len + " bytes");
        return readAll(f);
    }

    static byte[] readAll(File f) throws IOException {
        InputStream in = new FileInputStream(f);
        try {
            ByteArrayOutputStream out = new ByteArrayOutputStream((int) Math.max(0, Math.min(f.length(), MAX_ROM)));
            byte[] buf = new byte[65536];
            for (int n; (n = in.read(buf)) > 0; ) {
                out.write(buf, 0, n);
                if (out.size() > MAX_ROM) throw new IOException("too big");
            }
            return out.toByteArray();
        } finally {
            in.close();
        }
    }

    /** A save file's bytes, or null when there is none. Falls back to f.tmp when f itself is missing (a
     *  replacement cut off between deleting f and renaming the synced f.tmp). */
    static byte[] readSave(File f) throws IOException {
        if (f.isFile()) return readAll(f);
        File tmp = new File(f.getPath() + ".tmp");
        return tmp.isFile() ? readAll(tmp) : null;
    }

    /** Writes f.tmp, syncs it, then puts it in f's place: a cut-off write never replaces the old file. */
    static void writeAtomic(File f, byte[] data) throws IOException {
        File tmp = new File(f.getPath() + ".tmp");
        FileOutputStream out = new FileOutputStream(tmp);
        try {
            out.write(data);
            out.flush();
            out.getFD().sync();
        } finally {
            out.close();
        }
        // On the camera's vfat partitions every file shows as owned by "system": a 0600 file is then
        // unreadable for the very app that wrote it.
        tmp.setReadable(true, false);
        if (!tmp.renameTo(f)) {   // FAT on the card refuses renaming onto an existing file
            if (f.exists() && !f.delete()) throw new IOException("cannot replace " + f);
            if (!tmp.renameTo(f)) throw new IOException("cannot rename " + tmp);
        }
    }
}
