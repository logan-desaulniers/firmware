#!/usr/bin/env python3
"""Bake low-poly elevation contour map tiles into InkHUD's MapTile.h.

Each --region is "south,west,north,east:zmin-zmax:interval_m". interval 0 draws the coastline only.
Example (Mid-Atlantic detail plus a coarse east coast):

  bin/inkhud-contour-tiles.py \\
      --region 36.5,-81.5,42,-73.8:8-9:200 \\
      --region 25,-82,47,-66:5-7:500

Elevation comes from the public Terrarium tiles (s3.amazonaws.com/elevation-tiles-prod), cached
under --cache. Requires: pip install numpy pillow scikit-image lz4
"""

import argparse
import io
import math
import os
import sys
import urllib.request

import lz4.block
import numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import gaussian_filter
from skimage.measure import approximate_polygon, find_contours

TILE = 256
KIND_LZ4, KIND_WHITE, KIND_BLACK = 0, 1, 2
TERRARIUM_URL = "https://s3.amazonaws.com/elevation-tiles-prod/terrarium/{z}/{x}/{y}.png"
DEFAULT_OUT = os.path.join(
    os.path.dirname(os.path.abspath(__file__)), "..", "src/graphics/niche/InkHUD/Applets/Bases/Map/MapTile.h"
)


def lon_to_tx(lon, z):
    return (lon + 180.0) / 360.0 * (1 << z)


def lat_to_ty(lat, z):
    r = math.radians(lat)
    return (1.0 - math.log(math.tan(r) + 1.0 / math.cos(r)) / math.pi) / 2.0 * (1 << z)


def parse_region(text):
    try:
        box, zooms, interval = text.split(":")
        south, west, north, east = (float(v) for v in box.split(","))
        zmin, zmax = (int(v) for v in zooms.split("-")) if "-" in zooms else (int(zooms), int(zooms))
        return dict(south=south, west=west, north=north, east=east, zooms=range(zmin, zmax + 1), interval=float(interval))
    except ValueError:
        raise argparse.ArgumentTypeError("region must look like south,west,north,east:zmin-zmax:interval")


def fetch_dem(z, x, y, cache):
    n = 1 << z
    if y < 0 or y >= n:
        return np.full((TILE, TILE), -100.0, dtype=np.float32)
    x %= n
    path = os.path.join(cache, str(z), str(x), "%d.png" % y)
    if not os.path.exists(path):
        os.makedirs(os.path.dirname(path), exist_ok=True)
        req = urllib.request.Request(TERRARIUM_URL.format(z=z, x=x, y=y), headers={"User-Agent": "inkhud-contour-tiles"})
        with urllib.request.urlopen(req, timeout=60) as r:
            data = r.read()
        with open(path, "wb") as f:
            f.write(data)
    rgb = np.asarray(Image.open(path).convert("RGB"), dtype=np.float32)
    return rgb[:, :, 0] * 256.0 + rgb[:, :, 1] + rgb[:, :, 2] / 256.0 - 32768.0


def render_zoom(region, z, args):
    """Render one zoom of a region; returns {(tx, ty): bool array [y][x], True = ink}."""
    tx0 = int(math.floor(lon_to_tx(region["west"], z)))
    tx1 = int(math.floor(lon_to_tx(region["east"], z)))
    ty0 = int(math.floor(lat_to_ty(region["north"], z)))
    ty1 = int(math.floor(lat_to_ty(region["south"], z)))

    # One tile of margin all round, so contours run cleanly across tile edges
    cols, rows = tx1 - tx0 + 3, ty1 - ty0 + 3
    dem = np.zeros((rows * TILE, cols * TILE), dtype=np.float32)
    for j in range(rows):
        for i in range(cols):
            dem[j * TILE : (j + 1) * TILE, i * TILE : (i + 1) * TILE] = fetch_dem(z, tx0 - 1 + i, ty0 - 1 + j, args.cache)
        print("  z%d: elevation row %d/%d" % (z, j + 1, rows), end="\r", file=sys.stderr)
    print(file=sys.stderr)

    dem = gaussian_filter(dem, sigma=args.smooth)
    canvas = Image.new("1", (cols * TILE, rows * TILE), 0)
    draw = ImageDraw.Draw(canvas)

    def draw_level(level, width):
        for contour in find_contours(dem, level):
            if len(contour) < args.min_points:
                continue
            simplified = approximate_polygon(contour, tolerance=args.facet)
            if len(simplified) < 2:
                continue
            draw.line([(float(c), float(r)) for r, c in simplified], fill=1, width=width)

    draw_level(0.5, args.coast_width)  # Coastline and tidal water
    if region["interval"] > 0:
        top = float(dem.max())
        level = region["interval"]
        while level < top:
            draw_level(level, 1)
            level += region["interval"]

    pixels = np.asarray(canvas, dtype=bool)
    tiles = {}
    for ty in range(ty0, ty1 + 1):
        for tx in range(tx0, tx1 + 1):
            r = (ty - ty0 + 1) * TILE
            c = (tx - tx0 + 1) * TILE
            tiles[(tx % (1 << z), ty)] = pixels[r : r + TILE, c : c + TILE]
    return tiles


