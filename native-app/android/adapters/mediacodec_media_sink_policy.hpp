// Pure MediaCodec media sink policy: H.264 Annex-B SPS/PPS CSD extraction, keyframe/epoch
// gating, PiP display-area clamping and bounded decoder error recovery.
// Pure C++17: host-testable without Android NDK or JNI headers.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace xs::android {

struct H264Csd {
    std::vector<uint8_t> sps;
    std::vector<uint8_t> pps;

    bool valid() const { return !sps.empty() && !pps.empty(); }
    bool operator==(const H264Csd &other) const { return sps == other.sps && pps == other.pps; }
    bool operator!=(const H264Csd &other) const { return !(*this == other); }
};

// Extracts SPS (NAL 7) and PPS (NAL 8) from an Annex-B H.264 access unit, normalized with
// 4-byte 00 00 00 01 start codes for AMediaFormat csd-0 / csd-1.
H264Csd extract_h264_csd(const uint8_t *data, size_t size);
bool annex_b_has_idr(const uint8_t *data, size_t size);

enum class VideoAspectMode : int {
    Fit = 0,
    Stretch = 1,
};

struct VideoDisplayRect {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
    bool fullscreen = true;
};

// Maps a logical 1920x1080 display area into physical Android container coordinates. Fullscreen
// honors Fit (centered 16:9 with pure black bars) vs Stretch (full container); PiP always maps
// into the exact 16:9 UI logical viewport regardless of aspect_mode.
VideoDisplayRect clamp_display_rect(int logical_x, int logical_y, int logical_w, int logical_h,
                                    int surface_w, int surface_h,
                                    VideoAspectMode aspect_mode = VideoAspectMode::Fit);

struct MediaCodecConfigureAttempt {
    const char *label = "";
    bool set_max_input_size = true;
    bool set_low_latency = false;
};

// Ordered AMediaCodec_configure() fallback tiers for the given Android API level:
//  - API 30+: full + low-latency -> full (no low-latency) -> minimal (no MAX_INPUT_SIZE)
//  - API 21-29: full -> minimal
std::vector<MediaCodecConfigureAttempt> mediacodec_configure_attempts(int api_level);

enum class DequeueInputResult : uint8_t {
    BufferReady,
    TryAgainLater,
    Error,
};

// Classifies AMediaCodec_dequeueInputBuffer() returns (only TRY_AGAIN_LATER is transient).
DequeueInputResult classify_dequeue_input_result(int64_t index, int64_t try_again_later_code = -1);

enum class MediaCodecVideoDecision : uint8_t {
    Accept,
    NeedConfigure,
    DropEpoch,
    DropBackground,
    DropNoSurface,
    DropGate,
};

struct MediaCodecVideoOffer {
    MediaCodecVideoDecision decision = MediaCodecVideoDecision::DropGate;
    int64_t pts_us = 0;
    bool csd_changed = false;
};

class MediaCodecSinkPolicy {
public:
    static constexpr int kVideoClockHz = 90000;
    static constexpr int64_t kMinFrameDeltaUs = 4166;    // 240 fps ceiling
    static constexpr int64_t kMaxFrameDeltaUs = 500000;  // 2 fps floor
    static constexpr int kMaxConsecutiveErrors = 8;
    static constexpr uint64_t kCounterCap = 1000000000ull;

    MediaCodecSinkPolicy();

    void reset();
    void set_feed_epoch(uint64_t epoch);
    void set_background(bool background);
    void set_video_info(int width, int height, int fps);
    void set_surface_ready(bool ready);
    void note_surface_replaced();

    void note_decoder_configured(const H264Csd &csd);
    void note_decoder_unconfigured();
    void note_video_success();
    // Returns true when transient recovery should reset/recreate the decoder; marks fatal
    // once consecutive errors reach kMaxConsecutiveErrors.
    bool note_decoder_error();

    MediaCodecVideoOffer offer_video(uint64_t feed_epoch, bool keyframe, uint32_t rtp_ts,
                                     const H264Csd &frame_csd);

    bool take_keyframe_request();

    bool feed_epoch_current(uint64_t epoch) const { return epoch == feed_epoch_; }
    bool background() const { return background_; }
    bool surface_ready() const { return surface_ready_; }
    bool decoder_configured() const { return decoder_configured_; }
    bool awaiting_keyframe() const { return await_keyframe_; }
    bool keyframe_request_pending() const { return need_keyframe_; }
    bool fatal() const { return fatal_; }
    int consecutive_errors() const { return consecutive_errors_; }
    const H264Csd &active_csd() const { return active_csd_; }

    uint64_t video_fed() const { return video_fed_; }
    uint64_t video_errors() const { return video_errors_; }
    uint64_t video_dropped_epoch() const { return video_dropped_epoch_; }
    uint64_t video_dropped_background() const { return video_dropped_background_; }
    uint64_t video_dropped_no_surface() const { return video_dropped_no_surface_; }
    uint64_t video_dropped_gate() const { return video_dropped_gate_; }
    uint64_t video_resync_requests() const { return video_resync_requests_; }

    static void add_bounded(uint64_t &value, uint64_t delta, uint64_t cap = kCounterCap);

private:
    void arm_keyframe_request();
    int64_t advance_pts_us(uint32_t rtp_ts);

    uint64_t feed_epoch_ = 0;
    bool background_ = false;
    bool surface_ready_ = false;
    bool decoder_configured_ = false;
    bool await_keyframe_ = true;
    bool need_keyframe_ = false;
    bool fatal_ = false;
    int consecutive_errors_ = 0;
    H264Csd active_csd_;

    int64_t video_next_pts_us_ = 0;
    int64_t video_fallback_delta_us_ = 16667;
    int64_t video_last_delta_us_ = 16667;
    bool have_video_rtp_ = false;
    uint32_t video_last_rtp_ = 0;

    uint64_t video_fed_ = 0;
    uint64_t video_errors_ = 0;
    uint64_t video_dropped_epoch_ = 0;
    uint64_t video_dropped_background_ = 0;
    uint64_t video_dropped_no_surface_ = 0;
    uint64_t video_dropped_gate_ = 0;
    uint64_t video_resync_requests_ = 0;
};

}  // namespace xs::android
