# Android & Android TV (minSdk 21) target adapters and composition root, grouped under native-app/android/.
add_library(xc_platform_android STATIC
    adapters/android_aaudio_sink.cpp
    adapters/android_audio_ring.cpp
    adapters/android_debug_bridge.cpp
    adapters/android_gamepad_port.cpp
    adapters/android_input_map.cpp
    adapters/android_jni_bridge.cpp
    adapters/android_platform_info.cpp
    adapters/android_platform_port.cpp
    adapters/android_touch_gamepad.cpp
    adapters/android_touch_overlay.cpp
    adapters/android_window.cpp
    adapters/mediacodec_media_sink.cpp
    adapters/mediacodec_media_sink_policy.cpp)
target_include_directories(xc_platform_android PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(xc_platform_android PUBLIC xc_core SDL2 android mediandk log Threads::Threads)
target_compile_options(xc_platform_android PRIVATE -Wall -Wextra -ffunction-sections -fdata-sections)

# SDLActivity loads libmain.so and calls SDL_main().
add_library(main SHARED main_android.cpp)
set_target_properties(main PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/libs/${ANDROID_ABI}")
target_include_directories(main PRIVATE ${PROJECT_SOURCE_DIR})
target_link_libraries(main PRIVATE
    xc_tv_shell xc_ui_sdl xc_platform_android xc_shared xc_core
    SDL2 android mediandk log z)
target_compile_definitions(main PRIVATE XC_APP_VERSION="${XC_APP_VERSION}")
if (XC_PREVIEW_BUILD)
    target_compile_definitions(main PRIVATE XC_PREVIEW_BUILD=1)
    if (XC_PREVIEW_LABEL)
        target_compile_definitions(main PRIVATE XC_PREVIEW_LABEL="${XC_PREVIEW_LABEL}")
    endif()
endif()
target_compile_options(main PRIVATE -Wall -Wextra -ffunction-sections -fdata-sections)
target_link_options(main PRIVATE
    -Wl,--gc-sections
    -Wl,-u,Java_io_github_batjeciftci_openxcloud_OpenXCloudActivity_nativeSetVideoSurface
    -Wl,-u,Java_io_github_batjeciftci_openxcloud_OpenXCloudActivity_nativeSetSafeInsets
    -Wl,-u,Java_io_github_batjeciftci_openxcloud_OpenXCloudActivity_nativeSetExternalDisplayState
    -Wl,--version-script=${CMAKE_CURRENT_SOURCE_DIR}/exports.map)
