// Android API-level and form-factor capability rules for the shared TV shell.
// Pure C++17: host-testable without JNI, NDK or SDL headers.
#pragma once

#include <string>

#include "core/ports/platform_port.hpp"

namespace xs::android {

inline constexpr int kAndroidMinSdk = 21;  // Android 5.0 Lollipop

struct AndroidDeviceInfo {
    int api_level = kAndroidMinSdk;
    bool is_tv = false;
    bool has_touchscreen = false;
};

bool android_api_supported(int api_level);
bool android_is_tv_mode(const AndroidDeviceInfo &info);
bool android_is_touch_mode(const AndroidDeviceInfo &info);
ports::PlatformCapabilities android_capabilities(const AndroidDeviceInfo &info);
std::string format_android_release(const AndroidDeviceInfo &info);

}  // namespace xs::android
