"""Dessine l'icône d'OpenWizz : un W dont le dernier trait part en flèche.

À relancer seulement pour changer le dessin : python assets/icone.py
"""
import math, pathlib, struct, zlib

HERE = pathlib.Path(__file__).parent
TOP, BOTTOM = (0x1F, 0x5A, 0x68), (0x0E, 0x28, 0x31)
WHITE, ORANGE = (0xF4, 0xFA, 0xFA), (0xF6, 0x7C, 0x52)
W = [(0.19, 0.33), (0.345, 0.70), (0.49, 0.42), (0.625, 0.70)]
TIP, WINGS = (0.80, 0.265), [(0.625, 0.315), (0.862, 0.445)]


def segment(x, y, a, b):
    dx, dy = b[0] - a[0], b[1] - a[1]
    t = max(0, min(1, ((x - a[0]) * dx + (y - a[1]) * dy) / (dx * dx + dy * dy)))
    return math.hypot(x - a[0] - t * dx, y - a[1] - t * dy)


def box(x, y, r):
    dx, dy = max(abs(x - 0.5) - 0.5 + r, 0), max(abs(y - 0.5) - 0.5 + r, 0)
    return math.hypot(dx, dy) - r


def draw(n):
    # Trait un peu plus gras en petit, pour rester lisible dans la barre des tâches.
    half = 0.052 if n >= 48 else 0.062
    rows = []
    for j in range(n):
        row = []
        for i in range(n):
            x, y = (i + 0.5) / n, (j + 0.5) / n
            cover = lambda d: max(0, min(1, 0.5 - d * n))
            color = [a + (b - a) * y for a, b in zip(TOP, BOTTOM)]
            white = min(segment(x, y, a, b) for a, b in zip(W, W[1:])) - half
            arrow = min(segment(x, y, W[-1], TIP), *(segment(x, y, TIP, w) for w in WINGS)) - half
            for shape, ink in ((white, WHITE), (arrow, ORANGE)):
                k = cover(shape)
                color = [c + (v - c) * k for c, v in zip(color, ink)]
            row.append((*(round(c) for c in color), round(255 * cover(box(x, y, 0.225)))))
        rows.append(row)
    return rows


def png(rows):
    n = len(rows)
    chunk = lambda kind, data: struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    raw = b"".join(b"\0" + b"".join(bytes(p) for p in row) for row in rows)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", n, n, 8, 6, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")


def bitmap(rows):
    n = len(rows)
    pixels = b"".join(bytes((b, g, r, a)) for row in reversed(rows) for r, g, b, a in row)
    mask = bytes((n + 31) // 32 * 4 * n)
    return struct.pack("<IiiHHIIiiII", 40, n, 2 * n, 1, 32, 0, len(pixels) + len(mask), 0, 0, 0, 0) + pixels + mask


sizes = [16, 20, 24, 32, 40, 48, 64, 256]
images = [png(draw(n)) if n == 256 else bitmap(draw(n)) for n in sizes]
at, table = 6 + 16 * len(sizes), b""
for n, data in zip(sizes, images):
    table += struct.pack("<BBBBHHII", n % 256, n % 256, 0, 0, 1, 32, len(data), at)
    at += len(data)
(HERE / "openwizz.ico").write_bytes(struct.pack("<HHH", 0, 1, len(sizes)) + table + b"".join(images))
(HERE / "openwizz.png").write_bytes(png(draw(64)))
