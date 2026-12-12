package dev.camemu;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.Typeface;

import java.util.List;

/** Draws the upright 480x640 pages (game list, panel under the game) with Canvas, so Turkish text just works. */
final class Ui {
    static final int W = 480, H = 640, GAME_H = 432;
    static final Rect SELECT = new Rect(24, 480, 228, 592);
    static final Rect START = new Rect(252, 480, 456, 592);
    static final int LIST_ROWS = 10, ROW_H = 46, LIST_Y = 84;

    private static final int BG = 0xFF101418, PANEL = 0xFF1B1F2A, ACCENT = 0xFF3A6EA5, TEXT = 0xFFECEFF4,
            DIM = 0xFF8C96A8, WARN = 0xFFF2B950, BUTTON = 0xFF3B4252, BUTTON_DOWN = 0xFF81A1C1;

    final Bitmap page = Bitmap.createBitmap(W, H, Bitmap.Config.RGB_565);
    private final Canvas c = new Canvas(page);
    private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);

    Ui() {
        p.setTypeface(Typeface.DEFAULT);
    }

    /** The game list. top: first row shown. message: shown above the hint line, may be null. */
    void list(List<String> names, int sel, int top, String empty, String message) {
        c.drawColor(BG);
        p.setColor(ACCENT);
        c.drawRect(0, 0, W, 64, p);
        text("Oyunlar", 24, 44, 30, TEXT, true);
        if (names.isEmpty()) {
            wrap(empty, 24, 140, 26, DIM, W - 48);
        } else {
            for (int i = 0; i < LIST_ROWS && top + i < names.size(); i++) {
                int y = LIST_Y + i * ROW_H;
                boolean s = top + i == sel;
                if (s) {
                    p.setColor(BUTTON);
                    c.drawRoundRect(new RectF(12, y, W - 12, y + ROW_H - 4), 8, 8, p);
                }
                text(fit(names.get(top + i), W - 56, 24), 28, y + 31, 24, s ? TEXT : DIM, s);
            }
            if (names.size() > LIST_ROWS) {  // where we are in a long list
                int track = LIST_ROWS * ROW_H, h = Math.max(24, track * LIST_ROWS / names.size());
                int y = LIST_Y + (track - h) * top / Math.max(1, names.size() - LIST_ROWS);
                p.setColor(BUTTON);
                c.drawRect(W - 8, y, W - 4, y + h, p);
            }
        }
        if (message != null) wrap(message, 24, 564, 22, WARN, W - 48);
        text("Fn: başlat    MENU: çık", 24, 624, 20, DIM, false);
    }

    /** The panel under the game. overlay: a short line in the panel (volume), may be null. */
    void panel(boolean selectDown, boolean startDown, String overlay) {
        p.setColor(PANEL);
        c.drawRect(0, GAME_H, W, H, p);
        button(SELECT, "SELECT", selectDown);
        button(START, "START", startDown);
        String top = overlay != null ? overlay : "MENU: menü";
        text(top, (W - (int) measure(top, 20)) / 2, 464, 20, overlay != null ? WARN : DIM, overlay != null);
    }

    private void button(Rect r, String label, boolean down) {
        p.setColor(down ? BUTTON_DOWN : BUTTON);
        c.drawRoundRect(new RectF(r), 18, 18, p);
        float w = measure(label, 28);
        text(label, (int) (r.centerX() - w / 2), r.centerY() + 10, 28, down ? BG : TEXT, true);
    }

    private float measure(String s, int size) {
        p.setTextSize(size);
        p.setFakeBoldText(false);
        return p.measureText(s);
    }

    private void text(String s, int x, int y, int size, int color, boolean bold) {
        p.setColor(color);
        p.setTextSize(size);
        p.setFakeBoldText(bold);
        c.drawText(s, x, y, p);
        p.setFakeBoldText(false);
    }

    private String fit(String s, int width, int size) {
        p.setTextSize(size);
        if (p.measureText(s) <= width) return s;
        while (s.length() > 1 && p.measureText(s + "…") > width) s = s.substring(0, s.length() - 1);
        return s + "…";
    }

    /** Draws s over as many lines as it needs, breaking at spaces. */
    private void wrap(String s, int x, int y, int size, int color, int width) {
        p.setTextSize(size);
        String line = "";
        for (String word : s.split(" ")) {
            String next = line.isEmpty() ? word : line + " " + word;
            if (!line.isEmpty() && p.measureText(next) > width) {
                text(line, x, y, size, color, false);
                y += size + 8;
                line = word;
            } else {
                line = next;
            }
        }
        if (!line.isEmpty()) text(line, x, y, size, color, false);
    }
}
