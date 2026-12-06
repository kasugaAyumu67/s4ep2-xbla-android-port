#!/usr/bin/env python3
"""S4ep2-nx: builds the pixel-shader storage file (<TITLE>.xsh) from data.cpk, with no play session.

The renderer's shader storage (sdk/src/graphics/vulkan/pipeline_cache.cpp, LoadShader) is a 'XESH' header followed by
records: uint64 ucode hash (XXH3-64 of the dwords), uint32 dword count (31 bits) and type (1 bit, 1 = pixel shader),
then the dwords, exactly as they are in the container. The microcode of a container is at
shaderData + virtualSize + Shader.physicalOffset, with Shader.size bytes (shaders/s4ep2_hlsl/shader_recompiler.cpp).

Only pixel shaders are written. A phone stores each vertex shader with its vertex fetch words patched for the bound
vertex declaration (PatchVertexShaderToMatchVertexDeclaration), which data.cpk does not hold, so their hashes cannot be
known from the file. They are left out and compile on first use, as before.

  python3 -I tools/s4_build_shader_pack.py --cpk <data.cpk> --title 584111F2 --out <dir>
  python3 -I tools/s4_build_shader_pack.py --cpk <data.cpk> --title 584111F2 --out <dir> --check <phone>/584111F2.xsh

--check: every pixel-shader record of the phone's file must be in the new file with the same dwords. Vertex records are
not compared (see above). The data.cpk is read in memory; the output is written only to --out (never into git).
"""
import argparse
import ctypes
import os
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from cpk_extract import read_files  # noqa: E402

CONTAINER_MAGIC = b"\x10\x2a\x11"  # the last byte of the flags word: bit 0 = 1 for a vertex shader, 0 for pixel
XESH_HEADER = b"XESH" + b"\x20\x20\x12\x19"  # magic, then the version as the phone's file stores it
XXH_HEADER_DIR = os.path.join(HERE, "..", "sdk", "thirdparty", "xxHash")


def load_xxh3():
    """XXH3-64 of a byte string: the xxhash package if installed, else a library built from the SDK's xxhash.h."""
    try:
        import xxhash  # noqa: PLC0415

        return lambda data: xxhash.xxh3_64_intdigest(data)
    except ImportError:
        pass
    workdir = tempfile.mkdtemp(prefix="s4xxh3_")
    src = os.path.join(workdir, "xxh3.c")
    lib = os.path.join(workdir, "libs4xxh3.so")
    with open(src, "w") as f:
        f.write('#include "xxhash.h"\nunsigned long long s4_xxh3(const void* p, size_t n) '
                '{ return XXH3_64bits(p, n); }\n')
    subprocess.run(["cc", "-O2", "-shared", "-fPIC", "-DXXH_INLINE_ALL", "-I", XXH_HEADER_DIR, src, "-o", lib],
                   check=True)
    fn = ctypes.CDLL(lib).s4_xxh3
    fn.restype = ctypes.c_ulonglong
    fn.argtypes = [ctypes.c_char_p, ctypes.c_size_t]
    return lambda data: fn(data, len(data))


def pixel_microcode(data):
    """Yields the microcode of each pixel-shader container in a file (validated against the header rules)."""
    o = data.find(CONTAINER_MAGIC)
    while o >= 0:
        if o + 0x1C <= len(data) and data[o + 3] & 1 == 0:
            virt, phys = struct.unpack_from(">II", data, o + 4)
            so = struct.unpack_from(">I", data, o + 0x18)[0]
            if 0x24 <= virt < 0x10000 and 0 < phys < 0x100000 and o + virt + phys <= len(data) and 0x24 <= so < virt:
                po, size = struct.unpack_from(">II", data, o + so)
                if size and size % 4 == 0 and po + size <= phys:
                    start = o + virt + po
                    yield data[start:start + size]
        o = data.find(CONTAINER_MAGIC, o + 1)


def write_xsh(path, records):
    with open(path, "wb") as f:
        f.write(XESH_HEADER)
        for h, ucode in records:
            f.write(struct.pack("<QI", h, (len(ucode) // 4) | (1 << 31)))
            f.write(ucode)


def read_xsh(path):
    with open(path, "rb") as f:
        b = f.read()
    records, off = {}, 8
    while off + 12 <= len(b):
        h, w = struct.unpack_from("<QI", b, off)
        off += 12
        n = w & 0x7FFFFFFF
        ptype = w >> 31
        records[h] = (ptype, b[off:off + n * 4])
        off += n * 4
    return b[:8], records


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cpk", required=True)
    ap.add_argument("--title", required=True, help="the title id, e.g. 584111F2 (the file is <title>.xsh)")
    ap.add_argument("--out", required=True)
    ap.add_argument("--check", default="", help="a phone's <title>.xsh to compare the pixel shaders with")
    a = ap.parse_args()

    xxh3 = load_xxh3()
    os.makedirs(a.out, exist_ok=True)
    seen, records, containers = set(), [], 0
    for fname, data in read_files(a.cpk):
        for ucode in pixel_microcode(data):
            containers += 1
            h = xxh3(ucode)
            if h in seen:
                continue
            seen.add(h)
            records.append((h, ucode))
    out_path = os.path.join(a.out, a.title.upper() + ".xsh")
    write_xsh(out_path, records)
    print(f"s4_build_shader_pack: {containers} pixel-shader containers found, {len(records)} unique written to {out_path}")

    if a.check:
        header, theirs = read_xsh(a.check)
        ours = dict(records)
        if header != XESH_HEADER:
            print(f"check: header differs ({header!r} vs {XESH_HEADER!r})")
        ps = {h: u for h, (t, u) in theirs.items() if t == 1}
        found = sum(1 for h in ps if h in ours and ours[h] == ps[h])
        missing = [h for h in ps if h not in ours]
        differ = [h for h in ps if h in ours and ours[h] != ps[h]]
        print(f"check: phone pixel-shader records {len(ps)}: same dwords here {found}, "
              f"not in this file {len(missing)}, different dwords {len(differ)}")
        print(f"check: vertex records in the phone file, not compared: {sum(1 for t, _ in theirs.values() if t == 0)}")
        return 0 if not differ else 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
