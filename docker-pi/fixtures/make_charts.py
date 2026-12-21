#!/usr/bin/env python3
"""Write small raster MBTiles test charts, so the chart bar has a stack.

Usage: make_charts.py <out-dir>

Three nested charts around the "Harbour run" fixture route (off West
Africa): an overview, a coastal and an approach chart. Each tile is a flat
tint with a darker border, so the active chart is easy to spot.
"""
import math
import os
import sqlite3
import struct
import sys
import zlib

CHARTS = [
    # name, (min lon, min lat, max lon, max lat), min zoom, max zoom, RGB
    ("Overview", (-20.0, -15.0, 10.0, 10.0), 2, 5, (214, 226, 240)),
    ("Coastal", (-10.0, -5.0, 3.0, 1.0), 6, 7, (222, 236, 214)),
    ("Approach", (-6.0, -2.0, -4.0, 0.0), 8, 9, (244, 232, 210)),
]


def png(rgb):
    w = h = 256
    dark = tuple(int(c * 0.8) for c in rgb)
    rows = []
    for y in range(h):
        row = bytearray([0])
        for x in range(w):
            edge = x < 2 or y < 2
            row += bytes(dark if edge else rgb)
        rows.append(bytes(row))
    raw = b"".join(rows)

    def chunk(tag, data):
        c = struct.pack(">I", len(data)) + tag + data
        return c + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) +
            chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def tile_xy(lon, lat, z):
    n = 2 ** z
    x = int((lon + 180.0) / 360.0 * n)
    r = math.radians(lat)
    y = int((1.0 - math.asinh(math.tan(r)) / math.pi) / 2.0 * n)
    return min(max(x, 0), n - 1), min(max(y, 0), n - 1)


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    for name, (w, s, e, n), z0, z1, rgb in CHARTS:
        path = os.path.join(out, name.lower() + ".mbtiles")
        if os.path.exists(path):
            os.remove(path)
        db = sqlite3.connect(path)
        db.execute("CREATE TABLE metadata (name TEXT, value TEXT)")
        db.execute("CREATE TABLE tiles (zoom_level INTEGER, tile_column "
                   "INTEGER, tile_row INTEGER, tile_data BLOB)")
        meta = {"name": name, "format": "png", "type": "baselayer",
                "version": "1", "description": name + " test chart",
                "bounds": "%g,%g,%g,%g" % (w, s, e, n),
                "minzoom": str(z0), "maxzoom": str(z1)}
        db.executemany("INSERT INTO metadata VALUES (?, ?)", meta.items())
        data = png(rgb)
        for z in range(z0, z1 + 1):
            x0, y0 = tile_xy(w, n, z)
            x1, y1 = tile_xy(e, s, z)
            for x in range(x0, x1 + 1):
                for y in range(y0, y1 + 1):
                    tms_y = 2 ** z - 1 - y  # MBTiles rows count from south
                    db.execute("INSERT INTO tiles VALUES (?, ?, ?, ?)",
                               (z, x, tms_y, data))
        db.commit()
        db.close()


if __name__ == "__main__":
    main()
