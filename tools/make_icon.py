#!/usr/bin/env python3
"""Generates sce_sys/icon0.png (512x512) with only the standard library."""
import os
import struct
import zlib

SIZE = 512
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "sce_sys", "icon0.png")

BG = (16, 19, 30)
CARD = (30, 36, 56)
GREEN = (86, 220, 128)
DIM = (70, 80, 110)
WHITE = (235, 240, 250)

def blend(dst, src, alpha):
    return tuple((dst[i] * (255 - alpha) + src[i] * alpha) // 255 for i in range(3))

def main():
    px = [[BG for _ in range(SIZE)] for _ in range(SIZE)]

    def rect(x0, y0, x1, y1, color):
        for y in range(max(0, y0), min(SIZE, y1)):
            for x in range(max(0, x0), min(SIZE, x1)):
                px[y][x] = color

    def rrect(x0, y0, x1, y1, r, color):
        for y in range(max(0, y0), min(SIZE, y1)):
            for x in range(max(0, x0), min(SIZE, x1)):
                cx = min(max(x, x0 + r), x1 - r - 1)
                cy = min(max(y, y0 + r), y1 - r - 1)
                dx = x - cx
                dy = y - cy
                if dx * dx + dy * dy <= r * r:
                    px[y][x] = color

    # Soft border
    rrect(28, 28, SIZE - 28, SIZE - 28, 72, CARD)
    rrect(44, 44, SIZE - 44, SIZE - 44, 60, BG)

    # Header bar
    rrect(84, 96, SIZE - 84, 116, 10, GREEN)

    # Three "menu" rows, first one selected
    rows = [
        (160, 208, GREEN),
        (232, 280, DIM),
        (304, 352, DIM),
    ]
    for y0, y1, col in rows:
        rrect(84, y0, SIZE - 84, y1, 18, CARD)
        rrect(84, y0, 100, y1, 8, col)
        rrect(124, y0 + 14, 330, y1 - 14, 8, col)

    # Footer dots
    for i in range(3):
        cx = 220 + i * 36
        cy = 410
        for y in range(cy - 10, cy + 10):
            for x in range(cx - 10, cx + 10):
                if (x - cx) ** 2 + (y - cy) ** 2 <= 100:
                    px[y][x] = WHITE if i == 0 else DIM

    raw = bytearray()
    for y in range(SIZE):
        raw.append(0)
        for x in range(SIZE):
            r, g, b = px[y][x]
            raw.extend((r, g, b, 255))

    def chunk(tag, data):
        c = struct.pack(">I", len(data)) + tag + data
        c += struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
        return c

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", SIZE, SIZE, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 9))
    png += chunk(b"IEND", b"")

    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "wb") as f:
        f.write(png)
    print("Wrote %s (%d bytes)" % (OUT, len(png)))

if __name__ == "__main__":
    main()
