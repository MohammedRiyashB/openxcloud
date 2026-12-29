#include "android/adapters/android_aaudio_sink.hpp"

#if defined(__ANDROID__)

#include <dlfcn.h>

#include <algorithm>

#include "core/ports/log_port.hpp"

namespace xs::android {
namespace {

template <typename Fn>
bool load_sym(void *handle, const char *name, Fn &out) {
    out = reinterpret_cast<Fn>(dlsym(handle, name));
    return out != nullptr;
}

}  // namespace

AndroidAAudioSink::AndroidAAudioSink(int api_level)
    : api_level_(api_level), engine_(std::make_unique<AudioCallbackEngine>()) {}

AndroidAAudioSink::~AndroidAAudioSink() {
    close();
    if (lib_handle_) {
        dlclose(lib_handle_);
        lib_handle_ = nullptr;
    }
}

bool AndroidAAudioSink::eligible() const {
    if (api_level_ < kMinApiLevel) return false;
    if (api_load_attempted_ && !api_loaded_) return false;
    return !recovery_.fallback_latched();
}

uint32_t AndroidAAudioSink::underrun_count() const {
    return engine_ ? engine_->underrun_count() : 0u;
}

const char *AndroidAAudioSink::result_to_text(aaudio_result_t rc) const {
    if (api_.convert_result_to_text) {
        const char *text = api_.convert_result_to_text(rc);
        if (text) return text;
    }
    return "aaudio_error";
}

bool AndroidAAudioSink::ensure_api_loaded() {
    if (api_loaded_) return true;
    if (api_load_attempted_) {
        recovery_.latch_fallback();
        return false;
    }
    api_load_attempted_ = true;

    if (api_level_ < kMinApiLevel) {
        recovery_.latch_fallback();
        return false;
    }

    lib_handle_ = dlopen("libaaudio.so", RTLD_NOW);
    if (!lib_handle_) {
        LOGW("audio", "dlopen(libaaudio.so) failed (%s); falling back to SDL2 audio",
             dlerror() ? dlerror() : "unknown");
        recovery_.latch_fallback();
        return false;
    }

    const bool ok =
        load_sym(lib_handle_, "AAudio_createStreamBuilder", api_.create_stream_builder) &&
        load_sym(lib_handle_, "AAudioStreamBuilder_delete", api_.builder_delete) &&
        load_sym(lib_handle_, "AAudioStreamBuilder_openStream", api_.builder_open_stream) &&
        load_sym(lib_handle_, "AAudioStreamBuilder_setDirection", api_.builder_set_direction) &&
        load_sym(lib_handle_, "AAudioStreamBuilder_setSampleRate", api_.builder_set_sample_rate) &&
        load_sym(lib_handle_, "AAudioStreamBuilder_setChannelCount", api_.builder_set_channel_count) &&
        load_sym(lib_handle_, "AAudioStreamBuilder_setFormat", api_.builder_set_format) &&
        load_sym(lib_handle_, "AAudioStreamBuilder_setSharingMode", api_.builder_set_sharing_mode) &&
        load_sym(lib_handle_, "AAudioStreamBuilder_setPerformanceMode", api_.builder_set_performance_mode) &&
        load_sym(lib_handle_, "AAudioStreamBuilder_setDataCallback", api_.builder_set_data_callback) &&
        load_sym(lib_handle_, "AAudioStreamBuilder_setErrorCallback", api_.builder_set_error_callback) &&
        load_sym(lib_handle_, "AAudioStream_close", api_.close) &&
        load_sym(lib_handle_, "AAudioStream_requestStart", api_.request_start) &&
        load_sym(lib_handle_, "AAudioStream_requestStop", api_.request_stop) &&
        load_sym(lib_handle_, "AAudioStream_getFramesPerBurst", api_.get_frames_per_burst) &&
        load_sym(lib_handle_, "AAudioStream_setBufferSizeInFrames", api_.set_buffer_size_in_frames) &&
        load_sym(lib_handle_, "AAudioStream_getBufferSizeInFrames", api_.get_buffer_size_in_frames) &&
        load_sym(lib_handle_, "AAudioStream_getBufferCapacityInFrames", api_.get_buffer_capacity_in_frames) &&
        load_sym(lib_handle_, "AAudioStream_getXRunCount", api_.get_xrun_count) &&
        load_sym(lib_handle_, "AAudioStream_getSampleRate", api_.get_sample_rate) &&
        load_sym(lib_handle_, "AAudioStream_getChannelCount", api_.get_channel_count) &&
        load_sym(lib_handle_, "AAudioStream_getFormat", api_.get_format);

    if (!ok) {
        LOGW("audio", "Missing required libaaudio.so symbols; falling back to SDL2 audio");
        api_ = {};
        dlclose(lib_handle_);
        lib_handle_ = nullptr;
        recovery_.latch_fallback();
        return false;
    }

    // Optional API 26 diagnostic symbols.
    load_sym(lib_handle_, "AAudioStream_getPerformanceMode", api_.get_performance_mode);
    load_sym(lib_handle_, "AAudioStream_getSharingMode", api_.get_sharing_mode);
    load_sym(lib_handle_, "AAudio_convertResultToText", api_.convert_result_to_text);

    // Optional API 28 usage/content-type hints.
    if (api_level_ >= 28) {
        load_sym(lib_handle_, "AAudioStreamBuilder_setUsage", api_.builder_set_usage);
        load_sym(lib_handle_, "AAudioStreamBuilder_setContentType", api_.builder_set_content_type);
    }

    api_loaded_ = true;
    return true;
}

void AndroidAAudioSink::stop_and_close_stream() {
    if (stream_) {
        // AAudioStream_close() waits for any active data/error callback to finish before returning.
        api_.request_stop(stream_);
        api_.close(stream_);
        stream_ = nullptr;
    }
    disconnect_pending_.store(false, std::memory_order_relaxed);
    pending_error_.store(0, std::memory_order_relaxed);
    device_buffer_frames_ = 0;
    last_xrun_poll_ms_ = 0;
}

bool AndroidAAudioSink::open_stream(int64_t now_ms) {
    if (!ensure_api_loaded()) return false;

    stop_and_close_stream();
    engine_->reset();
    tuner_.reset();

    AAudioStreamBuilder *builder = nullptr;
    aaudio_result_t rc = api_.create_stream_builder(&builder);
    if (rc != AAUDIO_OK || !builder) {
        LOGW("audio", "AAudio_createStreamBuilder failed (%d: %s)", static_cast<int>(rc),
             result_to_text(rc));
        recovery_.on_open_failure(now_ms);
        return false;
    }

    api_.builder_set_direction(builder, AAUDIO_DIRECTION_OUTPUT);
    api_.builder_set_sample_rate(builder, static_cast<int32_t>(AudioCallbackEngine::kSampleRate));
    api_.builder_set_channel_count(builder, static_cast<int32_t>(AudioCallbackEngine::kChannels));
    api_.builder_set_format(builder, AAUDIO_FORMAT_PCM_I16);
    api_.builder_set_sharing_mode(builder, AAUDIO_SHARING_MODE_SHARED);
    api_.builder_set_performance_mode(builder, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    // Intentionally omit setFramesPerDataCallback() so AAudio chooses optimal lowest-latency bursts.
    if (api_level_ >= 28) {
        if (api_.builder_set_usage) api_.builder_set_usage(builder, AAUDIO_USAGE_GAME);
        if (api_.builder_set_content_type) {
            api_.builder_set_content_type(builder, AAUDIO_CONTENT_TYPE_SONIFICATION);
        }
    }
    api_.builder_set_data_callback(builder, &AndroidAAudioSink::data_callback, engine_.get());
    api_.builder_set_error_callback(builder, &AndroidAAudioSink::error_callback, this);

    AAudioStream *stream = nullptr;
    rc = api_.builder_open_stream(builder, &stream);
    api_.builder_delete(builder);
    if (rc != AAUDIO_OK || !stream) {
        LOGW("audio", "AAudioStreamBuilder_openStream failed (%d: %s)", static_cast<int>(rc),
             result_to_text(rc));
        recovery_.on_open_failure(now_ms);
        return false;
    }

    const int32_t rate = api_.get_sample_rate(stream);
    const int32_t ch = api_.get_channel_count(stream);
    const aaudio_format_t fmt = api_.get_format(stream);
    if (rate != static_cast<int32_t>(AudioCallbackEngine::kSampleRate) ||
        ch != static_cast<int32_t>(AudioCallbackEngine::kChannels) ||
        fmt != AAUDIO_FORMAT_PCM_I16) {
        LOGW("audio", "AAudio format mismatch (rate=%d ch=%d fmt=%d); falling back to SDL2 audio",
             static_cast<int>(rate), static_cast<int>(ch), static_cast<int>(fmt));
        api_.close(stream);
        recovery_.latch_fallback();
        return false;
    }

    const int32_t raw_burst = api_.get_frames_per_burst(stream);
    const int32_t cap = api_.get_buffer_capacity_in_frames(stream);
    const int32_t init_xruns = api_.get_xrun_count(stream);
    const int32_t target_buf = tuner_.configure(raw_burst, cap, init_xruns, now_ms);
    const aaudio_result_t set_rc = api_.set_buffer_size_in_frames(stream, target_buf);
    const int32_t actual_buf =
        set_rc > 0 ? static_cast<int32_t>(set_rc) : api_.get_buffer_size_in_frames(stream);
    tuner_.note_actual_buffer_size(actual_buf);
    device_buffer_frames_ = actual_buf > 0 ? actual_buf : target_buf;

    rc = api_.request_start(stream);
    if (rc != AAUDIO_OK) {
        LOGW("audio", "AAudioStream_requestStart failed (%d: %s)", static_cast<int>(rc),
             result_to_text(rc));
        api_.close(stream);
        recovery_.on_open_failure(now_ms);
        return false;
    }

    stream_ = stream;
    last_xrun_poll_ms_ = now_ms;
    recovery_.on_open_success(now_ms);

    const int32_t perf =
        api_.get_performance_mode ? static_cast<int32_t>(api_.get_performance_mode(stream_)) : -1;
    const int32_t sharing =
        api_.get_sharing_mode ? static_cast<int32_t>(api_.get_sharing_mode(stream_)) : -1;
    LOGI("audio",
         "Android AAudio opened (48000 Hz, 2 ch, burst=%d, buf=%d/%d frames, perf=%d, sharing=%d)",
         static_cast<int>(tuner_.burst_frames()), static_cast<int>(device_buffer_frames_),
         static_cast<int>(cap), static_cast<int>(perf), static_cast<int>(sharing));
    return true;
}

void AndroidAAudioSink::poll_xrun_tuning(int64_t now_ms, FeedTimingCounter *buffer_query_timing) {
    if (!stream_) return;
    const int32_t xruns =
        buffer_query_timing
            ? timed_debug_call(*buffer_query_timing, [&] { return api_.get_xrun_count(stream_); })
            : api_.get_xrun_count(stream_);
    const int32_t next_buf = tuner_.on_xrun_sample(xruns, now_ms);
    if (next_buf <= 0) return;

    const aaudio_result_t set_rc = api_.set_buffer_size_in_frames(stream_, next_buf);
    const int32_t actual =
        set_rc > 0 ? static_cast<int32_t>(set_rc) : api_.get_buffer_size_in_frames(stream_);
    if (actual > 0) {
        tuner_.note_actual_buffer_size(actual);
        device_buffer_frames_ = actual;
    }
    LOGI("audio", "Android AAudio xruns=%d; tuned buffer to %d frames (requested %d)",
         static_cast<int>(xruns), static_cast<int>(device_buffer_frames_),
         static_cast<int>(next_buf));
}

AAudioPushOutcome AndroidAAudioSink::push_pcm(const int16_t *pcm, int frames_per_channel,
                                              int target_ms, int64_t now_ms,
                                              FeedTimingCounter *buffer_query_timing) {
    AAudioPushOutcome out;
    if (!pcm || frames_per_channel <= 0) {
        out.status = AAudioPushOutcome::Status::Error;
        return out;
    }

    if (disconnect_pending_.exchange(false, std::memory_order_acq_rel)) {
        const auto err = static_cast<aaudio_result_t>(pending_error_.load(std::memory_order_relaxed));
        LOGW("audio", "Android AAudio stream error (%d: %s); closing off-callback",
             static_cast<int>(err), result_to_text(err));
        stop_and_close_stream();
        engine_->reset();
        if (!recovery_.on_disconnect(now_ms)) {
            LOGW("audio", "Android AAudio reopen attempts exhausted; falling back to SDL2 audio");
            out.status = AAudioPushOutcome::Status::FallbackToSdl;
            return out;
        }
    }

    if (!eligible()) {
        out.status = AAudioPushOutcome::Status::FallbackToSdl;
        return out;
    }

    if (!stream_) {
        if (!recovery_.can_attempt_open(now_ms)) {
            out.status = AAudioPushOutcome::Status::BackoffSkip;
            out.frames_dropped = static_cast<uint32_t>(frames_per_channel);
            return out;
        }
        if (!open_stream(now_ms)) {
            if (recovery_.fallback_latched()) {
                out.status = AAudioPushOutcome::Status::FallbackToSdl;
            } else {
                out.status = AAudioPushOutcome::Status::BackoffSkip;
                out.frames_dropped = static_cast<uint32_t>(frames_per_channel);
            }
            return out;
        }
    }

    recovery_.on_stable_playback(now_ms);
    const AudioPushResult push_res = engine_->push_pcm(pcm, frames_per_channel, target_ms);
    const uint32_t trimmed = engine_->take_trimmed_frames();

    if (now_ms - last_xrun_poll_ms_ >= kXRunPollIntervalMs) {
        last_xrun_poll_ms_ = now_ms;
        poll_xrun_tuning(now_ms, buffer_query_timing);
    }

    const uint32_t dev_frames = static_cast<uint32_t>(std::max<int32_t>(0, device_buffer_frames_));
    const uint32_t total_frames = push_res.queued_frames_after + dev_frames;

    out.status = AAudioPushOutcome::Status::Pushed;
    out.frames_pushed = push_res.frames_pushed;
    out.frames_dropped = push_res.frames_dropped + trimmed;
    out.total_queued_bytes =
        total_frames * AudioCallbackEngine::kChannels * static_cast<uint32_t>(sizeof(int16_t));
    out.has_buffer_sample = true;
    return out;
}

void AndroidAAudioSink::on_background() {
    stop_and_close_stream();
    engine_->reset();
    tuner_.reset();
    recovery_.on_background_close();
}

void AndroidAAudioSink::reset_stream() {
    stop_and_close_stream();
    engine_->reset();
    tuner_.reset();
}

void AndroidAAudioSink::close() {
    stop_and_close_stream();
    if (engine_) engine_->reset();
    tuner_.reset();
    recovery_.reset();
}

aaudio_data_callback_result_t AndroidAAudioSink::data_callback(AAudioStream * /*stream*/,
                                                               void *user_data, void *audio_data,
                                                               int32_t num_frames) {
    // Real-time thread: zero locks, allocations, logging, I/O, or AAudio lifecycle calls.
    auto *engine = static_cast<AudioCallbackEngine *>(user_data);
    if (!engine || !audio_data || num_frames <= 0) return AAUDIO_CALLBACK_RESULT_CONTINUE;
    engine->render_callback(static_cast<int16_t *>(audio_data), num_frames);
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

void AndroidAAudioSink::error_callback(AAudioStream * /*stream*/, void *user_data,
                                       aaudio_result_t error) {
    // NDK contract: never call close/requestStop/requestPause/waitForStateChange from errorCallback.
    auto *self = static_cast<AndroidAAudioSink *>(user_data);
    if (!self) return;
    self->pending_error_.store(static_cast<int32_t>(error), std::memory_order_relaxed);
    self->disconnect_pending_.store(true, std::memory_order_release);
}

}  // namespace xs::android

#endif  // defined(__ANDROID__)
