#include "android/adapters/mediacodec_media_sink_policy.hpp"

#include <algorithm>
#include <cmath>

namespace xs::android {

namespace {

bool find_start_code(const uint8_t *data, size_t size, size_t from, size_t &code_pos, size_t &payload_pos) {
    for (size_t i = from; i + 2 < size; ++i) {
        if (data[i] != 0 || data[i + 1] != 0) continue;
        if (data[i + 2] == 1) {
            code_pos = i;
            payload_pos = i + 3;
            return true;
        }
        if (i + 3 < size && data[i + 2] == 0 && data[i + 3] == 1) {
            code_pos = i;
            payload_pos = i + 4;
            return true;
        }
    }
    return false;
}

std::vector<uint8_t> make_annex_b_nal(const uint8_t *payload, size_t len) {
    std::vector<uint8_t> out;
    out.reserve(4 + len);
    out.push_back(0x00);
    out.push_back(0x00);
    out.push_back(0x00);
    out.push_back(0x01);
    out.insert(out.end(), payload, payload + len);
    return out;
}

}  // namespace

H264Csd extract_h264_csd(const uint8_t *data, size_t size) {
    H264Csd csd;
    if (!data || size < 4) return csd;
    size_t code_pos = 0;
    size_t payload = 0;
    if (!find_start_code(data, size, 0, code_pos, payload)) return csd;
    while (payload < size) {
        size_t next_code = 0;
        size_t next_payload = 0;
        const bool has_next = find_start_code(data, size, payload, next_code, next_payload);
        const size_t end = has_next ? next_code : size;
        if (end > payload) {
            const uint8_t nal_type = data[payload] & 0x1fu;
            if (nal_type == 7 && csd.sps.empty()) {
                csd.sps = make_annex_b_nal(data + payload, end - payload);
            } else if (nal_type == 8 && csd.pps.empty()) {
                csd.pps = make_annex_b_nal(data + payload, end - payload);
            }
            if (csd.valid()) break;
        }
        if (!has_next) break;
        payload = next_payload;
    }
    return csd;
}

bool annex_b_has_idr(const uint8_t *data, size_t size) {
    if (!data || size < 4) return false;
    size_t code_pos = 0;
    size_t payload = 0;
    if (!find_start_code(data, size, 0, code_pos, payload)) return false;
    while (payload < size) {
        const uint8_t nal_type = data[payload] & 0x1fu;
        if (nal_type == 5) return true;
        size_t next_code = 0;
        size_t next_payload = 0;
        if (!find_start_code(data, size, payload, next_code, next_payload)) break;
        payload = next_payload;
    }
    return false;
}

VideoDisplayRect clamp_display_rect(int logical_x, int logical_y, int logical_w, int logical_h,
                                    int surface_w, int surface_h, VideoAspectMode aspect_mode,
                                    int canvas_w, int canvas_h) {
    VideoDisplayRect out;
    if (surface_w <= 0 || surface_h <= 0) {
        out.fullscreen = true;
        return out;
    }
    const int cw_i = canvas_w > 0 ? canvas_w : 1920;
    const int ch_i = canvas_h > 0 ? canvas_h : 1080;
    const double cw = static_cast<double>(cw_i);
    const double ch = static_cast<double>(ch_i);
    const bool is_fullscreen =
        (logical_w <= 0 || logical_h <= 0 ||
         (logical_x <= 0 && logical_y <= 0 && logical_w >= cw_i && logical_h >= ch_i));
    if (is_fullscreen) {
        if (aspect_mode == VideoAspectMode::Stretch) {
            out.x = 0;
            out.y = 0;
            out.w = surface_w;
            out.h = surface_h;
            out.fullscreen = true;
            return out;
        }
        const double scale =
            std::min(static_cast<double>(surface_w) / 1920.0, static_cast<double>(surface_h) / 1080.0);
        const int w = std::clamp(static_cast<int>(std::lround(1920.0 * scale)), 1, surface_w);
        const int h = std::clamp(static_cast<int>(std::lround(1080.0 * scale)), 1, surface_h);
        out.x = (surface_w - w) / 2;
        out.y = (surface_h - h) / 2;
        out.w = w;
        out.h = h;
        out.fullscreen = true;
        return out;
    }

    // Match SDL_RenderSetLogicalSize(canvas_w, canvas_h) viewport scaling inside the container.
    const double scale_x = static_cast<double>(surface_w) / cw;
    const double scale_y = static_cast<double>(surface_h) / ch;
    const double scale = std::min(scale_x, scale_y);
    const double view_w = cw * scale;
    const double view_h = ch * scale;
    const double off_x = (static_cast<double>(surface_w) - view_w) * 0.5;
    const double off_y = (static_cast<double>(surface_h) - view_h) * 0.5;

    const int x0 = std::clamp(static_cast<int>(std::lround(off_x + logical_x * scale)), 0, surface_w);
    const int y0 = std::clamp(static_cast<int>(std::lround(off_y + logical_y * scale)), 0, surface_h);
    const int x1 = std::clamp(static_cast<int>(std::lround(off_x + (logical_x + logical_w) * scale)), x0, surface_w);
    const int y1 = std::clamp(static_cast<int>(std::lround(off_y + (logical_y + logical_h) * scale)), y0, surface_h);

    out.x = x0;
    out.y = y0;
    out.w = std::max(1, x1 - x0);
    out.h = std::max(1, y1 - y0);
    if (out.x + out.w > surface_w) out.x = std::max(0, surface_w - out.w);
    if (out.y + out.h > surface_h) out.y = std::max(0, surface_h - out.h);
    out.fullscreen = (out.x == 0 && out.y == 0 && out.w >= surface_w && out.h >= surface_h);
    return out;
}

std::vector<MediaCodecConfigureAttempt> mediacodec_configure_attempts(int api_level) {
    std::vector<MediaCodecConfigureAttempt> attempts;
    attempts.reserve(api_level >= 30 ? 3u : 2u);
    if (api_level >= 30) {
        attempts.push_back({"full+low-latency", true, true});
    }
    attempts.push_back({"full", true, false});
    attempts.push_back({"minimal", false, false});
    return attempts;
}

DequeueInputResult classify_dequeue_input_result(int64_t index, int64_t try_again_later_code) {
    if (index >= 0) return DequeueInputResult::BufferReady;
    if (index == try_again_later_code) return DequeueInputResult::TryAgainLater;
    return DequeueInputResult::Error;
}

int clamp_audio_target_ms(int target_ms) {
    return std::clamp(target_ms, MediaCodecSinkPolicy::kMinAudioTargetMs,
                      MediaCodecSinkPolicy::kMaxAudioTargetMs);
}

AudioQueueThresholds audio_queue_thresholds(int target_ms, int sample_rate, int channels,
                                            uint32_t device_buffer_bytes) {
    const int clamped_ms = clamp_audio_target_ms(target_ms);
    const int drop_ms = std::max(clamped_ms + MediaCodecSinkPolicy::kAudioDropMarginMs, clamped_ms * 2);
    const int clear_ms = std::max({drop_ms + MediaCodecSinkPolicy::kAudioClearGapMs,
                                   clamped_ms * MediaCodecSinkPolicy::kAudioClearBacklogMultiplier,
                                   MediaCodecSinkPolicy::kMinAudioClearBacklogMs});
    const uint64_t bytes_per_ms =
        (sample_rate > 0 && channels > 0)
            ? (static_cast<uint64_t>(sample_rate) / 1000u) * static_cast<uint64_t>(channels) * sizeof(int16_t)
            : 0u;
    const uint64_t base_prefill =
        bytes_per_ms * static_cast<uint64_t>(std::min(clamped_ms, MediaCodecSinkPolicy::kAudioPrefillMaxMs));
    uint64_t prefill = base_prefill;
    if (device_buffer_bytes > 0) {
        const uint64_t device = std::min<uint64_t>(
            device_buffer_bytes, bytes_per_ms * static_cast<uint64_t>(MediaCodecSinkPolicy::kAudioDeviceMaxMs));
        prefill = std::max(base_prefill,
                           device + bytes_per_ms * static_cast<uint64_t>(MediaCodecSinkPolicy::kAudioOpusFrameMs));
    }
    const uint64_t drop = std::max(bytes_per_ms * static_cast<uint64_t>(drop_ms),
                                   prefill + bytes_per_ms * static_cast<uint64_t>(MediaCodecSinkPolicy::kAudioDropMarginMs));
    const uint64_t clear = std::max(bytes_per_ms * static_cast<uint64_t>(clear_ms),
                                    drop + bytes_per_ms * static_cast<uint64_t>(MediaCodecSinkPolicy::kAudioClearGapMs));
    AudioQueueThresholds out;
    out.target_bytes = static_cast<uint32_t>(bytes_per_ms * static_cast<uint64_t>(clamped_ms));
    out.prefill_bytes = static_cast<uint32_t>(prefill);
    out.drop_watermark_bytes = static_cast<uint32_t>(drop);
    out.clear_backlog_bytes = static_cast<uint32_t>(clear);
    return out;
}

AudioQueueDecision classify_audio_queue(uint32_t queued_bytes, int target_ms, int sample_rate, int channels,
                                        uint32_t device_buffer_bytes) {
    const AudioQueueThresholds th = audio_queue_thresholds(target_ms, sample_rate, channels, device_buffer_bytes);
    if (queued_bytes > th.clear_backlog_bytes) return AudioQueueDecision::ClearAndQueue;
    if (queued_bytes > th.drop_watermark_bytes) return AudioQueueDecision::DropIncoming;
    return AudioQueueDecision::Queue;
}

uint32_t audio_prefill_bytes(int target_ms, int sample_rate, int channels, uint32_t device_buffer_bytes) {
    return audio_queue_thresholds(target_ms, sample_rate, channels, device_buffer_bytes).prefill_bytes;
}

bool audio_prefill_reached(uint32_t queued_bytes, int target_ms, int sample_rate, int channels,
                           uint32_t device_buffer_bytes) {
    const uint32_t need = audio_prefill_bytes(target_ms, sample_rate, channels, device_buffer_bytes);
    return need > 0 && queued_bytes >= need;
}

void apply_pcm_fade_in(int16_t *pcm, int frames_per_channel, int channels, int fade_frames) {
    if (!pcm || frames_per_channel <= 0 || channels <= 0 || fade_frames <= 0) return;
    const int ramp = std::min(frames_per_channel, fade_frames);
    for (int f = 0; f < ramp; ++f) {
        for (int c = 0; c < channels; ++c) {
            int16_t &s = pcm[static_cast<size_t>(f) * static_cast<size_t>(channels) + static_cast<size_t>(c)];
            s = static_cast<int16_t>(static_cast<int32_t>(s) * f / fade_frames);
        }
    }
}

MediaCodecSinkPolicy::MediaCodecSinkPolicy() { reset(); }

void MediaCodecSinkPolicy::reset() {
    feed_epoch_ = 0;
    background_ = false;
    surface_ready_ = false;
    decoder_configured_ = false;
    await_keyframe_ = true;
    need_keyframe_ = false;
    audio_reset_pending_ = false;
    fatal_ = false;
    consecutive_errors_ = 0;
    consecutive_audio_drops_ = 0;
    active_csd_ = {};
    video_next_pts_us_ = 0;
    video_fallback_delta_us_ = 16667;
    video_last_delta_us_ = 16667;
    have_video_rtp_ = false;
    video_last_rtp_ = 0;
    video_fed_ = 0;
    video_errors_ = 0;
    video_dropped_epoch_ = 0;
    video_dropped_background_ = 0;
    video_dropped_no_surface_ = 0;
    video_dropped_gate_ = 0;
    video_dropped_input_ = 0;
    video_resync_requests_ = 0;
}

void MediaCodecSinkPolicy::set_feed_epoch(uint64_t epoch) {
    if (epoch == feed_epoch_) return;
    feed_epoch_ = epoch;
    await_keyframe_ = true;
    consecutive_audio_drops_ = 0;
}

void MediaCodecSinkPolicy::set_background(bool background) {
    if (background == background_) return;
    background_ = background;
    await_keyframe_ = true;
    consecutive_audio_drops_ = 0;
    if (!background) {
        arm_keyframe_request();
        audio_reset_pending_ = true;
    }
}

void MediaCodecSinkPolicy::set_video_info(int width, int height, int fps) {
    (void)width;
    (void)height;
    const int64_t delta = fps > 0 ? static_cast<int64_t>(std::llround(1000000.0 / static_cast<double>(fps))) : 16667;
    video_fallback_delta_us_ = std::clamp(delta, kMinFrameDeltaUs, kMaxFrameDeltaUs);
    if (!have_video_rtp_) video_last_delta_us_ = video_fallback_delta_us_;
}

void MediaCodecSinkPolicy::set_surface_ready(bool ready) {
    if (ready == surface_ready_) return;
    surface_ready_ = ready;
    if (!ready) {
        decoder_configured_ = false;
        await_keyframe_ = true;
    } else if (!background_) {
        await_keyframe_ = true;
        arm_keyframe_request();
    }
}

void MediaCodecSinkPolicy::note_surface_replaced() {
    surface_ready_ = true;
    decoder_configured_ = false;
    await_keyframe_ = true;
    arm_keyframe_request();
}

void MediaCodecSinkPolicy::note_decoder_configured(const H264Csd &csd) {
    decoder_configured_ = true;
    active_csd_ = csd;
}

void MediaCodecSinkPolicy::note_decoder_unconfigured() {
    decoder_configured_ = false;
    await_keyframe_ = true;
}

void MediaCodecSinkPolicy::note_video_fed() {
    await_keyframe_ = false;
    need_keyframe_ = false;
    add_bounded(video_fed_, 1);
}

void MediaCodecSinkPolicy::note_video_input_dropped() {
    await_keyframe_ = true;
    arm_keyframe_request();
    add_bounded(video_dropped_input_, 1);
}

void MediaCodecSinkPolicy::note_video_success() { consecutive_errors_ = 0; }

bool MediaCodecSinkPolicy::note_decoder_error() {
    decoder_configured_ = false;
    await_keyframe_ = true;
    add_bounded(video_errors_, 1);
    ++consecutive_errors_;
    if (consecutive_errors_ >= kMaxConsecutiveErrors) {
        fatal_ = true;
        need_keyframe_ = false;
        return false;
    }
    arm_keyframe_request();
    return true;
}

MediaCodecVideoOffer MediaCodecSinkPolicy::offer_video(uint64_t feed_epoch, bool keyframe, uint32_t rtp_ts,
                                                       const H264Csd &frame_csd) {
    MediaCodecVideoOffer out;
    if (!feed_epoch_current(feed_epoch)) {
        add_bounded(video_dropped_epoch_, 1);
        out.decision = MediaCodecVideoDecision::DropEpoch;
        return out;
    }
    if (background_) {
        await_keyframe_ = true;
        add_bounded(video_dropped_background_, 1);
        out.decision = MediaCodecVideoDecision::DropBackground;
        return out;
    }
    if (!surface_ready_) {
        add_bounded(video_dropped_no_surface_, 1);
        out.decision = MediaCodecVideoDecision::DropNoSurface;
        return out;
    }

    const bool csd_changed = frame_csd.valid() && frame_csd != active_csd_;
    if (!decoder_configured_ || csd_changed) {
        if (!keyframe || !frame_csd.valid()) {
            await_keyframe_ = true;
            arm_keyframe_request();
            add_bounded(video_dropped_gate_, 1);
            out.decision = MediaCodecVideoDecision::DropGate;
            return out;
        }
        out.decision = MediaCodecVideoDecision::NeedConfigure;
        out.csd_changed = csd_changed;
        out.pts_us = advance_pts_us(rtp_ts);
        return out;
    }

    if (await_keyframe_ && !keyframe) {
        arm_keyframe_request();
        add_bounded(video_dropped_gate_, 1);
        out.decision = MediaCodecVideoDecision::DropGate;
        return out;
    }

    out.decision = MediaCodecVideoDecision::Accept;
    out.pts_us = advance_pts_us(rtp_ts);
    return out;
}

bool MediaCodecSinkPolicy::take_keyframe_request() {
    if (background_ || fatal_) {
        need_keyframe_ = false;
        return false;
    }
    if (!need_keyframe_) return false;
    need_keyframe_ = false;
    return true;
}

bool MediaCodecSinkPolicy::take_audio_reset_pending() {
    if (!audio_reset_pending_) return false;
    audio_reset_pending_ = false;
    return true;
}

AudioQueueDecision MediaCodecSinkPolicy::classify_audio_queue_step(uint32_t queued_bytes, int target_ms,
                                                                   int sample_rate, int channels,
                                                                   uint32_t device_buffer_bytes) {
    const AudioQueueDecision raw =
        classify_audio_queue(queued_bytes, target_ms, sample_rate, channels, device_buffer_bytes);
    if (raw == AudioQueueDecision::DropIncoming) {
        ++consecutive_audio_drops_;
        if (consecutive_audio_drops_ >= kMaxConsecutiveAudioDrops) {
            consecutive_audio_drops_ = 0;
            return AudioQueueDecision::ClearAndQueue;
        }
        return AudioQueueDecision::DropIncoming;
    }
    consecutive_audio_drops_ = 0;
    return raw;
}

void MediaCodecSinkPolicy::add_bounded(uint64_t &value, uint64_t delta, uint64_t cap) {
    if (value >= cap) {
        value = cap;
        return;
    }
    const uint64_t room = cap - value;
    value = delta >= room ? cap : value + delta;
}

void MediaCodecSinkPolicy::arm_keyframe_request() {
    if (background_ || fatal_) return;
    if (!need_keyframe_) {
        need_keyframe_ = true;
        add_bounded(video_resync_requests_, 1);
    }
}

int64_t MediaCodecSinkPolicy::advance_pts_us(uint32_t rtp_ts) {
    int64_t delta_us = video_fallback_delta_us_;
    if (!have_video_rtp_) {
        have_video_rtp_ = true;
        video_last_rtp_ = rtp_ts;
    } else {
        const int32_t rtp_delta = static_cast<int32_t>(rtp_ts - video_last_rtp_);
        if (rtp_delta > 0) {
            video_last_rtp_ = rtp_ts;
            const double us = (static_cast<double>(rtp_delta) * 1000000.0) / static_cast<double>(kVideoClockHz);
            delta_us = std::clamp(static_cast<int64_t>(std::llround(us)), kMinFrameDeltaUs, kMaxFrameDeltaUs);
        } else {
            delta_us = video_last_delta_us_;
        }
    }
    video_last_delta_us_ = delta_us;
    const int64_t pts = video_next_pts_us_;
    video_next_pts_us_ += delta_us;
    return pts;
}

}  // namespace xs::android
