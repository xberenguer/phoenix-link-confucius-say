#!/usr/bin/env python3
"""Reproduce the source-derived native Phoenix Link wordmark.

Routine --check needs only stdlib. Regeneration requires zopfli==0.4.3.
Optional --verify-source decodes the archived official AVIF with FFmpeg and
compares the lossless RGB24 crop, avoiding decoder-version drift in normal CI.
"""

import argparse
import hashlib
import importlib.metadata
import json
import math
from pathlib import Path
import re
import struct
import subprocess
import zlib


ROOT = Path(__file__).resolve().parents[1]
SOURCES = ROOT / "tools/sources"
PROVENANCE = SOURCES / "jackpot-brand207-provenance.json"
BANK = ROOT / "firmware/src/jackpot_brand207_data.h"
WIDTH, HEIGHT = 224, 32
SOURCE_WIDTH, SOURCE_HEIGHT = 462, 66
DECODED_BYTES = WIDTH * HEIGHT * 3
NATIVE_SHA256 = "447e418106cbc6f8293011da5987cbdc7f685f4bb03884e44e049e88b7b78f25"
PACKED_SHA256 = "8b6f0bd03bd3c2cf81c2c6227fb165efa45466c1659a10aab32d4f0be4a14d11"
ORIGINAL_SHA256 = "65f7980a1abc9db936510bb7116c0ac9fc79a3109c0ab0c0b4e8d647167525ac"
CROP_SHA256 = "c5121536ce338fe33a05a00dfad5e8a7ac643270051a76b19e932299072249f2"


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def checksum(data):
    value = 2166136261
    for byte in data:
        value = ((value ^ byte) * 16777619) & 0xFFFFFFFF
    return value


def inflate(packed, expected):
    decoder = zlib.decompressobj()
    raw = decoder.decompress(packed, expected + 1)
    if len(raw) != expected or not decoder.eof or decoder.unused_data or decoder.unconsumed_tail:
        raise ValueError("Invalid compressed length, trailing bytes or decoded bounds")
    return raw


def source_crop(verify_original=False):
    meta = json.loads(PROVENANCE.read_text())
    if meta["decoded_source_dimensions"] != [1000, 1000] or meta["crop_xyxy"] != [278, 217, 740, 283]:
        raise ValueError("Official source crop geometry changed")
    original = (ROOT / meta["original_file"]).read_bytes()
    if sha256(original) != ORIGINAL_SHA256 or meta["original_sha256"] != ORIGINAL_SHA256:
        raise ValueError("Official source AVIF changed")
    packed = (ROOT / meta["crop_file"]).read_bytes()
    if sha256(packed) != meta["crop_packed_sha256"]:
        raise ValueError("Archived source crop changed")
    raw = inflate(packed, SOURCE_WIDTH * SOURCE_HEIGHT * 3)
    if sha256(raw) != CROP_SHA256 or meta["crop_decoded_sha256"] != CROP_SHA256:
        raise ValueError("Decoded source crop changed")
    if verify_original:
        ppm = subprocess.check_output([
            "ffmpeg", "-v", "error", "-i", str(ROOT / meta["original_file"]),
            "-frames:v", "1", "-pix_fmt", "rgb24", "-f", "image2pipe", "-vcodec", "ppm", "-",
        ])
        magic, dimensions, maximum, pixels = ppm.split(b"\n", 3)
        if (magic, dimensions, maximum) != (b"P6", b"1000 1000", b"255"):
            raise ValueError("Unexpected official-image decode")
        x0, y0, x1, y1 = meta["crop_xyxy"]
        actual = b"".join(pixels[(y * 1000 + x0) * 3 : (y * 1000 + x1) * 3] for y in range(y0, y1))
        if actual != raw:
            raise ValueError("FFmpeg source crop differs from archived RGB24 pixels")
    return raw


