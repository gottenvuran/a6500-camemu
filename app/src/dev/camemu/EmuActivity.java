package dev.camemu;

import android.app.Activity;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.SharedPreferences;
import android.os.Bundle;
import android.os.Handler;
import android.util.Log;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;

import java.io.File;
import java.util.ArrayList;
import java.util.List;

/**
 * The one screen: game list or game. The window is landscape 640x480; everything is drawn upright for a
 * camera held grip down (see video.h), so keys and touches are turned here too.
 */
public class EmuActivity extends Activity implements SurfaceHolder.Callback {
    static final String TAG = "CamEmu";
    static final String SHOT = "/data/local/tmp/CESHOT.RAW";

    // camera scan codes (KeyEvent.getScanCode; the key codes are 0 for most of them)
    static final int SC_UP = 103, SC_DOWN = 108, SC_LEFT = 105, SC_RIGHT = 106, SC_CENTER = 232,
            SC_MENU = 514, SC_FN = 520, SC_AEL = 638, SC_WHEEL_CW = 528, SC_WHEEL_CCW = 529;

    enum Mode { LIST, GAME, MENU }

    static final String[] MENU_ITEMS = { "Resume", "Save state", "Load state", "Flip screen", "Game list", "Quit" };

    private final Handler h = new Handler();
    private final Ui ui = new Ui();
    private Mode mode = Mode.LIST;
    private boolean flip;

    private List<File> games = new ArrayList<File>();
    private int sel, top;
    private String message;

    private int keyBits, touchBits;

    private File game;                // the loaded game's file
    private boolean saveBlocked;      // its .sav exists but could not be read: never overwrite it
    private int menuSel;
    private String menuMsg;
    private int[] menuFrame;          // the game picture behind the menu

    private SharedPreferences prefs;
    private SonyAudio audio;          // open only while a game plays
    private int volume;
    private String panelNote;         // shown in the panel for a second (sound level)
    private final Runnable clearNote = new Runnable() {
        public void run() {
            panelNote = null;
            if (mode == Mode.GAME) drawPanel();
        }
    };

    private final Runnable errorPoll = new Runnable() {
        public void run() {
            if (mode != Mode.GAME) return;
            String err = Native.nativeError();
            if (err != null) {
                Log.w(TAG, "game stopped: " + err);
                leaveGame(err);
                return;
            }
            h.postDelayed(this, 500);
        }
    };

    // Test hooks: adb shell am broadcast -a dev.camemu.CMD --es key fn | --es hold fn,right |
    //   --es tap 120,530 | --es rom /data/local/tmp/x.gb | --ez shot true
    private final BroadcastReceiver devCmd = new BroadcastReceiver() {
        @Override
        public void onReceive(Context ctx, Intent i) {
            if (i.hasExtra("rom")) startGame(new File(i.getStringExtra("rom")));
            if (i.hasExtra("key")) {
                final int sc = scanFor(i.getStringExtra("key"));
                key(sc, true, 0);
                h.postDelayed(new Runnable() { public void run() { key(sc, false, 0); } }, 100);
            }
            if (i.hasExtra("hold")) {
                final String[] names = i.getStringExtra("hold").split(",");
                for (String n : names) key(scanFor(n), true, 0);
                h.postDelayed(new Runnable() {
                    public void run() { for (String n : names) key(scanFor(n), false, 0); }
                }, 500);
            }
            if (i.hasExtra("tap")) {
                String[] xy = i.getStringExtra("tap").split(",");
                touch(MotionEvent.ACTION_DOWN, Integer.parseInt(xy[0].trim()), Integer.parseInt(xy[1].trim()));
                h.postDelayed(new Runnable() { public void run() { touch(MotionEvent.ACTION_UP, 0, 0); } }, 150);
            }
            if (i.getBooleanExtra("shot", false)) Native.nativeShot(SHOT);
            if (i.hasExtra("lag")) {
                SonyAudio.TARGET_LAG = i.getIntExtra("lag", 5);
                Log.i(TAG, "sound lag target " + SonyAudio.TARGET_LAG + " units");
            }
        }
    };

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        prefs = getSharedPreferences("settings", MODE_PRIVATE);
        volume = prefs.getInt("volume", 7);
        flip = prefs.getBoolean("flip", false);
        Native.nativeSetVolume(volume);
        SurfaceView sv = new SurfaceView(this);
        sv.getHolder().addCallback(this);
        sv.setOnTouchListener(new View.OnTouchListener() {
            public boolean onTouch(View v, MotionEvent e) {
                // landscape view -> upright page
                int px = flip ? (int) e.getY() : 479 - (int) e.getY();
                int py = flip ? 639 - (int) e.getX() : (int) e.getX();
                touch(e.getActionMasked(), px, py);
                return true;
            }
        });
        setContentView(sv);
        registerReceiver(devCmd, new IntentFilter("dev.camemu.CMD"));
        Native.nativeSetFlip(flip);

