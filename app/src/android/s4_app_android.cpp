// Android: the Sonic 4 app. Defaults for this platform are built in; the player's config file overrides them.
//
#include "generated/renut_init.h"

#include <memory>
#include <string_view>

#include <rex/cvar.h>
#include <rex/rex_app.h>

#include <SDL3/SDL_system.h>

#include "android/s4_touch_pad.h"
#include "s4/s4_menu.h"
#include "android/s4_fps_android.h"
#include "android/s4_prewarm_dialog.h"
#include "android/s4_aaudio_driver.h"

#include <filesystem>
#include <vector>
#include <string>
#include <fstream>
#include <mutex>
#include <system_error>

#include <android/log.h>
#include <SDL3/SDL_events.h>
#include <spdlog/sinks/base_sink.h>

namespace {

constexpr std::string_view kAndroidBuiltInConfig = R"(
gpu_plugin = "xenos"
vulkan_dynamic_rendering = false
input_backend = "sdl"
masseffect_io_ranges_min_kb = 32
banjo_deko3d_async_variants = true
banjo_deko3d_early_z = true
banjo_deko3d_zcull = true
masseffect_native_deferred_recording = true
banjo_cpu_enhancements = true
banjo_noncpu_enhancements = true
audio_sdl_burst_frames = 1
banjo_renut_textures_reserve_mb = 256
banjo_renut_render_height_handheld = 400
banjo_renut_dynamic_resolution = true
banjo_renut_dynamic_handheld_low = 400
banjo_renut_dynamic_handheld_high = 540
banjo_renut_dynamic_docked_low = 720
banjo_renut_dynamic_docked_high = 1080
banjo_renut_dynamic_steps = 4
banjo_renut_dynamic_gpu_ms = 22.0
banjo_renut_dynamic_up_s = 1.0
msaa_level = 0
renut_aspect_ratio = "Auto"
frame_cap = "auto"
banjo_deko3d_async_cache_reads = true
)";

}  // namespace

// Sends the runtime's log lines to logcat under the tag S4ep1NX, so they can be read with adb.
class LogcatSink : public spdlog::sinks::base_sink<std::mutex> {
 protected:
  void sink_it_(const spdlog::details::log_msg& msg) override {
    spdlog::memory_buf_t formatted;
    formatter_->format(msg, formatted);
    __android_log_print(Priority(msg.level), "S4ep1NX", "%.*s", static_cast<int>(formatted.size()),
                        formatted.data());
  }
  void flush_() override {}

 private:
  static int Priority(spdlog::level::level_enum level) {
    switch (level) {
      case spdlog::level::trace:
        return ANDROID_LOG_VERBOSE;
      case spdlog::level::debug:
        return ANDROID_LOG_DEBUG;
      case spdlog::level::info:
        return ANDROID_LOG_INFO;
      case spdlog::level::warn:
        return ANDROID_LOG_WARN;
      default:
        return ANDROID_LOG_ERROR;
    }
  }
};