def native_pixels(source):
    if len(source) != SOURCE_WIDTH * SOURCE_HEIGHT * 3:
        raise ValueError("Unexpected source dimensions")
    mask = []
    for at in range(0, len(source), 3):
        r, g, b = source[at : at + 3]
        opacity = 255 if r >= 45 and g >= 10 and r >= g * .8 and r > b * 1.7 and g >= b * .85 else 0
        mask.append((r, g, b, opacity))
    colors, alphas = [], []
    for y in range(HEIGHT):
        y0, y1 = y * SOURCE_HEIGHT / HEIGHT, (y + 1) * SOURCE_HEIGHT / HEIGHT
        for x in range(WIDTH):
            x0, x1 = x * SOURCE_WIDTH / WIDTH, (x + 1) * SOURCE_WIDTH / WIDTH
            area = (x1 - x0) * (y1 - y0)
            a = rr = gg = bb = 0.0
            for sy in range(math.floor(y0), math.ceil(y1)):
                wy = max(0, min(sy + 1, y1) - max(sy, y0))
                for sx in range(math.floor(x0), math.ceil(x1)):
                    weight = wy * max(0, min(sx + 1, x1) - max(sx, x0))
                    r, g, b, opacity = mask[sy * SOURCE_WIDTH + sx]
                    weight *= opacity / 255
                    a += weight
                    rr += r * weight
                    gg += g * weight
                    bb += b * weight
            opacity = round(a / area * 255)
            color = 0
            if a and opacity:
                r, g, b = round(rr / a), round(gg / a), round(bb / a)
                color = (r * 31 // 255) << 11 | (g * 63 // 255) << 5 | b * 31 // 255
            colors.append(color)
            alphas.append(opacity)
    raw = b"".join(struct.pack("<H", c) for c in colors) + bytes(alphas)
    if sha256(raw) != NATIVE_SHA256:
        raise ValueError("Native wordmark differs from approved pixels")
    return raw


def scalar(text, name):
    match = re.search(r"\b" + re.escape(name) + r"\s*=\s*(\d+)u?\b", text)
    if not match:
        raise ValueError(f"Missing literal scalar: {name}")
    return int(match.group(1))


def decode_bank(text):
    if (scalar(text, "width"), scalar(text, "height"), scalar(text, "decodedBytes")) != (WIDTH, HEIGHT, DECODED_BYTES):
        raise ValueError("Incorrect native dimensions")
    match = re.search(r"compressed\[\]\s*=\s*\{(.*?)\};", text, re.S)
    if not match:
        raise ValueError("Missing compressed literal array")
    values = [v.strip() for v in match.group(1).split(",") if v.strip()]
    if any(not re.fullmatch(r"\d+", v) for v in values):
        raise ValueError("Nonliteral compressed byte")
    packed = bytes(int(v) for v in values)
    raw = inflate(packed, DECODED_BYTES)
    if checksum(raw) != scalar(text, "decodedFNV") or sha256(raw) != NATIVE_SHA256:
        raise ValueError("Wordmark checksum or approved-pixel mismatch")
    return raw, packed


def header(raw, packed):
    lines = [
        "#pragma once", "#include <cstdint>",
        "// Generated by tools/generate_jackpot_brand.py from the pinned official wordmark.",
        "// Zopfli0.4.3 /15iterations; planar RGB565LE followed by alpha8.",
        "namespace jackpot_brand207_data {",
        f"constexpr unsigned width={WIDTH},height={HEIGHT},decodedBytes={len(raw)};",
        f"constexpr uint32_t decodedFNV={checksum(raw)}u;",
        "alignas(4) inline constexpr uint8_t compressed[]={",
    ]
    lines.extend(
        ",".join(str(b) for b in packed[offset : offset + 128]) + ","
        for offset in range(0, len(packed), 128)
    )
    return "\n".join(lines + ["};", "}", ""])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--verify-source", action="store_true")
    args = parser.parse_args()
    raw = native_pixels(source_crop(args.verify_source))
    if args.check:
        text = BANK.read_text()
        decoded, packed = decode_bank(text)
        if decoded != raw or sha256(packed) != PACKED_SHA256 or header(raw, packed) != text:
            parser.exit(1, "Wordmark bank differs from the approved reproducible material\n")
    else:
        if importlib.metadata.version("zopfli") != "0.4.3":
            parser.exit(1, "Regeneration requires zopfli==0.4.3\n")
        import zopfli.zlib
        packed = zopfli.zlib.compress(raw, numiterations=15, blocksplitting=True, blocksplittingmax=15)
        if sha256(packed) != PACKED_SHA256:
            parser.exit(1, "Packed output differs from the approved Zopfli stream\n")
        BANK.write_text(header(raw, packed))
    print(f"PASS {WIDTH}x{HEIGHT}; {len(raw)} decoded/{len(packed)} packed bytes; native/source hashes exact")


if __name__ == "__main__":
    main()
