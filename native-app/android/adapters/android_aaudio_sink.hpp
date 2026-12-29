// Runtime-loaded Android AAudio low-latency callback sink (API 27+, minSdk 21 safe).
// Loads libaaudio.so exclusively via dlopen/dlsym so libmain.so never carries DT_NEEDED libaaudio.so.
#pragma once

#if defined(__ANDROID__)

#include <aaudio/AAudio.h>

#include <atomic>
#include <cstdint>
#include <memory>

#include "adapters/media/timing/feed_timing.hpp"
#include "android/adapters/android_audio_ring.hpp"

namespace xs::android {

struct AAudioPushOutcome {
    enum class Status : uint8_t {
        Pushed,
        BackoffSkip,
        FallbackToSdl,
        Error,
    };

    Status status = Status::FallbackToSdl;
    uint32_t frames_pushed = 0;
    uint32_t frames_dropped = 0;
    uint32_t total_queued_bytes = 0;
    bool has_buffer_sample = false;
};

// Thin NDK wrapper around AudioCallbackEngine. All public methods are serialized externally
// by MediaCodecMediaSink::audio_mutex_; AAudio's data/error callbacks never lock any mutex.
class AndroidAAudioSink {
public:
    static constexpr int kMinApiLevel = 27;
    static constexpr int64_t kXRunPollIntervalMs = 100;

    explicit AndroidAAudioSink(int api_level);
    ~AndroidAAudioSink();

    AndroidAAudioSink(const AndroidAAudioSink &) = delete;
    AndroidAAudioSink &operator=(const AndroidAAudioSink &) = delete;

    bool eligible() const;
    bool is_open() const { return stream_ != nullptr; }
    bool fallback_latched() const { return recovery_.fallback_latched(); }

    AAudioPushOutcome push_pcm(const int16_t *pcm, int frames_per_channel, int target_ms,
                               int64_t now_ms, FeedTimingCounter *buffer_query_timing = nullptr);

    // Stop and close AAudio on background without consuming recovery retries.
    void on_background();

    // Stop and close active stream and reset ring (e.g. post-resume audio reset).
    void reset_stream();

    // Full session close: always stops/closes AAudio before resetting ring and recovery state.
    void close();

    uint32_t underrun_count() const;

private:
    struct ApiTable {
        aaudio_result_t (*create_stream_builder)(AAudioStreamBuilder **) = nullptr;
        aaudio_result_t (*builder_delete)(AAudioStreamBuilder *) = nullptr;
        aaudio_result_t (*builder_open_stream)(AAudioStreamBuilder *, AAudioStream **) = nullptr;
        void (*builder_set_direction)(AAudioStreamBuilder *, aaudio_direction_t) = nullptr;
        void (*builder_set_sample_rate)(AAudioStreamBuilder *, int32_t) = nullptr;
        void (*builder_set_channel_count)(AAudioStreamBuilder *, int32_t) = nullptr;
        void (*builder_set_format)(AAudioStreamBuilder *, aaudio_format_t) = nullptr;
        void (*builder_set_sharing_mode)(AAudioStreamBuilder *, aaudio_sharing_mode_t) = nullptr;
        void (*builder_set_performance_mode)(AAudioStreamBuilder *, aaudio_performance_mode_t) = nullptr;
        void (*builder_set_data_callback)(AAudioStreamBuilder *, AAudioStream_dataCallback, void *) = nullptr;
        void (*builder_set_error_callback)(AAudioStreamBuilder *, AAudioStream_errorCallback, void *) = nullptr;
        void (*builder_set_usage)(AAudioStreamBuilder *, aaudio_usage_t) = nullptr;
        void (*builder_set_content_type)(AAudioStreamBuilder *, aaudio_content_type_t) = nullptr;

        aaudio_result_t (*close)(AAudioStream *) = nullptr;
        aaudio_result_t (*request_start)(AAudioStream *) = nullptr;
        aaudio_result_t (*request_stop)(AAudioStream *) = nullptr;
        int32_t (*get_frames_per_burst)(AAudioStream *) = nullptr;
        aaudio_result_t (*set_buffer_size_in_frames)(AAudioStream *, int32_t) = nullptr;
        int32_t (*get_buffer_size_in_frames)(AAudioStream *) = nullptr;
        int32_t (*get_buffer_capacity_in_frames)(AAudioStream *) = nullptr;
        int32_t (*get_xrun_count)(AAudioStream *) = nullptr;
        int32_t (*get_sample_rate)(AAudioStream *) = nullptr;
        int32_t (*get_channel_count)(AAudioStream *) = nullptr;
        aaudio_format_t (*get_format)(AAudioStream *) = nullptr;
        aaudio_performance_mode_t (*get_performance_mode)(AAudioStream *) = nullptr;
        aaudio_sharing_mode_t (*get_sharing_mode)(AAudioStream *) = nullptr;
        const char *(*convert_result_to_text)(aaudio_result_t) = nullptr;
    };

    bool ensure_api_loaded();
    bool open_stream(int64_t now_ms);
    void stop_and_close_stream();
    void poll_xrun_tuning(int64_t now_ms, FeedTimingCounter *buffer_query_timing);
    const char *result_to_text(aaudio_result_t rc) const;

    static aaudio_data_callback_result_t data_callback(AAudioStream *stream, void *user_data,
                                                       void *audio_data, int32_t num_frames);
    static void error_callback(AAudioStream *stream, void *user_data, aaudio_result_t error);

    int api_level_ = 21;
    void *lib_handle_ = nullptr;
    bool api_load_attempted_ = false;
    bool api_loaded_ = false;
    ApiTable api_{};

    std::unique_ptr<AudioCallbackEngine> engine_;
    AAudioStream *stream_ = nullptr;

    BurstLatencyTuner tuner_;
    AAudioRecoveryPolicy recovery_;
    int32_t device_buffer_frames_ = 0;
    int64_t last_xrun_poll_ms_ = 0;

    std::atomic<bool> disconnect_pending_{false};
    std::atomic<int32_t> pending_error_{0};
};

}  // namespace xs::android

#endif  // defined(__ANDROID__)
