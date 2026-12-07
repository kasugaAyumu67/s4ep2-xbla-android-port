#!/usr/bin/env python3
"""S4ep2-nx: merges the shader storage of several play sessions (and the data.cpk pack) into one shipped set.

This is the NFSMW method (docs/native-renderer.md, "Pipelines"): the pipelines the game used are kept in a list, and
the list is created again when the game starts. Each play session adds the pipelines it made; this tool takes the
union of the files of several sessions, so the shipped list covers all of them.

Two files per title and renderer (api fbo or fsi):
  <title>.xsh             'XESH' header (8 bytes), then records: uint64 ucode hash, uint32 dword count (31 bits)
                          and type (1 bit, 1 = pixel), then the dwords. Records are kept by hash.
  <title>.<api>.vk.xpso   'XEPS' header (magic, api, version: 12 bytes), then records of 66 bytes: uint64
                          description_hash (XXH3-64 of the description) and the 58-byte PipelineDescription, whose
                          first fields are the vertex shader hash, its modification, the pixel shader hash
                          (sdk/include/rex/graphics/vulkan/pipeline_cache.h). Records are kept whole.

Invalid records are dropped, as the game does: a .xsh record whose dwords do not hash to its key, and an .xpso record
whose description does not hash to its description_hash. The first file's header is used; files with another header
are skipped (another build).

  python3 -I tools/s4_merge_shader_storage.py --title 584111F2 --api fbo --out <dir> \
      --xsh <a.xsh> [<b.xsh> ...] --xpso <a.fbo.vk.xpso> [<b.fbo.vk.xpso> ...]

Prints what each input had and what the union has. Also counts the descriptions whose vertex or pixel shader is not in
the merged .xsh: those pipelines would need their shader translated from a session that is not in the set.
Reads and writes only the paths given (game data is never written into git).
"""
import argparse
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from s4_build_shader_pack import XESH_HEADER, load_xxh3  # noqa: E402

XPSO_MAGIC = 0x53504558  # 'XEPS'
XPSO_HEADER_SIZE = 12
XPSO_RECORD_SIZE = 66  # uint64 description_hash + 58-byte PipelineDescription


def read_xsh(path, xxh3, stats):
    """Returns (header, {hash: (type, ucode bytes)}), dropping records whose dwords do not hash to their key."""
    with open(path, "rb") as f:
        b = f.read()
    header, records, off = b[:8], {}, 8
    stats["file"] = path
    stats["bytes"] = len(b)
    while off + 12 <= len(b):
        h, w = struct.unpack_from("<QI", b, off)
        off += 12
        n = w & 0x7FFFFFFF
        ucode = b[off:off + n * 4]
        off += n * 4
        if len(ucode) != n * 4:
            stats["truncated"] = True
            break
        if xxh3(ucode) != h:
            stats["invalid"] = stats.get("invalid", 0) + 1
            continue
        records.setdefault(h, (w >> 31, ucode))
    stats["records"] = len(records)
    return header, records


def read_xpso(path, xxh3, stats):
    """Returns (header, [valid 66-byte records]) and the api value the header carries."""
    with open(path, "rb") as f:
        b = f.read()
    stats["file"] = path
    stats["bytes"] = len(b)
    if len(b) < XPSO_HEADER_SIZE or (len(b) - XPSO_HEADER_SIZE) % XPSO_RECORD_SIZE:
        stats["bad_size"] = True
        return b[:XPSO_HEADER_SIZE], []
    header = b[:XPSO_HEADER_SIZE]
    records = []
    for off in range(XPSO_HEADER_SIZE, len(b), XPSO_RECORD_SIZE):
        rec = b[off:off + XPSO_RECORD_SIZE]
        if xxh3(rec[8:]) != struct.unpack_from("<Q", rec, 0)[0]:
            stats["invalid"] = stats.get("invalid", 0) + 1
            continue
        records.append(rec)
    stats["descriptions"] = len(records)
    return header, records


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--title", required=True, help="the title id, e.g. 584111F2")
    ap.add_argument("--api", choices=["fbo", "fsi"], default="fbo")
    ap.add_argument("--out", required=True)
    ap.add_argument("--xsh", nargs="*", default=[])
    ap.add_argument("--xpso", nargs="*", default=[])
    # Must match the game's s4_dynamic_pipeline_state cvar (default on). The mode is a bit of the header's api word,
    # so the two modes' files are not interchangeable and this tool only merges files of the one given here.
    ap.add_argument("--dynamic", action="store_true",
                    help="merge the files written with VK_EXT_extended_dynamic_state (api bit 2)")
    a = ap.parse_args()
    xxh3 = load_xxh3()
    os.makedirs(a.out, exist_ok=True)
    api_value = (1 if a.api == "fsi" else 0) | (2 if a.dynamic else 0)

    # Shader storage.
    merged, ucode_header = {}, None
    for path in a.xsh:
        st = {}
        header, records = read_xsh(path, xxh3, st)
        print(f"input {st}")
        if header != XESH_HEADER:
            print(f"  skipped: header {header!r} is not this build's")
            continue
        ucode_header = XESH_HEADER
        for h, v in records.items():
            merged.setdefault(h, v)
    xsh_path = os.path.join(a.out, f"{a.title.upper()}.xsh")
    with open(xsh_path, "wb") as f:
        f.write(ucode_header or XESH_HEADER)
        for h, (t, ucode) in merged.items():
            f.write(struct.pack("<QI", h, (len(ucode) // 4) | (t << 31)))
            f.write(ucode)
    ps = sum(1 for t, _ in merged.values() if t == 1)
    print(f"shader storage: {len(merged)} unique shaders ({ps} pixel, {len(merged) - ps} vertex) -> {xsh_path}")

    # Pipeline descriptions.
    seen, descriptions, header_out = set(), [], None
    for path in a.xpso:
        st = {}
        header, records = read_xpso(path, xxh3, st)
        print(f"input {st}")
        if len(header) != XPSO_HEADER_SIZE or struct.unpack_from("<I", header, 0)[0] != XPSO_MAGIC:
            print("  skipped: not a pipeline storage file")
            continue
        if struct.unpack_from("<I", header, 4)[0] != api_value:
            print(f"  skipped: the api of this file is not {a.api}")
            continue
        header_out = header_out or header
        for rec in records:
            if rec not in seen:
                seen.add(rec)
                descriptions.append(rec)
    xpso_path = os.path.join(a.out, f"{a.title.upper()}.{a.api}.vk.xpso")
    with open(xpso_path, "wb") as f:
        if header_out:
            f.write(header_out)
            for rec in descriptions:
                f.write(rec)
    print(f"pipeline descriptions: {len(descriptions)} unique -> {xpso_path}")

    # Coverage: every description's shaders must be in the merged shader storage.
    missing = 0
    for rec in descriptions:
        vs_hash, pixel_hash = struct.unpack_from("<Q", rec, 8)[0], struct.unpack_from("<Q", rec, 8 + 16)[0]
        if vs_hash not in merged or (pixel_hash and pixel_hash not in merged):
            missing += 1
    print(f"descriptions with a shader missing from the merged shader storage: {missing}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
