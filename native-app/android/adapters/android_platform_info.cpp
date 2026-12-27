#include "android/adapters/android_platform_info.hpp"

namespace xs::android {

bool android_api_supported(int api_level) { return api_level >= kAndroidMinSdk; }

bool android_is_tv_mode(const AndroidDeviceInfo &info) { return info.is_tv; }

bool android_is_touch_mode(const AndroidDeviceInfo &info) { return !info.is_tv && info.has_touchscreen; }

ports::PlatformCapabilities android_capabilities(const AndroidDeviceInfo &info) {
    ports::PlatformCapabilities caps;
    const bool supported = android_api_supported(info.api_level);
    caps.modern_decoder = supported;
    caps.in_app_bluetooth_pairing = false;
    caps.list_paired_bluetooth = false;
    caps.exclusive_gamepad_hint = false;
    caps.supports_browser_open = supported;
    caps.supports_store_update = false;
    caps.supports_full_screenshot = false;
    caps.supports_audio_buffer_query = false;
    caps.supports_remote_exit_menu = true;
    caps.supports_fluid_motion = supported;
    caps.supports_rumble = supported;
    return caps;
}

std::string format_android_release(const AndroidDeviceInfo &info) {
    const int api = info.api_level > 0 ? info.api_level : kAndroidMinSdk;
    return std::string(info.is_tv ? "Android TV API " : "Android API ") + std::to_string(api);
}

}  // namespace xs::android
