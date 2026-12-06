# Upstreams

| Upstream | Commit | License | What we take |
|---|---|---|---|
| FurryLilManChild/TFU-nx | `756609ec17a0a792b83931dd7df3204a701455ef` (2026-11-14, build 5) | GPL-3.0 | the whole tree as the base: `sdk/` (ReXGlue fork with the Switch layer), `app/` (Renut, glue, CMake), `shaders/` (XenosRecomp), `tools/`. TFU-nx is itself rr6-nx 1.0.1 (`docs/from-rr6/`). TFU's own notes are in `docs/from-tfu/`. |
| FurryLilManChild/LoS1-nx | `9c70bb5` (v0.5.0) | ours | the XDK 2.0.11626 Direct3D map (`docs/d3d-map.md` there), the same XDK build as Sonic 4. Later: port menu, stock clocks. |
| ChanseyIsTheBest/rr6-nx | `cd5133f5b75b37d6e7ec72990f902eb5cc71303b` (v1.0.1) | GPL-3.0 (own code), others per `THIRD_PARTY_NOTICES.md` | through TFU-nx |

Copied 2026-11-14 as files, not history. TFU-specific files (`app/src/tfu`, `tools/tfu_*`, `app/tfu_switch_test.toml`)
and RR6-specific files stay for now as references and are replaced or removed as Sonic 4's own code is built.

S4ep1-nx is GPL-3.0 as a result (Mark's decision, 2026-11-14).

## Surveyed, not taken (2026-12-04)

Web search only; no clone, no pinned commit. Each entry is a lead to check before anything is taken.

| Project | Where | What it does | Lead for us |
|---|---|---|---|
| rexglue-sdk | github.com/rexglue/rexglue-sdk (wiki: /wiki/Home) | ReXGlue upstream. Xenia-derived runtime. Its wiki says graphics, audio and input backends are in flux. Versions quoted differ by source (0.3.x, 0.8, 0.10). | Check the tag before pinning. |
| UnleashedRecomp Android | github.com/SansNope/UnleashedRecomp-Android | Android port of Sonic Unleashed (Xbox 360). Loads a custom Turnip/Adreno Vulkan driver (AdrenoTools), 50 % default resolution, no AA. | Driver loading is the one performance lever we lack. Check the Poco's GPU first. |
| UnleashedRecomp Android (mirror) | github.com/M4cAndCheese/UnleashedRecomp_Android | Build scripts for Android and Linux on ReXGlue. | Build flow reference. |
| FH2 Recompiled | github.com/Gabrick75/fh2-recompiled | Forza Horizon 2 on Android and Linux. Audio, input, video on ReXGlue, SDL3 and FFmpeg. Android build cannot run the codegen. | Audio path reference (SDL3). |
| Midnight Club LA Recomp Android | github.com/gabrielbskk/mcla-recomp-android-g | Android fork with patches to ReXGlue; tested on one phone only. | Patches to ReXGlue: read before porting any. |
| rexglue-sdk-yukes | github.com/HollywoodAkeem/rexglue-sdk-yukes | ReXGlue fork with patches for YUKES engine games. | Patch reference only. |
| Cars X360 ReXGlue | github.com/ant0-blase/Cars-X360-ReXGlue | Bring-up on ReXGlue 0.10 with a title manifest and a boot smoke test. | Boot test script reference. |
