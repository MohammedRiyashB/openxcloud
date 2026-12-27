// Thread-safe JNI bridge to OpenXCloudActivity and video ANativeWindow lifecycle.
#pragma once

#include <functional>
#include <string>

#if defined(__ANDROID__)
#include <android/native_window.h>
#endif

namespace xs::android::jni {

// Initializes the cached JavaVM and OpenXCloudActivity class reference on the SDL main thread.
bool init();

#if defined(__ANDROID__)
// Returns an acquired ANativeWindow* (caller must call ANativeWindow_release), or nullptr.
ANativeWindow *acquire_video_window();
#endif

void set_video_surface_callback(std::function<void(bool ready)> cb);
void set_video_rect(int x, int y, int w, int h);

std::string get_files_dir();
bool is_wifi();
int get_link_hint();  // 0=Unknown, 1=Wired, 2=Wifi
std::string get_locale();
int get_tz_offset_minutes();
bool open_url(const std::string &url);
bool is_tv();
bool has_touchscreen();
int get_api_level();
bool is_debug_build();
bool is_debug_diagnostics_requested();

}  // namespace xs::android::jni
