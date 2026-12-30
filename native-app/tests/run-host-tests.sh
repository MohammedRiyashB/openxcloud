#!/bin/bash
# Host unit tests for pure domain/application logic and protocol wire helpers,
# plus the core include/OS/wire boundary check. No TV toolchain or SDL/curl/libdatachannel needed.
set -euo pipefail
cd "$(dirname "$0")/.."
tools/check-core-boundaries.sh .
CXX=${CXX:-clang++}
out=${TMPDIR:-/tmp}/xcloud-native-host-tests
cxx_flags=(-std=c++17 -Wall -Wextra -O1 -pipe)
compile_pids=()
compile() {
    local name=$1
    shift
    "$CXX" "${cxx_flags[@]}" "$@" -o "${out}-${name}" &
    compile_pids+=("$!")
}
compile model -I . -I core \
    tests/test_xbox_protocol.cpp \
    core/application/catalog_use_case.cpp \
    adapters/protocol/xbox/artwork_client.cpp \
    adapters/protocol/xbox/social_client.cpp \
    adapters/protocol/xbox/xbox_protocol.cpp \
    adapters/protocol/xbox/xbox_session_wire.cpp \
    adapters/protocol/xbox/xbox_input_codec.cpp \
    adapters/protocol/xbox/xbox_h264.cpp \
    webos/adapters/evdev/gamepad_discovery.cpp \
    -I third_party/libdatachannel/deps/json/include
compile application -I . -I core -pthread \
    -I third_party/libdatachannel/deps/json/include \
    tests/test_application.cpp \
    core/application/background_policy.cpp \
    core/application/catalog_use_case.cpp \
    adapters/storage/file/settings_store.cpp \
    adapters/ui/sdl/i18n.cpp
compile startup-cache -I . -I core -pthread \
    -I third_party/libdatachannel/deps/json/include \
    tests/test_startup_cache.cpp \
    core/application/catalog_use_case.cpp \
    core/application/startup_cache.cpp \
    adapters/storage/file/startup_cache_store.cpp \
    adapters/ui/sdl/artwork.cpp
compile favorites -I . -I core \
    -I third_party/libdatachannel/deps/json/include \
    tests/test_favorites.cpp \
    adapters/storage/file/favorites_store.cpp \
    adapters/storage/file/settings_store.cpp
compile account-roster -I . -I core \
    -I third_party/libdatachannel/deps/json/include \
    tests/test_account_roster.cpp \
    adapters/storage/file/account_roster_store.cpp \
    adapters/storage/file/atomic_file.cpp \
    adapters/storage/file/favorites_store.cpp \
    adapters/storage/file/file_storage.cpp \
    adapters/storage/file/startup_cache_store.cpp
compile media-sink -I . -I core -I third_party/ss4s/include -pthread \
    tests/test_media_sink.cpp
compile media-sink-contract -I . -I core -pthread \
    tests/test_media_sink_contract.cpp \
    android/adapters/mediacodec_media_sink_policy.cpp
compile network -I . -I core \
    tests/test_network_policy.cpp
compile rtcp-tracker -I . -I core \
    tests/test_rtcp_tracker.cpp \
    adapters/transport/webrtc/rtcp_receiver_tracker.cpp
compile media-queue -I . -I core -pthread \
    tests/test_media_queue.cpp
compile update -I . -I core \
    -I third_party/libdatachannel/deps/json/include \
    tests/test_update_check.cpp \
    core/application/background_policy.cpp \
    core/application/update_check.cpp \
    adapters/protocol/update/homebrew_manifest.cpp \
    adapters/storage/file/settings_store.cpp \
    adapters/ui/sdl/i18n.cpp
compile diagnostics -I . -I core -pthread \
    tests/test_diagnostics.cpp \
    core/application/diagnostics_redaction.cpp \
    core/application/ui_automation.cpp \
    adapters/diagnostics/local/diagnostics_protocol.cpp \
    adapters/diagnostics/local/diagnostics_ring.cpp \
    adapters/diagnostics/local/diagnostics_local.cpp
compile companion-protocol -I . -I core -pthread \
    -I third_party/libdatachannel/deps/json/include \
    tests/test_companion_protocol.cpp \
    core/application/companion_protocol.cpp \
    core/application/diagnostics_redaction.cpp \
    adapters/companion/companion_crypto.cpp \
    adapters/companion/companion_lan_addrs.cpp \
    adapters/companion/companion_wire.cpp \
    adapters/companion/companion_store.cpp \
    adapters/storage/file/atomic_file.cpp \
    adapters/storage/file/file_storage.cpp \
    -lcrypto
