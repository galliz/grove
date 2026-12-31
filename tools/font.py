"""font.py <CascadiaMono[wght].ttf> <out.ttf>: the few characters grove draws, for the web page.

Takes the regular weight as it is, hints included, and leaves everything else out. The result is a modified
version under the SIL Open Font License, so it has a name of its own; see web/font-licence.txt."""
import struct, sys

CHARS = [*range(0x20, 0x7F), 0xAF, 0xB0, 0xB4, 0xB7]  # Braille is drawn by the page

src = open(sys.argv[1], "rb").read()
table = {}
for i in range(struct.unpack_from(">H", src, 4)[0]):
    tag, _, at, size = struct.unpack_from(">4sLLL", src, 12 + 16 * i)
    table[tag.decode()] = src[at : at + size]


def glyph_of(c):
    cmap = table["cmap"]
    for i in range(struct.unpack_from(">H", cmap, 2)[0]):
        at = struct.unpack_from(">HHL", cmap, 4 + 8 * i)[2]
        if struct.unpack_from(">H", cmap, at)[0] != 4:
            continue
        n = struct.unpack_from(">H", cmap, at + 6)[0] // 2
        end, start, delta, offset = (at + 14 + 2 * n * k + 2 * (k > 0) for k in range(4))
        for s in range(n):
            if c <= struct.unpack_from(">H", cmap, end + 2 * s)[0]:
                first, d, o = (struct.unpack_from(">H", cmap, p + 2 * s)[0] for p in (start, delta, offset))
                if c < first:
                    break
                g = struct.unpack_from(">H", cmap, offset + 2 * s + o + 2 * (c - first))[0] if o else c
                return (g + d) % 65536 if g else 0
    sys.exit(f"the font has no U+{c:04X}")


long = struct.unpack_from(">h", table["head"], 50)[0]
loca = struct.unpack(f">{len(table['loca']) // (4 if long else 2)}{'L' if long else 'H'}", table["loca"])
outline = lambda g: table["glyf"][loca[g] * (1 if long else 2) : loca[g + 1] * (1 if long else 2)]


def parts(data):  # of a glyph made of others: where their numbers stand
    if len(data) < 10 or struct.unpack_from(">h", data)[0] >= 0:
        return
    at, more = 10, True
    while more:
        flags = struct.unpack_from(">H", data, at)[0]
        yield at + 2
        at += 4 + (4 if flags & 1 else 2) + (2 if flags & 8 else 4 if flags & 0x40 else 8 if flags & 0x80 else 0)
        more = flags & 0x20


old = [0] + [glyph_of(c) for c in CHARS]  # in the order of their characters, the parts of others behind them
for g in old:
    for at in parts(outline(g)):
        part = struct.unpack_from(">H", outline(g), at)[0]
        if part not in old:
            old.append(part)

glyf, where, metrics = b"", [0], b""
wide = struct.unpack_from(">H", table["hhea"], 34)[0]
for g in old:
    data = bytearray(outline(g))
    for at in list(parts(data)):
        struct.pack_into(">H", data, at, old.index(struct.unpack_from(">H", data, at)[0]))
    glyf += bytes(data) + b"\0" * (-len(data) % 4)
    where.append(len(glyf))
    metrics += table["hmtx"][4 * g : 4 * g + 4] if g < wide else table["hmtx"][4 * wide - 4 : 4 * wide - 2] + table["hmtx"][4 * wide + 2 * (g - wide) :][:2]

runs = []  # of characters that follow each other
for k, c in enumerate(CHARS):
    if runs and runs[-1][1] == c - 1:
        runs[-1][1] = c
    else:
        runs.append([c, c, k + 1 - c])
runs.append([0xFFFF, 0xFFFF, 1])
n = len(runs)
near = 1 << (n.bit_length() - 1)
column = lambda values: struct.pack(f">{n}H", *(v % 65536 for v in values))
cmap = struct.pack(">HHHHLHHHHHHH", 0, 1, 3, 1, 12, 4, 16 + 8 * n, 0, 2 * n, 2 * near, near.bit_length() - 1, 2 * (n - near))
cmap += column(r[1] for r in runs) + b"\0\0" + column(r[0] for r in runs) + column(r[2] for r in runs) + column(0 for _ in runs)

texts = {
    0: "Copyright (c) 2019 - Present, Microsoft Corporation, with Reserved Font Name Cascadia Code.",
    1: "grove",
    2: "Regular",
    3: "grove-Regular",
    4: "grove",
    5: "Version 1.0",
    6: "grove-Regular",
    10: "Cascadia Mono Regular, reduced to the characters that grove draws",
    13: "This Font Software is licensed under the SIL Open Font License, Version 1.1.",
    14: "https://openfontlicense.org",
}
name, words = struct.pack(">HHH", 0, len(texts), 6 + 12 * len(texts)), b""
for i, t in texts.items():
    name += struct.pack(">6H", 3, 1, 0x409, i, 2 * len(t), len(words))
    words += t.encode("utf-16-be")

head = bytearray(table["head"])
struct.pack_into(">L", head, 8, 0)
struct.pack_into(">h", head, 50, 1)
out = {k: table[k] for k in ("OS/2", "cvt ", "fpgm", "prep", "gasp") if k in table}
out |= {"head": bytes(head), "hhea": table["hhea"][:34] + struct.pack(">H", len(old)), "maxp": table["maxp"][:4] + struct.pack(">H", len(old)) + table["maxp"][6:]}
out |= {"hmtx": metrics, "loca": struct.pack(f">{len(where)}L", *where), "glyf": glyf, "cmap": cmap, "name": name + words}
out["post"] = struct.pack(">L", 0x30000) + table["post"][4:16] + bytes(16)


def total(data):
    data += b"\0" * (-len(data) % 4)
    return sum(struct.unpack(f">{len(data) // 4}L", data)) % 2**32


k = len(out)
near = 1 << (k.bit_length() - 1)
start, body, at = struct.pack(">LHHHH", 0x10000, k, 16 * near, near.bit_length() - 1, 16 * (k - near)), b"", 12 + 16 * k
for tag, data in sorted(out.items()):
    if tag == "head":
        head_at = at + len(body)
    start += struct.pack(">4sLLL", tag.encode(), total(data), at + len(body), len(data))
    body += data + b"\0" * (-len(data) % 4)
font = bytearray(start + body)
struct.pack_into(">L", font, head_at + 8, (0xB1B0AFBA - total(bytes(font))) % 2**32)
open(sys.argv[2], "wb").write(font)
print(f"{len(CHARS)} characters, {len(old)} glyphs, {len(font)} bytes:", {t: len(d) for t, d in sorted(out.items())})
