#!/usr/bin/env python3
"""Generates the HL Survival menu art: the main menu logo and background.

Writes uncompressed VTF 7.2 textures plus VMTs into game/mod_hlsurvival/materials.
Needs Pillow and numpy. Run from anywhere:  python3 tools/make_ui_assets.py
"""
import os, struct
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MOD = os.path.join(ROOT, "game", "mod_hlsurvival")
FONTS = os.path.join(MOD, "resource", "fonts")
ACCENT = (240, 140, 40)

# --- VTF writer -------------------------------------------------------------
FMT_RGBA8888, FMT_RGB888 = 0, 2
FLAG_CLAMPS, FLAG_CLAMPT, FLAG_NOMIP, FLAG_NOLOD, FLAG_EIGHTBITALPHA = 0x4, 0x8, 0x100, 0x200, 0x2000

def write_vtf(path, img):
    has_alpha = img.mode == "RGBA"
    fmt = FMT_RGBA8888 if has_alpha else FMT_RGB888
    img = img.convert("RGBA" if has_alpha else "RGB")
    w, h = img.size
    flags = FLAG_CLAMPS | FLAG_CLAMPT | FLAG_NOMIP | FLAG_NOLOD | (FLAG_EIGHTBITALPHA if has_alpha else 0)
    arr = np.asarray(img, dtype=np.float32) / 255.0
    refl = arr[..., :3].reshape(-1, 3).mean(axis=0)
    hdr = b"VTF\0" + struct.pack("<2I I HH I HH 4x 3f 4x f I B I BB H",
                                 7, 2, 80, w, h, flags, 1, 0, *refl, 1.0, fmt, 1, 0xFFFFFFFF, 0, 0, 1)
    hdr = hdr.ljust(80, b"\0")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(hdr)
        f.write(img.tobytes())

def write_vmt(path, basetexture, translucent):
    extra = '\t"$translucent" "1"\n' if translucent else ""
    with open(path, "w") as f:
        f.write('"UnlitGeneric"\n{\n\t"$basetexture" "%s"\n%s\t"$vertexcolor" "1"\n\t"$vertexalpha" "1"\n'
                '\t"$ignorez" "1"\n\t"$no_fullbright" "1"\n\t"$nolod" "1"\n}\n' % (basetexture, extra))