compile companion-socket-e2e -I . -I core -pthread \
    -I third_party/libdatachannel/deps/json/include \
    tests/test_companion_socket_e2e.cpp \
    core/application/companion_protocol.cpp \
    adapters/companion/companion_crypto.cpp \
    adapters/companion/companion_lan_addrs.cpp \
    adapters/companion/companion_wire.cpp \
    adapters/companion/companion_store.cpp \
    adapters/companion/posix_companion_service.cpp \
    adapters/storage/file/atomic_file.cpp \
    adapters/storage/file/file_storage.cpp \
    -lcrypto
compile mdns-parser -I . -I core \
    tests/test_mdns_parser.cpp \
    adapters/cast/mdns_parser.cpp
compile castv2-proto -I . -I core -pthread \
    -I third_party/libdatachannel/deps/json/include \
    tests/test_castv2_proto.cpp \
    core/application/diagnostics_redaction.cpp \
    adapters/cast/castv2_proto.cpp \
    adapters/cast/castv2_client.cpp \
    adapters/cast/google_cast_input_wire.cpp \
    -lssl -lcrypto
compile ui-shape -I . -isystem third_party/stb \
    tests/test_ui_shape.cpp
compile ui-cache -I . \
    tests/test_ui_cache.cpp
compile log-queue -I . -I core -pthread \
    tests/test_log_queue.cpp
compile session-teardown -I . -I core -pthread \
    tests/test_session_teardown.cpp \
    adapters/transport/webrtc/session_teardown.cpp
compile input -I . -I core -pthread \
    -I third_party/libdatachannel/deps/json/include \
    tests/test_input.cpp \
    webos/adapters/evdev/evdev_mapping.cpp \
    adapters/input/controller/composite_gamepad_port.cpp \
    adapters/input/controller/controller_input_router.cpp \
    adapters/transport/webrtc/input_transport.cpp \
    adapters/protocol/xbox/xbox_protocol.cpp \
    adapters/protocol/xbox/xbox_session_wire.cpp \
    adapters/protocol/xbox/xbox_input_codec.cpp \
    adapters/protocol/xbox/xbox_h264.cpp
compile evdev-lifecycle -I . -I core -pthread \
    tests/test_evdev_lifecycle.cpp \
    webos/adapters/evdev/input_evdev.cpp \
    webos/adapters/evdev/evdev_mapping.cpp \
    webos/adapters/evdev/gamepad_discovery.cpp
compile webos-release -I . -I core \
    tests/test_webos_release.cpp
compile webos-luna -I . -I core -pthread \
    -I third_party/libdatachannel/deps/json/include \
    tests/test_webos_luna.cpp \
    webos/adapters/webos_luna.cpp \
    core/application/update_check.cpp
compile catalog -I . -I core -pthread \
    -I third_party/libdatachannel/deps/json/include \
    tests/test_catalog.cpp \
    adapters/protocol/xbox/catalog.cpp \
    adapters/protocol/xbox/xbox_protocol.cpp \
    adapters/protocol/xbox/xbox_session_wire.cpp \
    adapters/protocol/xbox/xbox_input_codec.cpp \
    adapters/protocol/xbox/xbox_h264.cpp \
    core/application/catalog_use_case.cpp
compile webos-ca-bundle -I . -I core \
    tests/test_webos_ca_bundle.cpp
compile auth -I . -I core -pthread \
    -I third_party/libdatachannel/deps/json/include \
    tests/test_auth.cpp \
    adapters/protocol/xbox/auth.cpp \
    adapters/protocol/xbox/xbox_protocol.cpp \
    adapters/protocol/xbox/xbox_session_wire.cpp
compile tizen -I . -I core -pthread \
    tests/test_tizen.cpp \
    adapters/protocol/xbox/client_cert.cpp \
    tizen/adapters/tizen_input_map.cpp \
    tizen/adapters/tizen_platform_info.cpp
compile android -I . -I core -pthread \
    tests/test_android_platform.cpp \
    android/adapters/android_platform_info.cpp \
    android/adapters/android_input_map.cpp \
    android/adapters/mediacodec_media_sink_policy.cpp \
    android/adapters/android_debug_bridge.cpp \
    core/application/diagnostics_redaction.cpp \
    core/application/ui_automation.cpp \
    adapters/diagnostics/local/diagnostics_protocol.cpp \
    adapters/diagnostics/local/diagnostics_ring.cpp \
    adapters/diagnostics/local/diagnostics_local.cpp
compile android-audio-ring -I . -I core -pthread \
    tests/test_android_audio_ring.cpp \
    android/adapters/android_audio_ring.cpp \
    android/adapters/mediacodec_media_sink_policy.cpp
have_opus=0
if command -v pkg-config >/dev/null 2>&1 && pkg-config --exists opus; then
    have_opus=1
    read -r -a opus_cflags <<< "$(pkg-config --cflags opus)"
    read -r -a opus_libs <<< "$(pkg-config --libs opus)"
    compile audio-decoder -I . -I core "${opus_cflags[@]}" \
        tests/test_audio_decoder.cpp \
        adapters/transport/webrtc/audio_decoder.cpp \
        "${opus_libs[@]}"
