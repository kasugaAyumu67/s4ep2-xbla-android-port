# S4ep1-nx Android: optimization notes

The plan for performance work is in `docs/performance-plan.md`. This file only records corrections to the earlier
version of this analysis, which is replaced.

## Corrections

- The Android build uses the Xenos GPU plugin on Vulkan. It does not build Renut (`app/CMakeLists-android.cmake`).
  The dynamic resolution settings (`banjo_renut_dynamic_*`, `banjo_renut_render_height_*`) live in `renut_engine`
  and have no effect in the Android build.
- The device log (2026-12-01) shows the frame rate stays at 11 to 13 per second when the handheld height is lowered
  from 540 to 360. The bottleneck is not the pixel count, so resolution changes are not the next step.
- The earlier proposal to scale the GPU budget with the thermal status was dropped. It only touched the Renut
  renderer, so it did nothing on Android and would have failed to link.
- `frame_cap` in the built-in config is `"auto"`. The refresh-rate detection that was meant to set it was dead code
  and has been removed.

## What remains from the earlier analysis

- Thermal status is logged every 5 s (`[thermal] status ..., headroom ...`) next to the game's frame rate
  (`[fps] guest swaps ...`). Use these two lines to see whether heat lines up with slow stretches. No setting changes.
- The test list in `docs/performance-plan.md` (phases 1 to 3) is the order to follow.