# --- Background -------------------------------------------------------------
def smooth_noise(w, h, scale, rng):
    small = rng.random((max(2, h // scale), max(2, w // scale)))
    return np.asarray(Image.fromarray((small * 255).astype(np.uint8)).resize((w, h), Image.BICUBIC), np.float32) / 255.0

def make_background(w, h, seed=7):
    rng = np.random.default_rng(seed)
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    u, v = x / w, y / h

    # Cold, dark base: blue-grey up top, near black at the floor.
    base = np.stack([14 + 10 * (1 - v), 17 + 12 * (1 - v), 21 + 16 * (1 - v)], -1)

    # Fog banks drifting across the scene
    fog = smooth_noise(w, h, 160, rng) * 0.6 + smooth_noise(w, h, 60, rng) * 0.4
    fog = np.clip((fog - 0.35) * 1.6, 0, 1) * (0.35 + 0.65 * v)
    base += fog[..., None] * np.array([22, 26, 30])

    # Light shafts from the upper right
    shafts = np.zeros((h, w), np.float32)
    for i in range(7):
        cx = w * (0.55 + 0.4 * rng.random())
        width = w * (0.01 + 0.03 * rng.random())
        slope = 0.35 + 0.2 * rng.random()
        d = np.abs((x - cx) + (y * slope))
        shafts += np.exp(-(d / width) ** 2) * (0.4 + 0.6 * rng.random())
    shafts *= (1 - v) ** 1.5 * (0.5 + 0.5 * fog)
    base += shafts[..., None] * np.array([26, 30, 34])

    # Warm emergency light glowing low on the right
    gx, gy = 0.78, 0.82
    glow = np.exp(-(((u - gx) * 1.6) ** 2 + ((v - gy) * 2.4) ** 2) * 6.0)
    base += glow[..., None] * np.array([ACCENT[0] * 0.55, ACCENT[1] * 0.45, ACCENT[2] * 0.3])

    # Silhouetted ruined structure: jagged skyline and girders, blurred like depth of field
    sil = Image.new("L", (w, h), 0)
    d = ImageDraw.Draw(sil)
    pts = [(0, h)]
    xx = 0
    while xx < w:
        top = h * (0.55 + 0.3 * rng.random())
        pts += [(xx, top), (xx + w * (0.02 + 0.05 * rng.random()), top)]
        xx += w * (0.03 + 0.07 * rng.random())
    pts += [(w, h)]
    d.polygon(pts, fill=150)
    for i in range(9):
        x0 = w * rng.random(); y0 = h * (0.2 + 0.5 * rng.random())
        d.line([(x0, y0), (x0 + w * (0.2 * rng.random() - 0.1), h)], fill=190, width=int(3 + 8 * rng.random()))
    for i in range(5):
        x0 = w * (0.4 + 0.6 * rng.random()); y0 = h * (0.1 + 0.4 * rng.random())
        d.line([(x0, y0), (x0 - w * 0.25 * rng.random(), y0 + h * 0.15 * rng.random())], fill=170, width=int(2 + 5 * rng.random()))
    sil = np.asarray(sil.filter(ImageFilter.GaussianBlur(w / 300)), np.float32) / 255.0
    base *= (1 - sil[..., None] * 0.75)

    # Darker on the left so the menu reads, plus a vignette
    left = np.clip(1.0 - (0.55 - u) * 1.3, 0.35, 1.0)
    vig = 1.0 - 0.55 * (((u - 0.55) * 1.3) ** 2 + ((v - 0.5) * 1.6) ** 2)
    base *= (left * np.clip(vig, 0.2, 1.0))[..., None]

    # Film grain
    base += rng.normal(0, 2.2, (h, w, 1))
    return Image.fromarray(np.clip(base, 0, 255).astype(np.uint8), "RGB")

# --- Logo -------------------------------------------------------------------
def make_logo(w=1024, h=256):
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    big = ImageFont.truetype(os.path.join(FONTS, "BarlowCondensed-SemiBold.ttf"), 170)
    small = ImageFont.truetype(os.path.join(FONTS, "BarlowCondensed-Medium.ttf"), 46)

    # "HALF-LIFE" kicker, letter-spaced
    x = 10
    for ch in "HALF-LIFE":
        ImageDraw.Draw(img).text((x, 6), ch, font=small, fill=(200, 204, 210, 255))
        x += small.getlength(ch) + 9

    # "SURVIVAL" with a brushed metal gradient like the Portal 2 wordmark
    text = "SURVIVAL"
    tw = big.getlength(text)
    mask = Image.new("L", (w, h), 0)
    ImageDraw.Draw(mask).text((4, 30), text, font=big, fill=255)
    grad = np.zeros((h, w, 4), np.uint8)
    t = np.clip((np.arange(h) - 60) / 170.0, 0, 1)[:, None]
    shade = (232 - 90 * t) * np.ones((1, w))
    grad[..., 0] = shade; grad[..., 1] = shade + 2; grad[..., 2] = shade + 6
    grad[..., 3] = np.asarray(mask)
    word = Image.fromarray(grad, "RGBA")

    shadow = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    shadow.putalpha(mask.filter(ImageFilter.GaussianBlur(6)).point(lambda a: int(a * 0.7)))
    img = Image.alpha_composite(img, shadow)
    img = Image.alpha_composite(img, word)

    # Accent bar with a lambda, in place of Portal's blue figure bar
    bx = int(4 + tw + 18)
    bar = ImageDraw.Draw(img)
    bar.rectangle([bx, 58, bx + 10, 222], fill=ACCENT + (255,))
    lam = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", 90)
    bar.text((bx + 20, 92), "λ", font=lam, fill=ACCENT + (255,))
    return img

# --- Goo foam texture -------------------------------------------------------
def make_goo_foam(size=256, seed=11):
    """Tileable pale foam: overlapping bubbles with soft dark rims."""
    rng = np.random.default_rng(seed)
    y, x = np.mgrid[0:size, 0:size].astype(np.float32)
    shade = np.ones((size, size), np.float32)
    for _ in range(140):
        cx, cy = rng.random() * size, rng.random() * size
        r = size * (0.015 + 0.06 * rng.random() ** 2)
        # wrap-around distance so the texture tiles
        dx = np.minimum(np.abs(x - cx), size - np.abs(x - cx))
        dy = np.minimum(np.abs(y - cy), size - np.abs(y - cy))
        d = np.sqrt(dx * dx + dy * dy) / r
        rim = np.exp(-((d - 1.0) / 0.12) ** 2) * 0.16      # thin darker bubble edge
        glint = np.exp(-((d - 0.45) / 0.18) ** 2) * 0.05    # faint highlight inside
        shade -= rim
        shade += glint * (d < 1.0)
    shade = np.clip(shade, 0.72, 1.0)
    rgb = np.stack([shade, shade, shade], -1) * 255.0
    return Image.fromarray(rgb.astype(np.uint8), "RGB")

def main():
    bg_wide = make_background(2048, 1024)
    write_vtf(os.path.join(MOD, "materials/console/background01_widescreen.vtf"), bg_wide)
    write_vmt(os.path.join(MOD, "materials/console/background01_widescreen.vmt"), "console/background01_widescreen", False)
    bg_43 = make_background(1024, 1024, seed=7)
    write_vtf(os.path.join(MOD, "materials/console/background01.vtf"), bg_43)
    write_vmt(os.path.join(MOD, "materials/console/background01.vmt"), "console/background01", False)

    logo = make_logo()
    write_vtf(os.path.join(MOD, "materials/vgui/logo/hlsurvival.vtf"), logo)
    write_vmt(os.path.join(MOD, "materials/vgui/logo/hlsurvival.vmt"), "vgui/logo/hlsurvival", True)

    foam = make_goo_foam()
    write_vtf(os.path.join(MOD, "materials/survival/goo_foam.vtf"), foam)
    with open(os.path.join(MOD, "materials/survival/goo.vmt"), "w") as f:
        f.write('"UnlitGeneric"\n{\n\t"$basetexture" "survival/goo_foam"\n\t"$vertexcolor" "1"\n}\n')

    # Previews for checking without the game
    prev = os.path.join(ROOT, "tools", "ui_preview")
    os.makedirs(prev, exist_ok=True)
    bg_wide.save(os.path.join(prev, "background.png"))
    logo.save(os.path.join(prev, "logo.png"))
    print("Wrote menu background and logo.")

if __name__ == "__main__":
    main()
