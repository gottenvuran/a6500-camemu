# Turns a CamEmu screenshot (raw RGB565, landscape 640x480) into an upright PNG.
# Usage: python3 scripts/shot.py CESHOT.RAW out.png [--flip]
import sys
from PIL import Image
raw = open(sys.argv[1], "rb").read()
assert len(raw) == 640 * 480 * 2, len(raw)
px = bytearray()
for i in range(0, len(raw), 2):
    c = raw[i] | (raw[i + 1] << 8)
    px += bytes(((c >> 11) << 3, ((c >> 5) & 63) << 2, (c & 31) << 3))
im = Image.frombytes("RGB", (640, 480), bytes(px))
# grip down: portrait (x, y) = landscape (y, 479 - x), a clockwise turn; flipped: the other way
im = im.rotate(90 if "--flip" in sys.argv else -90, expand=True)
im.save(sys.argv[2])
