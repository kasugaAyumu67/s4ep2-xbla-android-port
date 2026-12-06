// S4ep1-nx (2026-12-05): aspect probe for the ultrawide work. Log only: it changes no value in the game.
// Once, on the first step of the frame thread, it scans the game image (base 0x82000000, 0x5D0000 bytes) for the
// big-endian float words of 16/9, 9/16, 1/1280, 1/720 and the integers 1280 and 720 as floats, and logs where they
// are. The next step is to find which code loads them (the projection and the 2D layout), from default.xex.
#include <rex/cvar.h>
#include <rex/logging.h>

#include <cstdint>

REXCVAR_DEFINE_BOOL(s4_aspect_probe, false, "S4ep1-nx",
                    "Log only: once at startup, log where the game image holds the float constants of 16:9, "
                    "9:16, 1/1280, 1/720, 1280 and 720 (for the ultrawide work). No effect on the game.");

namespace s4 {

void AspectProbeOnce(uint8_t* base) {
  static bool done = false;
  if (done || !REXCVAR_GET(s4_aspect_probe))
    return;
  done = true;
  if (!base)
    return;

  constexpr uint32_t kImageBase = 0x82000000u;
  constexpr uint32_t kImageBytes = 0x5D0000u;
  constexpr uint32_t kMaxHitsLogged = 16;

  struct Target {
    const char* name;
    uint32_t bits;  // big-endian float bits, as the guest stores them
  };
  static const Target kTargets[] = {
      {"16/9", 0x3FE38E39u},  {"9/16", 0x3F100000u},  {"1/1280", 0x3A4CCCCDu},
      {"1/720", 0x3AB60B61u}, {"1280", 0x44A00000u},  {"720", 0x44340000u},
  };

  for (const Target& target : kTargets) {
    uint32_t hits = 0;
    for (uint32_t offset = 0; offset + 4 <= kImageBytes; offset += 4) {
      const uint8_t* p = base + kImageBase + offset;
      const uint32_t word = (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
      if (word != target.bits)
        continue;
      ++hits;
      if (hits <= kMaxHitsLogged)
        REXLOG_INFO("[aspect probe] {} at {:#010x}", target.name, kImageBase + offset);
    }
    REXLOG_INFO("[aspect probe] {}: {} hits in the image", target.name, hits);
  }
}

}  // namespace s4
