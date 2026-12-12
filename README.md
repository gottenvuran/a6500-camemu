# CamEmu

A Game Boy / Game Boy Color emulator for the Sony a6500 (Android 4.1.2 inside the camera).
Hold the camera upright, grip down: the game fills the top of the screen at 3x, and Select and Start
are touch buttons below it. Sound comes from the camera speaker.

<img src="docs/screen.png" width="240"> <img src="docs/menu.png" width="240">

The screenshots show [µCity](https://github.com/AntonioND/ucity) by Antonio Niño Díaz, a free
Game Boy Color game (art CC BY-SA 4.0).

## Games

CamEmu contains no games and downloads none. Put your own `.gb` / `.gbc` files in a folder named
`GBC` at the top of the memory card. Saves sit next to each game:

- `<game>.sav`: the game's own save (battery RAM). It is written when the menu opens, when you
  leave the game and when the app goes to the background.
- `<game>.st0`: one quick-save slot (menu: Durumu kaydet / Durumu yükle). It only opens with the
  same CamEmu build.

Files are written to `<name>.tmp` first and then renamed, so a cut-off write leaves the old save in place.

## Controls (camera held upright, grip down)

| Camera | Game Boy |
|---|---|
| Control wheel up / down / left / right | D-pad, turned for the upright grip |
| Fn | A |
| AEL | B |
| Touch buttons under the picture | Select, Start |
| Control wheel turn | Sound level (0-10) |
| MENU | Pause menu |

The pause menu (Turkish) has: Devam (continue), Durumu kaydet (quick save), Durumu yükle (quick load),
Ekranı çevir (turn the screen 180° for a grip-up hold), Oyun listesi (game list), Çık (quit).

In the game list: up / down choose, Fn starts, MENU quits.

## How it works

- Core: [Walnut-CGB](https://github.com/Mr-PauI/Walnut-CGB) v1.2.4 (MIT), a Game Boy Color
  extension of Peanut-GB; sound: minigb_apu (MIT). `app/jni/emu.c` wraps both. Black-and-white
  games get a colour palette by title, like Walnut-CGB's SDL example.
- The a6500's CPU (4x Cortex-A5) has no NEON: all native code is built with `-mfpu=vfpv3-d16`.
  `scripts/check-no-neon.sh` checks the library: one NEON instruction would reboot the camera.
- The picture is drawn into the 640x480 landscape window, rotated and scaled by our own code
  (`app/jni/video.c`). It shows 30 frames per second; the core draws only those (frame skip).
- Sound goes through Sony's own audio track (the Android audio output on this camera is silent).
  The speaker's pace drives emulation through a sample ring (`app/jni/run.c`), about 180 ms late.
  The sound session is open only while a game plays.
- The app tells the camera not to power itself off while it is in front.

Measured on the camera: the core runs a test ROM at about 120 frames per second with every other
frame drawn; games run at 59.7 frames per second with sound.

## Build

Needs the Android SDK (build-tools 34, platform 16), NDK 23 and a JDK under `tools/`, linked as
`tools/android-sdk` and `tools/jdk`, plus Python 3 with Pillow.

```
bash scripts/fetch-core.sh      # Walnut-CGB into third_party/ (sha256-checked)
bash scripts/host-test.sh       # PC tests: cpu_instrs, instr_timing, dmg-acid2, bad ROMs, saves
bash app/build.sh               # app/camemu.apk
bash scripts/check-no-neon.sh
adb install app/camemu.apk
```

Test hooks (adb):

```
adb shell am broadcast -a dev.camemu.CMD --es rom /data/local/tmp/game.gbc   # load and play
adb shell am broadcast -a dev.camemu.CMD --es key fn          # up down left right center menu fn ael wheelcw wheelccw
adb shell am broadcast -a dev.camemu.CMD --es hold fn,right   # hold keys for 500 ms
adb shell am broadcast -a dev.camemu.CMD --es tap 350,530     # touch, upright coordinates
adb shell am broadcast -a dev.camemu.CMD --ez shot true       # /data/local/tmp/CESHOT.RAW
python3 scripts/shot.py CESHOT.RAW shot.png [--flip]
adb shell am start -n dev.camemu/.EmuActivity --es bench /data/local/tmp/game.gbc   # speed test, log only
```

Never `am force-stop` or `adb install -r` while a game plays: leave it with MENU first. The Sony
sound session must be closed (log line `Sony audio closed`), or the camera may lose its sound until
restarted.

## License

MIT, see `LICENSE`. Third-party code and its notices: `THIRD_PARTY.md`.
