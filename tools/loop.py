"""Turns a recording of a scene into a looping GIF. The pictures in the README were made like this:

  COLUMNS=120 LINES=24 bin/grove lake --seed 7 --moon 0.42 --sync --fps 12.5 --frames 4000 > lake.rec
  FONT=CascadiaMono.ttf python tools/loop.py lake.rec docs/lake.gif 120 24 12.5 8 13 0.7

The numbers are columns, lines, frames per second and, in seconds, the shortest loop, the longest loop
and the fade that closes it. One more number names a frame that the loop has to show.

  lake    120 24  --seed 7 --moon 0.42 --fps 12.5 --frames 4000    8 13 0.7
  fire     72 20  --seed 3 --fps 16.6667 --frames 4000             4 8 0.3
  aurora   72 20  --seed 2 --fps 8.3333 --frames 1500              9 14 1.6
  storm    72 20  --seed 10 --fps 16.6667 --frames 3000            8 12 0.8 1578
  pond     72 20  --seed 4 --fps 12.5 --frames 3000                8 13 0.7

Needs Pillow and NumPy. GIFs count time in hundredths of a second, hence the odd frame rates."""
import os
import re
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

CW, CH = 10, 20  # one character, in pixels
SEQUENCE = re.compile(r"\x1b\[(\??)([\d;]*)([A-Za-z])|([^\x1b])")


def frames_of(path, w, h):
    """The characters and colours of every frame; --sync marks where each one ends."""
    ch, fg = np.full((h, w), 32, np.uint16), np.zeros((h, w), np.uint8)
    x = y = colour = 0
    out = []
    with open(path, encoding="utf-8", newline="") as f:
        text = f.read()
    for private, digits, last, char in SEQUENCE.findall(text):
        if char:
            if char >= " " and x < w and y < h:
                ch[y, x], fg[y, x] = ord(char), colour if char != " " else 0
                x += 1
            continue
        if private:
            if digits == "2026" and last == "l":
                out.append((ch.copy(), fg.copy()))
            continue
        p = [int(v or 0) for v in digits.split(";")]
        if last == "H":
            y, x = max(p[0], 1) - 1, (max(p[1], 1) if len(p) > 1 else 1) - 1
        elif last == "C":
            x += max(p[0], 1)
        elif last == "J":
            ch[:], fg[:] = 32, 0
        elif last == "m" and p[0] == 38:
            colour = p[2]
    return np.array([o[0] for o in out]), np.array([o[1] for o in out])


def rgb(i):
    if i < 16:
        return 0, 0, 0
    if i < 232:
        level = [0, 95, 135, 175, 215, 255]
        return level[(i - 16) // 36], level[(i - 16) // 6 % 6], level[(i - 16) % 6]
    return (8 + (i - 232) * 10,) * 3


PALETTE = np.array([rgb(i) for i in range(256)], np.float32)


def draw_glyphs(chars, font):
    glyph = np.zeros((65536, CH, CW), np.float32)
    for c in np.unique(chars):
        im = Image.new("L", (CW * 3, CH * 3))
        ImageDraw.Draw(im).text((CW, CH), chr(c), font=font, fill=255)
        glyph[c] = np.asarray(im, np.float32)[CH:2 * CH, CW:2 * CW] / 255
    return glyph


def main():
    source, target = sys.argv[1:3]
    w, h = int(sys.argv[3]), int(sys.argv[4])
    fps = float(sys.argv[5])
    shortest, longest, fade = (round(float(v) * fps) for v in sys.argv[6:9])
    show = int(sys.argv[9]) if len(sys.argv) > 9 else None
    font = ImageFont.truetype(os.environ["FONT"], CW * 2048 / 1200)  # Cascadia Mono: 1200 units wide of 2048
    ch, fg = frames_of(source, w, h)
    glyph = draw_glyphs(ch, font)

    # The start and length whose ends look most alike, for as long as the fade lasts
    ink = (glyph.mean((1, 2))[ch] * PALETTE[fg].mean(-1)).reshape(len(ch), -1)
    key = (ch.astype(np.uint32) << 8 | fg).reshape(len(ch), -1)
    best = (np.inf, 0, 0)
    for n in range(shortest, longest + 1):
        differ = np.where(key[n:] != key[:-n], ink[n:] + ink[:-n], 0).sum(1)
        differ = np.convolve(differ, np.ones(fade) / fade, "valid")
        differ[:round(5 * fps)] = np.inf  # a scene needs a moment to fill up
        if show is not None:
            differ[:max(0, show - n + fade)] = differ[max(0, show - 3 * fade):] = np.inf
        i = int(np.argmin(differ))
        best = min(best, (float(differ[i]), i, n))
    _, start, n = best

    def picture(k):
        im = glyph[ch[k]][..., None] * PALETTE[fg[k]][:, :, None, None, :]
        return im.transpose(0, 2, 1, 3, 4).reshape(h * CH, w * CW, 3)

    out = []
    for k in range(n):  # the last frames turn into the ones that came before the first
        p, over = picture(start + fade + k), k - (n - fade)
        if over >= 0:
            q, a = picture(start + over), (over + 1) / (fade + 1) * np.pi / 2
            p = np.minimum(p * np.cos(a) + q * np.sin(a), np.maximum(p, q))
        out.append(Image.fromarray(p.round().astype(np.uint8)))
    some = np.concatenate([np.asarray(out[k]) for k in np.linspace(0, n - 1, 14).astype(int)])
    colours = Image.fromarray(some).quantize(200, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    out = [p.quantize(palette=colours, dither=Image.Dither.NONE) for p in out]
    out[0].save(target, save_all=True, append_images=out[1:], duration=round(100 / fps) * 10, loop=0, disposal=1)
    print(f"{target}: frames {start + fade} to {start + fade + n}, {n / fps:.1f} s, {os.path.getsize(target) / 1e6:.2f} MB")


main()
