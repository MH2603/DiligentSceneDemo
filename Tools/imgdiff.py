#!/usr/bin/env python3
"""Compare two PNG screenshots. Standard library only (no PIL/numpy).

    python3 Tools/imgdiff.py a.png b.png [--region x0,y0,x1,y1] [--max-mean 1.0] [--out diff.png]

Prints mean absolute difference per channel (0..255 scale), the share of pixels
differing by more than 8/255, and the bounding box of those pixels. Exit code 1
if --max-mean is given and exceeded, 2 if the images can't be compared.
--out writes an amplified (x8) grayscale difference image.
"""
import argparse
import struct
import sys
import zlib


def read_png(path):
    with open(path, "rb") as f:
        data = f.read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError(f"{path}: not a PNG")
    pos, idat, w = 8, [], None
    while pos < len(data):
        length, ctype = struct.unpack(">I4s", data[pos:pos + 8])
        chunk = data[pos + 8:pos + 8 + length]
        pos += 12 + length
        if ctype == b"IHDR":
            w, h, depth, color, _, _, interlace = struct.unpack(">IIBBBBB", chunk)
            if depth != 8 or color not in (2, 6) or interlace:
                raise ValueError(f"{path}: only 8-bit RGB/RGBA non-interlaced PNGs supported")
            bpp = 3 if color == 2 else 4
        elif ctype == b"IDAT":
            idat.append(chunk)
        elif ctype == b"IEND":
            break
    raw = zlib.decompress(b"".join(idat))
    stride = w * bpp
    out = bytearray(h * stride)
    prev = bytearray(stride)
    i = 0
    for y in range(h):
        ftype = raw[i]
        line = bytearray(raw[i + 1:i + 1 + stride])
        i += 1 + stride
        if ftype == 1:
            for x in range(bpp, stride):
                line[x] = (line[x] + line[x - bpp]) & 255
        elif ftype == 2:
            for x in range(stride):
                line[x] = (line[x] + prev[x]) & 255
        elif ftype == 3:
            for x in range(stride):
                left = line[x - bpp] if x >= bpp else 0
                line[x] = (line[x] + ((left + prev[x]) >> 1)) & 255
        elif ftype == 4:
            for x in range(stride):
                a = line[x - bpp] if x >= bpp else 0
                b = prev[x]
                c = prev[x - bpp] if x >= bpp else 0
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pred = a if pa <= pb and pa <= pc else (b if pb <= pc else c)
                line[x] = (line[x] + pred) & 255
        out[y * stride:(y + 1) * stride] = line
        prev = line
    return w, h, bpp, out


def write_gray_png(path, w, h, pixels):
    raw = b"".join(b"\x00" + bytes(pixels[y * w:(y + 1) * w]) for y in range(h))
    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 0, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("a")
    ap.add_argument("b")
    ap.add_argument("--region", help="x0,y0,x1,y1 (exclusive) to compare only part of the image")
    ap.add_argument("--max-mean", type=float, help="fail if mean abs diff exceeds this")
    ap.add_argument("--out", help="write amplified difference image")
    args = ap.parse_args()

    try:
        wa, ha, ba, pa = read_png(args.a)
        wb, hb, bb, pb = read_png(args.b)
    except (OSError, ValueError, zlib.error) as e:
        print(e)
        return 2
    if (wa, ha) != (wb, hb):
        print(f"size mismatch: {wa}x{ha} vs {wb}x{hb}")
        return 2

    x0, y0, x1, y1 = 0, 0, wa, ha
    if args.region:
        x0, y0, x1, y1 = (int(v) for v in args.region.split(","))

    total = [0, 0, 0]
    count = changed = 0
    bx0, by0, bx1, by1 = x1, y1, -1, -1
    diff_img = bytearray(wa * ha) if args.out else None
    for y in range(y0, y1):
        ra, rb = y * wa * ba, y * wb * bb
        for x in range(x0, x1):
            ia, ib = ra + x * ba, rb + x * bb
            d = [abs(pa[ia + c] - pb[ib + c]) for c in range(3)]
            for c in range(3):
                total[c] += d[c]
            m = max(d)
            if m > 8:
                changed += 1
                bx0, by0, bx1, by1 = min(bx0, x), min(by0, y), max(bx1, x), max(by1, y)
            if diff_img is not None:
                diff_img[y * wa + x] = min(255, m * 8)
            count += 1

    mean = [t / count for t in total]
    overall = sum(mean) / 3
    print(f"mean abs diff: {overall:.3f}/255  (R {mean[0]:.3f} G {mean[1]:.3f} B {mean[2]:.3f})")
    print(f"pixels > 8/255: {changed} ({100.0 * changed / count:.3f}%)"
          + (f"  bbox x[{bx0},{bx1}] y[{by0},{by1}]" if changed else ""))
    if diff_img is not None:
        write_gray_png(args.out, wa, ha, diff_img)
    if args.max_mean is not None and overall > args.max_mean:
        print(f"FAIL: mean {overall:.3f} > {args.max_mean}")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
