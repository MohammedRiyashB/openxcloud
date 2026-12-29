// Receive-thread endpoint for audio RTP/RTCP: pause-gates traffic, tracks StreamPauseControl's
// 32-bit pause generation so RTCP resets reliably even when zero packets arrive while paused,
// drives RFC 3550 audio Receiver Reports via RtcpFeedbackHandler, and enqueues raw audio RTP
// packets for the dedicated audio media worker.
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <utility>

#include <rtc/rtc.hpp>

#include "adapters/transport/webrtc/rtcp_feedback_handler.hpp"
#include "adapters/transport/webrtc/stream_pause_control.hpp"
#include "core/application/media_policy.hpp"

namespace xs {

class AudioRtpHandoff final : public rtc::MediaHandler {
public:
    using Callback = std::function<void(rtc::message_ptr)>;

    AudioRtpHandoff(const StreamPauseControl &control, std::shared_ptr<RtcpFeedbackHandler> rtcp,
                    Callback on_packet)
        : control_(control),
          rtcp_(std::move(rtcp)),
          observed_pause_gen_(control.pause_generation()),
          on_packet_(std::move(on_packet)) {}

    void media(const rtc::Description::Media &desc) override {
        if (rtcp_) rtcp_->media(desc);
    }

    void incoming(rtc::message_vector &messages, const rtc::message_callback &send) override {
        if (!application::media_pipeline_allowed(control_.paused())) {
            const uint32_t gen = control_.pause_generation();
            if (rtcp_ && observed_pause_gen_.exchange(gen, std::memory_order_acq_rel) != gen) {
                rtcp_->reset();
            }
            messages.clear();
            return;
        }
        const uint32_t gen = control_.pause_generation();
        if (rtcp_ && observed_pause_gen_.exchange(gen, std::memory_order_acq_rel) != gen) {
            rtcp_->reset();
        }
        if (rtcp_) rtcp_->incoming(messages, send);
        for (auto &message : messages) {
            if (!message || message->type != rtc::Message::Binary) continue;
            if (on_packet_) on_packet_(std::move(message));
        }
        messages.clear();
    }

private:
    const StreamPauseControl &control_;
    std::shared_ptr<RtcpFeedbackHandler> rtcp_;
    std::atomic<uint32_t> observed_pause_gen_{0};
    Callback on_packet_;
};

}  // namespace xs
