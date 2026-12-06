#!/usr/bin/env python3
"""S4ep1-nx (2026-12-04): does the game ship shader microcode, or does it compile HLSL at run time?

Answers the open question in docs/scan.md (NNSTDSHADER/SHADER.AMB). Run it on your own copy of the game:

    python3 tools/scan_s4_shaders.py <game folder or file> [more files...]

It reads each file and reports:
  1. Xenos microcode containers, found by the same signature NFSMW's scanner uses (10 2A 0E 00 for pixel shaders,
     10 2A 0E 01 for vertex shaders), accepted only when the header sizes make sense (docs/shaders.md, NFSMW).
  2. HLSL source text (xvs_/xps_ profiles, main_VS/main_PS, "float4"): a hit means the game compiles shaders itself.

Result: if (1) finds containers and (2) finds nothing, the game ships microcode, and a first-run translation screen
can enumerate every shader. If (2) finds HLSL, the shaders are compiled at run time and only the ones seen in play can
be cached. Read-only; writes nothing.
"""
import os
import re
import struct
import sys

PIXEL_SIG = b"\x10\x2a\x0e\x00"
VERTEX_SIG = b"\x10\x2a\x0e\x01"
HLSL_PATTERNS = [(rb"xvs_\d_\d", "xvs_ profile"), (rb"xps_\d_\d", "xps_ profile"), (rb"main_VS", "main_VS"),
                 (rb"main_PS", "main_PS"), (rb"float4\s+\w+\s*\(", "float4 function")]
MAX_SIZE = 1 << 20  # a shader container is far below 1 MB


def containers_in(data):
    """Yield (offset, kind, virtual_size, physical_size) for each plausible container."""
    for kind, sig in (("pixel", PIXEL_SIG), ("vertex", VERTEX_SIG)):
        start = 0
        while True:
            pos = data.find(sig, start)
            if pos < 0:
                break
            start = pos + 1
            if pos + 24 > len(data):
                continue
            # 2005 container header (NFSMW docs/shaders.md): flags, virtual size, physical size at +4, +8.
            virtual_size, physical_size = struct.unpack_from("<II", data, pos + 4)
            if not (0 < virtual_size <= MAX_SIZE and 0 < physical_size <= MAX_SIZE):
                continue
            yield pos, kind, virtual_size, physical_size


def hlsl_hits(data):
    counts = {}
    for pattern, label in HLSL_PATTERNS:
        n = len(re.findall(pattern, data))
        if n:
            counts[label] = n
    return counts


def scan(path):
    with open(path, "rb") as f:
        data = f.read()
    found = list(containers_in(data))
    pixel = sum(1 for c in found if c[1] == "pixel")
    vertex = sum(1 for c in found if c[1] == "vertex")
    hlsl = hlsl_hits(data)
    print(f"{path}: {len(data)} bytes")
    print(f"  microcode containers: {pixel} pixel, {vertex} vertex")
    print(f"  HLSL text hits: {hlsl if hlsl else 'none'}")
    return pixel + vertex, hlsl


def main(args):
    if not args:
        print(__doc__)
        return 2
    files = []
    for arg in args:
        if os.path.isdir(arg):
            for root, _dirs, names in os.walk(arg):
                files += [os.path.join(root, n) for n in names if n.lower().endswith((".amb", ".xex", ".cpk", ".bin", ""))]
        else:
            files.append(arg)
    total_containers, total_hlsl = 0, {}
    for path in sorted(files):
        try:
            n, hlsl = scan(path)
        except OSError as e:
            print(f"{path}: cannot read ({e})")
            continue
        total_containers += n
        for k, v in hlsl.items():
            total_hlsl[k] = total_hlsl.get(k, 0) + v
    print()
    if total_hlsl:
        print("RESULT: HLSL text found. The game compiles shaders at run time: cache only what is seen in play.")
    elif total_containers:
        print(f"RESULT: {total_containers} microcode containers and no HLSL. The game ships microcode: a first-run "
              "translation screen can enumerate every shader.")
    else:
        print("RESULT: nothing recognised. Check the files (they may be packed or in another container format).")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
