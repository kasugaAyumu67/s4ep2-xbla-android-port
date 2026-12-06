#pragma once
#include <functional>
#include <memory>
#include <rex/audio/audio_system.h>
namespace rex {
struct RuntimeConfig {
  std::function<std::unique_ptr<system::IAudioSystem>(runtime::FunctionDispatcher*)> audio_factory;
};
}
