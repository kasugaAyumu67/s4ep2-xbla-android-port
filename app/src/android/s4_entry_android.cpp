// Android entry point of the game library (libs4ep1.so).
// SDLActivity (SDL3) loads the library and calls SDL_main. SDL_main.h maps main() to SDL_main here.
// The game runs in the SDK's windowed app loop (sdk/src/ui/windowed_app_main_sdl.cpp).
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_main.h>

#include <android/log.h>

#include <string_view>

#include <rex/memory/utils.h>
#include <rex/thread.h>

namespace rex::ui {
int RunWindowedAppMain(std::string_view app_name, int argc, char** argv);
}  // namespace rex::ui

int main(int argc, char* argv[]) {
  // The SDK does not call these itself. memory::AndroidInitialize resolves ASharedMemory_create (libandroid.so),
  // which the 4 GB guest address space needs: without it the reservation fails with "Unable to reserve the 4gb guest
  // address space". Same step as the tested ReXGlue Android fork (src/core/main_android.cpp). The filesystem hook is
  // empty on Android and is not defined in this SDK, so it is not called.
  rex::memory::AndroidInitialize();
  rex::thread::AndroidInitialize();

  // SDL_WaitEvent pushes a poll sentinel on every pass (SDL_WaitEventTimeoutNS, SDL_events.c). Rayman Origins found on
  // Android that the sentinel woke the next wait at once, so the UI thread spun a core, and measured 100% -> ~0% with
  // this hint (docs/ANDROID_PERFORMANCE.md, finding 4). Not measured on this port yet. The sentinel only matters to
  // SDL_PollEvent loops, so it is turned off for this app.
  SDL_SetHint(SDL_HINT_POLL_SENTINEL, "0");

  // Landscape only. SDL's Android activity picks the screen orientation when the window is created, from this hint.
  // Without it, a resizable window asks for SCREEN_ORIENTATION_FULL_USER, which allows portrait (SDLActivity.java,
  // setOrientationBis). Both landscape directions stay allowed; the manifest's sensorLandscape keeps portrait out.
  SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");

  // The name the app registered with REX_DEFINE_APP in app/src/android/s4_app_android.cpp.
  const int result = rex::ui::RunWindowedAppMain("sonic4", argc, argv);
  __android_log_print(ANDROID_LOG_INFO, "S4ep1NX", "RunWindowedAppMain returned %d", result);
  return result;
}