class S4App : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& ctx) {
    // The executable's folder on Android is /system/bin (read-only), so the log goes to the app's own storage.
    // Set before the app starts: logging is set up in SetupEnvironment, before any hook of this class runs.
    REXCVAR_SET(log_file, (LogFolder() / "sonic4.log").string());
    return std::unique_ptr<S4App>(new S4App(ctx, "sonic4", PPCImageConfig));
  }

 protected:
  std::string_view BuiltInConfig() const override { return kAndroidBuiltInConfig; }

  // Written to the external folder on the first start if there is no sonic4.toml yet, so the player has a file to edit.
  // The built-in defaults still apply under it; this file only holds a comment.
  std::string_view DefaultConfigFile() const override {
    return "# Sonic 4 (Android). Settings here override the built-in defaults. Delete a line to get its default back.\n";
  }

  // The stored shaders are compiled at start-up, with the "Compiling shaders" screen (s4_prewarm_dialog.cpp).
  bool ShaderPrewarmOnThread() const override { return true; }
  // S4ep1-nx (2026-12-03): the audio goes to AAudio directly (s4_aaudio_driver.h), with the SDL driver as fallback.
  void OnPreSetup(rex::RuntimeConfig& config) override { s4::audio::ConfigureAudioBackend(config); }

  // The on-screen gamepad (MENU button opens the port menu). The port menu has the pad while it is open.
  bool AppOverlayOpen() const override { return s4::MenuOpen(); }

  void OnCreateDialogs(rex::ui::ImGuiDrawer* drawer) override {
    s4::prewarm::Register(drawer);
    s4::fps::Register(drawer);
    s4::RegisterMenu(drawer, LogFolder() / "sonic4.toml", [](bool on) { s4::fps::SetShown(on); }, [this] {
      if (window() && window()->GetPresenter()) window()->GetPresenter()->RequestSwapchainRecreateFromUIThread();
    });
    s4::touch::Register(window(), drawer, immediate_drawer());
  }

  void OnPostInitLogging() override { rex::AddSink(std::make_shared<LogcatSink>()); }

  // Every root lives in the app's internal storage. The game is imported there (MainActivity: getFilesDir()/game_root).
  void OnConfigurePaths(rex::PathConfig& paths) override {
    const std::filesystem::path internal = InternalStorage();
    paths.game_data_root = internal / "game_root";
    paths.user_data_root = internal / "user";
    paths.update_data_root = internal / "update";
    paths.cache_root = internal / "cache";
    paths.metadata_root = internal / "metadata";
    // The config lives in the external folder with the log, not in the internal one: the internal folder cannot be
    // reached by adb push or a file manager, so sonic4.toml never showed up for the player. A config from the old
    // place is copied over once, so nothing set there is lost.
    const std::filesystem::path external = LogFolder();
    paths.config_path = external / "sonic4.toml";
    std::error_code ec;
    if (!std::filesystem::exists(paths.config_path, ec) && std::filesystem::exists(internal / "sonic4.toml", ec)) {
      std::filesystem::copy_file(internal / "sonic4.toml", paths.config_path, ec);
    }
    // The phone's file manager can reach the external folder, not the app's internal one: the shipped shaders are read
    // from <external>/shipped_shaders, and the cache is exported to <external>/shaders_export at each start.
    CopyShippedShaders(external / "shipped_shaders", paths.cache_root);
    ExportShaderCache(paths.cache_root, external / "shaders_export");
  }

 private:
  // The shipped shader storage: game_root/shipped_shaders/*.xpso and *.xsh, made from a play session (see
  // docs/shipped-shaders.md). Copied into the cache where the game reads it, so the pipelines it uses are created at
  // start-up. A copy is replaced only when the shipped file is larger than the one in the cache (the cache grows as
  // the game makes new pipelines).
  static void CopyShippedShaders(const std::filesystem::path& game_root, const std::filesystem::path& cache_root) {
    const std::filesystem::path shipped = game_root / "shipped_shaders";
    const std::filesystem::path target = cache_root / "shaders" / "shareable";
    std::error_code ec;
    if (!std::filesystem::is_directory(shipped, ec)) return;
    std::filesystem::create_directories(target, ec);
    std::filesystem::directory_iterator it(shipped, ec);
    if (ec) return;
    for (const auto& entry : it) {
      const std::filesystem::path src = entry.path();
      const std::string ext = src.extension().string();
      if (ext != ".xpso" && ext != ".xsh") continue;
      if (!entry.is_regular_file(ec)) continue;
      const std::filesystem::path dst = target / src.filename();
      const auto src_size = std::filesystem::file_size(src, ec);
      if (std::filesystem::exists(dst, ec) && std::filesystem::file_size(dst, ec) >= src_size) continue;
      if (std::filesystem::copy_file(src, dst, std::filesystem::copy_options::overwrite_existing, ec)) {
        REXLOG_INFO("[shaders] copied the shipped {} ({} bytes) to the cache", src.filename().string(), src_size);
      } else {
        REXLOG_WARN("[shaders] could not copy {}: {}", src.filename().string(), ec.message());
      }
    }
  }

  // The stored shaders the game wrote last session, copied out to the external folder (the start of this session
  // copies what the last one left; the files are read by the game only from the internal cache).
  // S4ep1-nx (2026-12-03): what the export found, written to <external>/shaders_status.txt at every start. The log
  // line of this function can be lost (it runs before the log sink is installed), and a missing folder had no
  // explanation. The file says whether the folder existed, how many files were copied, and what failed.
  static void ExportShaderCache(const std::filesystem::path& cache_root, const std::filesystem::path& out) {
    const std::filesystem::path src_dir = cache_root / "shaders" / "shareable";
    const std::filesystem::path status_path = out.parent_path() / "shaders_status.txt";
    std::error_code ec;
    const bool src_exists = std::filesystem::is_directory(src_dir, ec);
    std::vector<std::string> lines;
    lines.push_back("internal shareable folder: " + std::string(src_exists ? "found" : "not found (first run, or data cleared)"));
    if (!src_exists) {
      REXLOG_INFO("[shaders] no stored shaders yet in {}", src_dir.string());
      WriteStatus(status_path, lines, "export: nothing to copy this start");
      return;
    }
    std::filesystem::create_directories(out, ec);
    int copied = 0, failed = 0;
    uint64_t bytes = 0;
    for (const auto& entry : std::filesystem::directory_iterator(src_dir, ec)) {
      if (!entry.is_regular_file(ec)) continue;
      const std::filesystem::path dst = out / entry.path().filename();
      const auto size = std::filesystem::file_size(entry.path(), ec);
      std::error_code copy_ec;
      std::filesystem::copy_file(entry.path(), dst, std::filesystem::copy_options::overwrite_existing, copy_ec);
      if (copy_ec) {
        failed++;
        lines.push_back("failed: " + entry.path().filename().string() + ": " + copy_ec.message());
        continue;
      }
      // The internal files are private to the app (0600), and copy_file keeps that mode, so the phone's file manager
      // could not open the copy ("Permission denied"). Make the copy readable like the logs are.
      std::error_code perm_ec;
      std::filesystem::permissions(dst,
                                   std::filesystem::perms::owner_read | std::filesystem::perms::owner_write |
                                       std::filesystem::perms::group_read | std::filesystem::perms::others_read,
                                   std::filesystem::perm_options::replace, perm_ec);
      copied++;
      bytes += size;
      lines.push_back("copied: " + entry.path().filename().string() + " (" + std::to_string(size) + " bytes)");
    }
    lines.insert(lines.begin() + 1, "files copied: " + std::to_string(copied) + " (" + std::to_string(bytes) + " bytes), failed: " + std::to_string(failed));
    WriteStatus(status_path, lines, "export: done");
  }

  static void WriteStatus(const std::filesystem::path& path, const std::vector<std::string>& lines, const char* summary) {
    std::ofstream file(path, std::ios::trunc);
    if (!file) return;
    file << summary << "\n";
    for (const auto& line : lines) file << line << "\n";
  }

  // The log goes to the app's external folder (Android/data/com.s4ep1.nx/files), so it can be read with the phone's
  // file manager or over USB without adb. Falls back to the internal folder.
  static std::filesystem::path LogFolder() {
    const char* external = SDL_GetAndroidExternalStoragePath();
    std::filesystem::path folder =
        (external && *external) ? std::filesystem::path(external) : InternalStorage();
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    return folder;
  }

  static std::filesystem::path InternalStorage() {
    const char* path = SDL_GetAndroidInternalStoragePath();
    return path ? std::filesystem::path(path) : std::filesystem::path("/data/local/tmp/sonic4");
  }
};

REX_DEFINE_APP(sonic4, S4App::Create)