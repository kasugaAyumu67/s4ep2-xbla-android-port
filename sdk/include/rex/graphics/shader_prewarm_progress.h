// S4ep1-nx: progress of the start-up creation of the stored pipelines (VulkanPipelineCache::InitializeShaderStorage).
// Written by the creation threads, read by the Android "Compiling shaders" screen from the UI thread. Defined in
// rexcore (src/graphics/shader_prewarm_progress.cpp).
#pragma once

#include <cstdint>

namespace rex::graphics {

enum class PrewarmPhase : uint8_t {
  kIdle,       // nothing is being compiled at start-up
  kCompiling,  // the stored pipelines are being created: done of total
  kDone,       // the start-up creation is over (or there was nothing to create)
};

struct PrewarmProgress {
  PrewarmPhase phase = PrewarmPhase::kIdle;
  uint32_t done = 0;
  uint32_t total = 0;
};

void PrewarmSetCompiling(uint32_t total);
void PrewarmStepDone();
void PrewarmSetDone();
PrewarmProgress GetPrewarmProgress();

}  // namespace rex::graphics
