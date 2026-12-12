# Draws the launcher icon (a small handheld console, no brand marks) at the three sizes the app ships.
import os
from PIL import Image, ImageDraw
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
for folder, size in (("mdpi", 48), ("hdpi", 72), ("xhdpi", 96)):
    S = 4 * size
    im = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    body = (70, 90, 160, 255)
    d.rounded_rectangle([S * 0.18, S * 0.04, S * 0.82, S * 0.96], S // 12, fill=body)
    d.rectangle([S * 0.26, S * 0.12, S * 0.74, S * 0.50], fill=(30, 30, 40, 255))
    d.rectangle([S * 0.31, S * 0.17, S * 0.69, S * 0.45], fill=(150, 200, 120, 255))
    w = (235, 235, 240, 255)
    d.rectangle([S * 0.27, S * 0.66, S * 0.43, S * 0.71], fill=w)
    d.rectangle([S * 0.325, S * 0.605, S * 0.375, S * 0.765], fill=w)
    d.ellipse([S * 0.58, S * 0.66, S * 0.66, S * 0.74], fill=(220, 60, 80, 255))
    d.ellipse([S * 0.66, S * 0.60, S * 0.74, S * 0.68], fill=(220, 60, 80, 255))
    out = os.path.join(root, "app", "res", "drawable-" + folder)
    os.makedirs(out, exist_ok=True)
    im.resize((size, size), Image.LANCZOS).save(os.path.join(out, "ic_launcher.png"))
print("icons done")
