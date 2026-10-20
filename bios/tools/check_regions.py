#!/usr/bin/env python3
"""
check_regions.py - verify V32BIOS's region table against the BIOS texture

Reads the DEFINE_REGION lines of src/regions.cpp (and the font matrix call), the
region numbers of inc/defines.hpp, and the pixels of assets/BiosTexture.png, and
checks that

  1. every region lies inside the texture;
  2. every picture region sits exactly inside a magenta frame: the pixels just
     outside its four sides are magenta (255,0,255);
  3. no region (other than the two divider rules, which ARE frame pieces) contains
     a magenta pixel;
  4. every opaque pixel of the texture that is not a magenta frame pixel belongs to
     at least one region, i.e. no part of the texture is left undefined;
  5. no two regions share a number.

Exit status 0 when everything holds. Needs Pillow and numpy.

usage: tools/check_regions.py [--png assets/BiosTexture.png] [--src src/regions.cpp]
                              [--defs inc/defines.hpp] [--map]
  --map  also write regions.png, the texture with every region outlined and numbered
"""
import argparse, re, sys
import numpy as np
from PIL import Image, ImageDraw

MAGENTA = (255, 0, 255)


def parse(args):
    defs = {}
    for line in open(args.defs):
        m = re.match(r'#define\s+(\w+)\s+(\d+)\b', line)
        if m:
            defs[m.group(1)] = int(m.group(2))
    regions = []     # (name, id, x0, y0, x1, y1)
    font = None
    src = open(args.src).read()
    for m in re.finditer(r'^\s*DEFINE_REGION\s*\(\s*(\w+)\s*,\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*\)', src, re.M):
        name = m.group(1)
        if name not in defs:
            sys.exit("check_regions: %s is not defined in %s" % (name, args.defs))
        regions.append((name, defs[name]) + tuple(int(m.group(i)) for i in range(2, 6)))
    m = re.search(r'define_region_matrix\s*\(\s*(\w+)\s*,([^)]*)\)', src)
    if not m:
        sys.exit("check_regions: no define_region_matrix call found")
    nums = [int(x) for x in m.group(2).replace(' ', '').split(',')]
    first = defs[m.group(1)]
    minx, miny, maxx, maxy, hx, hy, nx, ny, gap = nums
    if (hx, hy) != (minx, miny):
        sys.exit("check_regions: the font hotspot is not the first cell's top left")
    for r in range(ny):
        for c in range(nx):
            x0 = minx + c * (maxx - minx + 1 + gap)
            y0 = miny + r * (maxy - miny + 1 + gap)
            regions.append(("font[%d]" % (first + r * nx + c), first + r * nx + c,
                            x0, y0, x0 + (maxx - minx), y0 + (maxy - miny)))
    return regions


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--png', default='assets/BiosTexture.png')
    ap.add_argument('--src', default='src/regions.cpp')
    ap.add_argument('--defs', default='inc/defines.hpp')
    ap.add_argument('--map', action='store_true')
    args = ap.parse_args()

    im = np.array(Image.open(args.png).convert('RGBA')).astype(int)
    H, W, _ = im.shape
    opaque = im[:, :, 3] > 0
    mag = (im[:, :, 0] == 255) & (im[:, :, 1] == 0) & (im[:, :, 2] == 255) & opaque
    regions = parse(args)
    bad = 0

    ids = {}
    for name, rid, *_ in regions:
        if rid in ids:
            print("FAIL  number %d used by both %s and %s" % (rid, ids[rid], name)); bad += 1
        ids[rid] = name

    rules = ("region_divider_v", "region_divider_h")
    pixels = ("region_white_pixel", "region_white_square")
    covered = np.zeros((H, W), bool)
    for name, rid, x0, y0, x1, y1 in regions:
        if not (0 <= x0 <= x1 < W and 0 <= y0 <= y1 < H):
            print("FAIL  %s (%d,%d)-(%d,%d) is outside the %dx%d texture" % (name, x0, y0, x1, y1, W, H)); bad += 1
            continue
        covered[y0:y1 + 1, x0:x1 + 1] = True
        if name in rules:
            continue
        if mag[y0:y1 + 1, x0:x1 + 1].any():
            print("FAIL  %s contains magenta frame pixels" % name); bad += 1
        if name.startswith("font[") or name in pixels or name.startswith("region_logo_") and name != "region_logo_letters" and name != "region_logo_line":
            continue
        sides = {
            'top':    mag[y0 - 1, x0:x1 + 1] if y0 > 0 else None,
            'bottom': mag[y1 + 1, x0:x1 + 1] if y1 + 1 < H else None,
            'left':   mag[y0:y1 + 1, x0 - 1] if x0 > 0 else None,
            'right':  mag[y0:y1 + 1, x1 + 1] if x1 + 1 < W else None,
        }
        for side, line in sides.items():
            if line is None or not line.all():
                print("FAIL  %s: its %s side is not against a magenta frame line" % (name, side)); bad += 1

    # the sub-regions of the logo must stay inside the logo, and together cover it
    logo = [r for r in regions if r[0] == "region_logo_letters"][0]
    parts = [r for r in regions if r[0] in ("region_logo_v", "region_logo_ircon", "region_logo_32")]
    for p in parts:
        if not (p[2] >= logo[2] and p[3] >= logo[3] and p[4] <= logo[4] and p[5] <= logo[5]):
            print("FAIL  %s is not inside region_logo_letters" % p[0]); bad += 1
    part_cover = np.zeros((H, W), bool)
    for p in parts:
        part_cover[p[3]:p[5] + 1, p[2]:p[4] + 1] = True
    miss = opaque[logo[3]:logo[5] + 1, logo[2]:logo[4] + 1] & ~part_cover[logo[3]:logo[5] + 1, logo[2]:logo[4] + 1]
    if miss.any():
        print("FAIL  %d logo pixels are in none of V / ircon / 32" % miss.sum()); bad += 1

    # nothing opaque (except the frames) may be left without a region
    stray = opaque & ~mag & ~covered
    if stray.any():
        ys, xs = np.nonzero(stray)
        print("FAIL  %d opaque pixels belong to no region, e.g. (%d,%d) .. (%d,%d)" %
              (stray.sum(), xs.min(), ys.min(), xs.max(), ys.max())); bad += 1

    n_pic = len([r for r in regions if not r[0].startswith("font[")])
    print("%d regions (%d font cells + %d others) checked against %s: %s" %
          (len(regions), len(regions) - n_pic, n_pic, args.png, "OK" if not bad else "%d problem(s)" % bad))

    if args.map:
        img = Image.open(args.png).convert('RGBA')
        bg = Image.new('RGBA', img.size, (24, 24, 64, 255)); bg.alpha_composite(img)
        scale = 2
        bg = bg.resize((W * scale, H * scale), Image.NEAREST)
        d = ImageDraw.Draw(bg)
        for name, rid, x0, y0, x1, y1 in regions:
            if name.startswith("font["):
                continue
            d.rectangle([x0 * scale, y0 * scale, (x1 + 1) * scale - 1, (y1 + 1) * scale - 1], outline=(255, 220, 0))
            d.text((x0 * scale + 3, y0 * scale + 3), "%d" % rid, fill=(255, 255, 255))
        bg.save('regions.png')
        print("wrote regions.png")
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
