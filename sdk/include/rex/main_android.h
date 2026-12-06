/**
 * @file        rex/main_android.h
 * @brief       Android helpers the POSIX layer needs before the app's own entry point runs
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#pragma once

#include <rex/platform.h>

#if REX_PLATFORM_ANDROID

#include <android/api-level.h>

namespace rex {

// API level of the running device (for example 29). Used to decide which optional
// libc and libandroid functions can be looked up with dlsym.
inline int GetAndroidApiLevel() {
  return android_get_device_api_level();
}

}  // namespace rex

#endif  // REX_PLATFORM_ANDROID
