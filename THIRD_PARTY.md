# Third-party code

The app (libcamemu.so) is built with the code below. `scripts/fetch-core.sh` downloads it from
Walnut-CGB v1.2.4 (https://github.com/Mr-PauI/Walnut-CGB, sha256-checked); it is not stored in this repository.

| Part | Copyright | License |
|---|---|---|
| Walnut-CGB (`walnut_cgb.h`, `extras/sgb.h` palettes) | Copyright (c) 2025-2026 Mr. Paul (Mr-PauI) | MIT |
| Peanut-GB, which Walnut-CGB extends | Copyright (c) 2018-2023 Mahyar Koshkouei | MIT |
| Parts taken from SameBoy, marked in `walnut_cgb.h` | Copyright (c) 2015-2019 Lior Halphon | MIT |
| minigb_apu (sound), based on MiniGBS | Copyright (c) 2017 Alex Baines, Copyright (c) 2019 Mahyar Koshkouei | MIT |
| Palette table for black-and-white games (`app/jni/emu.c`), ported from Walnut-CGB's SDL example | Copyright (c) 2025 Mr. Paul; Copyright (c) 2018-2023 Mahyar Koshkouei | MIT |

The MIT License text for all of them:

```
Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

`app/src/dev/camemu/SonyAudio.java` comes from CamTube (https://github.com/gottenvuran/a6500-camtube, MIT).

The PC tests also use the test ROMs bundled with Walnut-CGB: Blargg's `cpu_instrs` and `instr_timing`,
and `dmg-acid2` by Matt Currie (MIT). They are not part of the app.