else
    echo "Skipping audio decoder host test: libopus missing" >&2
fi
have_rtp=0
if [[ -f third_party/install-host/lib/libdatachannel.a ]]; then
    have_rtp=1
    compile rtp-recovery -I . -I core -pthread \
        -I third_party/install-host/include \
        -I third_party/libdatachannel/deps/json/include \
        tests/test_rtp_recovery.cpp adapters/transport/webrtc/rtp_recovery.cpp \
        -Wl,--start-group \
        third_party/install-host/lib/libdatachannel.a \
        third_party/install-host/lib/libusrsctp.a \
        third_party/install-host/lib/libsrtp2.a \
        third_party/install-host/lib/libjuice.a \
        -Wl,--end-group -lssl -lcrypto -lz -ldl
    compile rtp-receive -I . -I core -pthread \
        -I third_party/install-host/include \
        -I third_party/libdatachannel/deps/json/include \
        tests/test_rtp_receive_pipeline.cpp \
        adapters/transport/webrtc/rtcp_feedback_handler.cpp \
        adapters/transport/webrtc/rtcp_receiver_tracker.cpp \
        adapters/transport/webrtc/rtp_receive_pipeline.cpp \
        adapters/transport/webrtc/rtp_recovery.cpp \
        -Wl,--start-group \
        third_party/install-host/lib/libdatachannel.a \
        third_party/install-host/lib/libusrsctp.a \
        third_party/install-host/lib/libsrtp2.a \
        third_party/install-host/lib/libjuice.a \
        -Wl,--end-group -lssl -lcrypto -lz -ldl
    compile google-cast-service -I . -I core -pthread \
        -I third_party/install-host/include \
        -I third_party/libdatachannel/deps/json/include \
        tests/test_google_cast_service.cpp \
        core/application/diagnostics_redaction.cpp \
        adapters/cast/castv2_proto.cpp \
        adapters/cast/castv2_client.cpp \
        adapters/cast/mdns_parser.cpp \
        adapters/cast/google_cast_input_wire.cpp \
        adapters/cast/google_cast_service.cpp \
        adapters/companion/companion_lan_addrs.cpp \
        adapters/protocol/xbox/xbox_protocol.cpp \
        adapters/protocol/xbox/xbox_session_wire.cpp \
        adapters/protocol/xbox/xbox_input_codec.cpp \
        adapters/protocol/xbox/xbox_h264.cpp \
        adapters/protocol/xbox/http.cpp \
        adapters/protocol/xbox/client_cert.cpp \
        adapters/transport/webrtc/session_teardown.cpp \
        -Wl,--start-group \
        third_party/install-host/lib/libdatachannel.a \
        third_party/install-host/lib/libusrsctp.a \
        third_party/install-host/lib/libsrtp2.a \
        third_party/install-host/lib/libjuice.a \
        -Wl,--end-group -lcurl -lssl -lcrypto -lz -ldl
else
    echo "Skipping RTP recovery/pipeline host tests: third_party/install-host/lib/libdatachannel.a missing" >&2
fi

build_failed=0
for pid in "${compile_pids[@]}"; do
    if ! wait "$pid"; then build_failed=1; fi
done
if [[ $build_failed != 0 ]]; then
    echo "Host test compilation failed" >&2
    exit 1
fi

run_test() {
    local name=$1
    echo "-- ${name}"
    "${out}-${name}"
}
run_test model
run_test application
run_test startup-cache
run_test favorites
run_test account-roster
run_test media-sink
run_test media-sink-contract
run_test network
run_test rtcp-tracker
run_test media-queue
run_test update
run_test diagnostics
run_test companion-protocol
run_test companion-socket-e2e
run_test mdns-parser
run_test castv2-proto
run_test ui-shape
run_test ui-cache
run_test log-queue
run_test session-teardown
run_test evdev-lifecycle
run_test webos-release
run_test webos-luna
run_test catalog
run_test webos-ca-bundle
run_test tizen
run_test android
run_test android-audio-ring
run_test input
run_test auth
[[ $have_opus == 1 ]] && run_test audio-decoder
[[ $have_rtp == 1 ]] && run_test rtp-recovery
[[ $have_rtp == 1 ]] && run_test rtp-receive
[[ $have_rtp == 1 ]] && run_test google-cast-service

if command -v python3 >/dev/null 2>&1; then
    python3 tests/test_diagnostics_cli.py
    python3 tests/test_e2e_beanjar.py
    python3 tests/test_e2e_tizen.py
    python3 tests/test_e2e_android.py
    python3 tests/test_preview_packaging.py
    python3 tests/test_tizen_packaging.py
    python3 tests/test_android_packaging.py
    python3 tests/test_release_tools.py
    python3 tests/test_cast_receiver_e2e.py
fi