def pack_tile(ink):
    """Column-major 1-bit layout MapApplet expects: byte (x/8)*256 + y, bit x%8."""
    packed = np.packbits(ink.reshape(TILE, TILE // 8, 8), axis=2, bitorder="little").reshape(TILE, TILE // 8)
    return packed.T.copy().tobytes()


def encode(ink):
    if not ink.any():
        return KIND_WHITE, b""
    if ink.all():
        return KIND_BLACK, b""
    return KIND_LZ4, lz4.block.compress(pack_tile(ink), mode="high_compression", compression=12, store_size=False)


def c_array(ctype, name, values, per_line=16, fmt="%d"):
    if not values:
        return "static const %s %s[] = {};\n" % (ctype, name)
    lines = []
    for i in range(0, len(values), per_line):
        lines.append("    " + ", ".join(fmt % v for v in values[i : i + per_line]) + ",")
    return "static const %s %s[] = {\n%s\n};\n" % (ctype, name, "\n".join(lines))


def write_header(entries, path, command):
    entries.sort(key=lambda e: (e["z"], e["tx"], e["ty"]))
    data = bytearray()
    offsets, sizes = [], []
    for e in entries:
        offsets.append(len(data))
        sizes.append(len(e["blob"]))
        data += e["blob"]

    with open(path, "w") as f:
        f.write("// Generated by bin/inkhud-contour-tiles.py\n// %s\n" % command)
        f.write("#pragma once\n#include <stdint.h>\n\n")
        f.write("static const uint8_t map_tile_layout = 0;\n")
        f.write("static const uint8_t map_tile_grid_cols = 0;\n")
        f.write("static const uint8_t map_tile_grid_rows = 0;\n")
        f.write("static const uint8_t map_tile_block_count = 0;\n")
        f.write("static const uint16_t map_tile_count = %d;\n" % len(entries))
        f.write(c_array("uint8_t", "map_tile_zooms", [e["z"] for e in entries]))
        f.write(c_array("uint16_t", "map_tile_tx", [e["tx"] for e in entries]))
        f.write(c_array("uint16_t", "map_tile_ty", [e["ty"] for e in entries]))
        f.write("static const uint8_t map_tile_block_zooms[] = {};\n")
        f.write("static const uint16_t map_tile_block_tx[] = {};\n")
        f.write("static const uint16_t map_tile_block_ty[] = {};\n")
        f.write(c_array("uint8_t", "map_tile_kinds", [e["kind"] for e in entries]))
        f.write(c_array("uint16_t", "map_tile_sizes", sizes))
        f.write(c_array("uint32_t", "map_tile_offsets", offsets))
        f.write(c_array("uint8_t", "map_tile_data", list(data), per_line=20, fmt="0x%02x"))
    return len(data)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--region", type=parse_region, action="append", required=True)
    p.add_argument("--out", default=DEFAULT_OUT)
    p.add_argument("--cache", default=os.path.expanduser("~/.cache/inkhud-terrarium"))
    p.add_argument("--smooth", type=float, default=3.0, help="DEM blur in pixels; more = rounder, fewer wiggles")
    p.add_argument("--facet", type=float, default=2.5, help="polygon simplification in pixels; more = more low-poly")
    p.add_argument("--min-points", type=int, default=40, help="drop contour scraps shorter than this")
    p.add_argument("--coast-width", type=int, default=2)
    p.add_argument("--preview", help="directory to save each tile as a PNG for checking")
    args = p.parse_args()

    tiles = {}
    for region in args.region:
        for z in region["zooms"]:
            for key, ink in render_zoom(region, z, args).items():
                tiles[(z,) + key] = ink  # Later regions win where they overlap

    entries = []
    per_zoom = {}
    for (z, tx, ty), ink in tiles.items():
        kind, blob = encode(ink)
        entries.append(dict(z=z, tx=tx, ty=ty, kind=kind, blob=blob))
        stats = per_zoom.setdefault(z, [0, 0])
        stats[0] += 1
        stats[1] += len(blob)
        if args.preview:
            os.makedirs(args.preview, exist_ok=True)
            Image.fromarray(np.where(ink, 0, 255).astype(np.uint8)).save(
                os.path.join(args.preview, "z%d_%d_%d.png" % (z, tx, ty))
            )

    regions = " ".join(
        "--region %g,%g,%g,%g:%d-%d:%g"
        % (r["south"], r["west"], r["north"], r["east"], r["zooms"][0], r["zooms"][-1], r["interval"])
        for r in args.region
    )
    command = "bin/inkhud-contour-tiles.py %s --smooth %g --facet %g --min-points %d --coast-width %d" % (
        regions,
        args.smooth,
        args.facet,
        args.min_points,
        args.coast_width,
    )
    total = write_header(entries, args.out, command)
    for z in sorted(per_zoom):
        print("z%-2d %4d tiles %8d bytes" % (z, per_zoom[z][0], per_zoom[z][1]))
    overhead = len(entries) * 12
    print("total %d tiles, %d bytes of tile data + about %d bytes of index" % (len(entries), total, overhead))
    print("Wrote %s" % os.path.normpath(args.out))


if __name__ == "__main__":
    main()
