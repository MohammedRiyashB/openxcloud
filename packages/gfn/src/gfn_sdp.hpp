// GFN SDP preparation, answer alignment and the auxiliary NVST SDP document.
#pragma once

#include <string>

namespace xs::gfn {

struct GfnSdpSettings {
    int width = 1280;
    int height = 720;
    int fps = 60;
    unsigned bitrate_kbps = 12000;
};

std::string prepare_offer_sdp(const std::string &offer_sdp,
                              const std::string &signaling_url,
                              const std::string &media_ip_hint);
std::string adapt_answer_sdp(const std::string &answer_sdp,
                             const std::string &offer_sdp,
                             const GfnSdpSettings &settings);
std::string build_nvst_sdp(const std::string &answer_sdp,
                           const GfnSdpSettings &settings,
                           int partial_reliable_threshold_ms = 16,
                           unsigned hid_device_mask = 0xffffffffu,
                           unsigned partial_reliable_gamepad_mask = 0x0fu,
                           unsigned partial_reliable_hid_mask = 0xffffffffu);

}  // namespace xs::gfn