        final String benchPath = getIntent().getStringExtra("bench");
        if (benchPath != null) {
            new Thread(new Runnable() {
                public void run() {
                    try {
                        Log.i(TAG, "bench result: " + Native.nativeBench(Store.readAll(new File(benchPath)), 600));
                    } catch (Exception ex) {
                        Log.e(TAG, "bench failed", ex);
                    }
                }
            }).start();
        }
        showList();
    }

    @Override
    protected void onResume() {
        super.onResume();
        // Same broadcasts as the Doom port and OpenMemories apps: tell the camera which app is in front and keep
        // it from powering itself off while we run (it only counts its own key presses as activity).
        Intent i = new Intent("com.android.server.DAConnectionManagerService.AppInfoReceive");
        i.putExtra("package_name", getComponentName().getPackageName());
        i.putExtra("class_name", getComponentName().getClassName());
        sendBroadcast(i);
        setAutoPowerOff(false);
        // A game left in the background comes back paused, with the menu open (see onPause).
    }

    @Override
    protected void onPause() {
        if (mode == Mode.GAME) openMenu();   // stops the game and the sound, writes the battery save
        keyBits = 0;
        touchBits = 0;
        Native.nativeSetButtons(0);
        Native.nativeRun(false);
        stopAudio();
        h.removeCallbacks(errorPoll);
        setAutoPowerOff(true);
        super.onPause();
    }

    @Override
    protected void onDestroy() {
        Native.nativeRun(false);
        stopAudio();
        unregisterReceiver(devCmd);
        super.onDestroy();
    }

    private void setAutoPowerOff(boolean enable) {
        Intent i = new Intent("com.android.server.DAConnectionManagerService.apo");
        i.putExtra("apo_info", enable ? "APO/NORMAL" : "APO/NO");
        sendBroadcast(i);
    }

    // ---- surface ----
    public void surfaceCreated(SurfaceHolder holder) {}

    public void surfaceChanged(SurfaceHolder holder, int format, int w, int hgt) {
        Native.nativeSetSurface(holder.getSurface());
        redraw();
    }

    public void surfaceDestroyed(SurfaceHolder holder) {
        Native.nativeSetSurface(null);
    }

    private void redraw() {
        if (mode == Mode.LIST) drawList();
        else if (mode == Mode.MENU) drawMenu();
        else drawPanel();
    }

    // ---- list ----
    private void showList() {
        mode = Mode.LIST;
        games = Store.cardReady() ? Store.listGames() : new ArrayList<File>();
        String last = prefs.getString("last", null);
        for (int i = 0; last != null && i < games.size(); i++)
            if (games.get(i).getPath().equals(last)) sel = i;
        if (sel >= games.size()) sel = Math.max(0, games.size() - 1);
        drawList();
    }

    private void drawList() {
        List<String> names = new ArrayList<String>();
        for (File f : games) names.add(Store.baseName(f));
        if (sel < top) top = sel;
        if (sel >= top + Ui.LIST_ROWS) top = sel - Ui.LIST_ROWS + 1;
        String empty = Store.cardReady() ? "Put .gb / .gbc files in the GBC folder on the memory card" : "Cannot read the memory card";
        ui.list(names, sel, top, empty, message);
        Native.nativeSetUi(ui.page, true);
    }

    private void listKey(int dir, int sc) {
        int n = games.size();
        if (sc == SC_MENU) { finish(); return; }
        if (sc == SC_FN || sc == SC_CENTER) {
            if (n > 0) startGame(games.get(sel));
            return;
        }
        if (n == 0) return;
        if (dir == Native.BTN_UP) sel = Math.max(0, sel - 1);
        else if (dir == Native.BTN_DOWN) sel = Math.min(n - 1, sel + 1);
        else if (dir == Native.BTN_LEFT) sel = Math.max(0, sel - Ui.LIST_ROWS);
        else if (dir == Native.BTN_RIGHT) sel = Math.min(n - 1, sel + Ui.LIST_ROWS);
        else return;
        drawList();
    }

    // ---- game ----
    private void startGame(File f) {
        Native.nativeRun(false);
        if (mode == Mode.GAME) {   // another game while one plays (test hook): close up the old one first
            stopAudio();
            h.removeCallbacks(errorPoll);
            writeBattery();
        }
        String err;
        try {
            err = Native.nativeLoad(Store.readRom(f));
        } catch (Exception ex) {
            err = ex.toString();
        }
        if (err != null) {
            Log.w(TAG, "cannot open " + f + ": " + err);
            message = "Cannot open this file: " + f.getName();
            showList();
            return;
        }
        Log.i(TAG, "playing " + f);
        game = f;
        prefs.edit().putString("last", f.getPath()).apply();
        readBattery();
        message = null;
        mode = Mode.GAME;
        keyBits = 0;
        touchBits = 0;
        Native.nativeSetButtons(0);
        drawPanel();
        Native.nativeRun(true);
        startAudio();
        h.removeCallbacks(errorPoll);
        h.post(errorPoll);
    }

    private void leaveGame(String why) {
        Native.nativeRun(false);
        stopAudio();
        h.removeCallbacks(errorPoll);
        if (mode == Mode.GAME) writeBattery();
        keyBits = 0;
        touchBits = 0;
        Native.nativeSetButtons(0);
        message = why;
        showList();
    }

    private void drawPanel() {
        ui.panel((touchBits & Native.BTN_SELECT) != 0, (touchBits & Native.BTN_START) != 0, panelNote);
        Native.nativeSetUi(ui.page, false);
    }

    private void resumeGame() {
        mode = Mode.GAME;
        keyBits = 0;
        touchBits = 0;
        Native.nativeSetButtons(0);
        drawPanel();
        Native.nativeRun(true);
        startAudio();
        h.removeCallbacks(errorPoll);
        h.post(errorPoll);
    }

    // ---- menu ----
    /** Pauses the game: emulation and sound stop, the battery save goes to the card, the menu opens. */
    private void openMenu() {
        Native.nativeRun(false);
        stopAudio();
        h.removeCallbacks(errorPoll);
        keyBits = 0;
        touchBits = 0;
        Native.nativeSetButtons(0);
        mode = Mode.MENU;
        menuSel = 0;
        menuMsg = null;
        writeBattery();
        menuFrame = Native.nativeFrame();
        drawMenu();
    }

    private void drawMenu() {
        ui.menu(menuFrame, MENU_ITEMS, menuSel, game != null ? Store.baseName(game) : "", menuMsg);
        Native.nativeSetUi(ui.page, true);
    }

    private void menuKey(int dir, int sc) {
        if (sc == SC_MENU) { resumeGame(); return; }
        if (dir == Native.BTN_UP) menuSel = (menuSel + MENU_ITEMS.length - 1) % MENU_ITEMS.length;
        else if (dir == Native.BTN_DOWN) menuSel = (menuSel + 1) % MENU_ITEMS.length;
        else if (sc == SC_FN || sc == SC_CENTER) { menuPick(); return; }
        else return;
        menuMsg = null;
        drawMenu();
    }

    private void menuPick() {
        switch (menuSel) {
            case 0: resumeGame(); return;
            case 1: menuMsg = saveState() ? "Saved" : "Could not save"; break;
            case 2: menuMsg = loadState(); break;
            case 3:
                flip = !flip;
                prefs.edit().putBoolean("flip", flip).apply();
                Native.nativeSetFlip(flip);
                Log.i(TAG, "flip " + flip);
                menuMsg = null;
                break;
            case 4: showList(); return;
            case 5: finish(); return;
        }
        drawMenu();
    }

    // ---- saves (next to the game: GBC/<name>.sav, GBC/<name>.st0) ----
    private File saveFile(String ext) {
        return new File(game.getParentFile(), Store.baseName(game) + ext);
    }

    private void readBattery() {
        saveBlocked = false;
        byte[] ram = Native.nativeSaveRam();
        if (ram == null) return;   // this game keeps nothing
        File f = saveFile(".sav");
        try {
            byte[] b = Store.readSave(f);
            if (b == null) return;
            if (Native.nativeLoadSaveRam(b)) Log.i(TAG, "read " + f.getName() + " " + b.length + " bytes");
            else Log.w(TAG, "ignored " + f.getName() + ": " + b.length + " bytes, the game has " + ram.length);
        } catch (Exception ex) {
            Log.e(TAG, "cannot read " + f + ": keeping it, battery saves for this game are off", ex);
            saveBlocked = true;
        }
    }

    private void writeBattery() {
        if (game == null) return;
        byte[] ram = Native.nativeSaveRam();
        if (ram == null) return;
        File f = saveFile(".sav");
        if (saveBlocked) {
            Log.w(TAG, "not writing " + f.getName() + ": the existing one could not be read");
            menuMsg = "Game save unreadable, left as is";
            return;
        }
        try {
            Store.writeAtomic(f, ram);
            Log.i(TAG, "wrote " + f.getName() + " " + ram.length + " bytes");
        } catch (Exception ex) {
            Log.e(TAG, "cannot write " + f, ex);
            menuMsg = "Could not write the game save";
        }
    }

    private boolean saveState() {
        byte[] st = Native.nativeState();
        if (st == null) return false;
        File f = saveFile(".st0");
        try {
            Store.writeAtomic(f, st);
            Log.i(TAG, "wrote " + f.getName() + " " + st.length + " bytes");
            return true;
        } catch (Exception ex) {
            Log.e(TAG, "cannot write " + f, ex);
            return false;
        }
    }

    /** Returns the line to show. */
    private String loadState() {
        File f = saveFile(".st0");
        try {
            byte[] st = Store.readSave(f);
            if (st == null) return "No saved state";
            if (!Native.nativeLoadState(st)) {
                Log.w(TAG, "state " + f.getName() + " refused (" + st.length + " bytes)");
                return "State is from another version";
            }
            Log.i(TAG, "loaded state " + f.getName());
            return "Loaded";
        } catch (Exception ex) {
            Log.e(TAG, "cannot read " + f, ex);
            return "Could not read the state";
        }
    }

    // ---- sound ----
    private void startAudio() {
        if (audio != null) return;
        audio = new SonyAudio();
        audio.start();
    }

    /** Closes the Sony sound session and waits for it: never leave it open when the game stops. */
    private void stopAudio() {
        if (audio == null) return;
        audio.stop();
        audio = null;
    }

    private void changeVolume(int d) {
        volume = Math.max(0, Math.min(10, volume + d));
        Native.nativeSetVolume(volume);
        prefs.edit().putInt("volume", volume).apply();
        Log.i(TAG, "volume " + volume);
        panelNote = "Volume: " + volume + " / 10";
        drawPanel();
        h.removeCallbacks(clearNote);
        h.postDelayed(clearNote, 1000);
    }

    private void setButtons() {
        Native.nativeSetButtons(keyBits | touchBits);
    }

    // ---- input ----
    /** The upright direction (BTN_*) a physical direction key means, or 0. */
    private int direction(int sc) {
        switch (sc) {
            case SC_UP: return flip ? Native.BTN_LEFT : Native.BTN_RIGHT;
            case SC_RIGHT: return flip ? Native.BTN_UP : Native.BTN_DOWN;
            case SC_DOWN: return flip ? Native.BTN_RIGHT : Native.BTN_LEFT;
            case SC_LEFT: return flip ? Native.BTN_DOWN : Native.BTN_UP;
            default: return 0;
        }
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent e) {
        int a = e.getAction();
        if (a != KeyEvent.ACTION_DOWN && a != KeyEvent.ACTION_UP) return super.dispatchKeyEvent(e);
        if (key(e.getScanCode(), a == KeyEvent.ACTION_DOWN, e.getRepeatCount())) return true;
        return super.dispatchKeyEvent(e);
    }

    /** Returns true when the key is ours. */
    private boolean key(int sc, boolean down, int repeat) {
        int dir = direction(sc);
        boolean ours = dir != 0 || sc == SC_FN || sc == SC_AEL || sc == SC_MENU || sc == SC_CENTER
                || sc == SC_WHEEL_CW || sc == SC_WHEEL_CCW;
        if (!ours) return false;
        if (mode == Mode.LIST) {
            if (down) listKey(dir, sc);
            return true;
        }
        if (mode == Mode.MENU) {
            if (down && (repeat == 0 || dir != 0)) menuKey(dir, sc);
            return true;
        }
        if (sc == SC_MENU) {
            if (down && repeat == 0) openMenu();
            return true;
        }
        if (sc == SC_WHEEL_CW || sc == SC_WHEEL_CCW) {
            if (down) changeVolume(sc == SC_WHEEL_CW ? 1 : -1);
            return true;
        }
        int bit = dir != 0 ? dir : sc == SC_FN ? Native.BTN_A : sc == SC_AEL ? Native.BTN_B : 0;
        if (bit != 0) {
            keyBits = down ? keyBits | bit : keyBits & ~bit;
            setButtons();
        }
        return true;
    }

    /** px, py: upright page coordinates. */
    private void touch(int action, int px, int py) {
        if (mode != Mode.GAME) return;
        int bits = touchBits;
        if (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_MOVE) {
            bits = Ui.SELECT.contains(px, py) ? Native.BTN_SELECT : Ui.START.contains(px, py) ? Native.BTN_START : 0;
        } else if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL) {
            bits = 0;
        }
        if (bits != touchBits) {
            touchBits = bits;
            setButtons();
            drawPanel();
        }
    }

    private static int scanFor(String name) {
        String n = name.trim();
        if (n.equals("up")) return SC_UP;
        if (n.equals("down")) return SC_DOWN;
        if (n.equals("left")) return SC_LEFT;
        if (n.equals("right")) return SC_RIGHT;
        if (n.equals("center")) return SC_CENTER;
        if (n.equals("menu")) return SC_MENU;
        if (n.equals("fn")) return SC_FN;
        if (n.equals("ael")) return SC_AEL;
        if (n.equals("wheelcw")) return SC_WHEEL_CW;
        if (n.equals("wheelccw")) return SC_WHEEL_CCW;
        return -1;
    }
}
