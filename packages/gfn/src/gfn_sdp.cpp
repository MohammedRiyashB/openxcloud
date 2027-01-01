#include "gfn_sdp.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace xs::gfn {
namespace {

std::vector<std::string> split_lines(const std::string &sdp) {
    std::vector<std::string> lines;
    size_t start = 0;
    while (start < sdp.size()) {
        size_t end = sdp.find('\n', start);
        std::string line = sdp.substr(start, end == std::string::npos ? std::string::npos : end - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(std::move(line));
        if (end == std::string::npos) break;
        start = end + 1;
    }
    return lines;
}

std::string join_lines(const std::vector<std::string> &lines) {
    std::string out;
    for (const auto &line : lines) out += line + "\r\n";
    return out;
}

std::string value_for_prefix(const std::string &sdp, const std::string &prefix) {
    for (const auto &line : split_lines(sdp))
        if (line.compare(0, prefix.size(), prefix) == 0) return line.substr(prefix.size());
    return {};
}

std::string signaling_host(std::string url) {
    const size_t scheme = url.find("://");
    const size_t start = scheme == std::string::npos ? 0 : scheme + 3;
    const size_t end = url.find_first_of("/:?#", start);
    std::string host = url.substr(start, end == std::string::npos ? std::string::npos : end - start);
    if (host.size() > 2 && host.front() == '[' && host.back() == ']')
        host = host.substr(1, host.size() - 2);
    if (host.find('-') != std::string::npos) {
        int octets[4] = {-1, -1, -1, -1};
        size_t pos = 0;
        bool valid = true;
        for (int i = 0; i < 4; ++i) {
            if (pos >= host.size() || !std::isdigit(static_cast<unsigned char>(host[pos]))) {
                valid = false; break;
            }
            int value = 0;
            while (pos < host.size() && std::isdigit(static_cast<unsigned char>(host[pos]))) {
                value = value * 10 + (host[pos++] - '0');
                if (value > 255) { valid = false; break; }
            }
            octets[i] = value;
            if (i < 3) {
                if (pos >= host.size() || host[pos++] != '-') { valid = false; break; }
            }
        }
        if (valid && pos == host.size())
            host = std::to_string(octets[0]) + "." + std::to_string(octets[1]) + "." +
                   std::to_string(octets[2]) + "." + std::to_string(octets[3]);
    }
    return host;
}

std::string media_kind(const std::string &mline) {
    if (mline.compare(0, 8, "m=video ") == 0) return "video";
    if (mline.compare(0, 8, "m=audio ") == 0) return "audio";
    if (mline.compare(0, 14, "m=application ") == 0) return "application";
    if (mline.compare(0, 6, "m=mic ") == 0) return "mic";
    return {};
}

struct Section {
    std::string kind;
    std::vector<std::string> lines;
};

std::string find_mid(const std::vector<Section> &sections, const std::string &kind) {
    for (const auto &section : sections) {
        if (section.kind != kind) continue;
        for (const auto &line : section.lines)
            if (line.compare(0, 6, "a=mid:") == 0) return line.substr(6);
    }
    return {};
}

std::string select_h264_payload(const std::string &sdp) {
    const auto lines = split_lines(sdp);
    bool in_video = false;
    std::vector<std::string> payloads;
    for (const auto &line : lines) {
        if (line.compare(0, 8, "m=video ") == 0) { in_video = true; continue; }
        if (!line.empty() && line[0] == 'm=') in_video = false;
        if (!in_video || line.compare(0, 9, "a=rtpmap:") != 0) continue;
        const size_t space = line.find(' ');
        if (space == std::string::npos || line.find("H264/", space + 1) != space + 1) continue;
        const std::string pt = line.substr(9, space - 9);
        payloads.push_back(pt);
    }
    for (const auto &pt : payloads) {
        for (const auto &line : lines) {
            const std::string prefix = "a=fmtp:" + pt;
            if (line.compare(0, prefix.size(), prefix) == 0 &&
                line.find("packetization-mode=1") != std::string::npos) return pt;
        }
    }
    return payloads.empty() ? std::string() : payloads.front();
}

}  // namespace

std::string prepare_offer_sdp(const std::string &offer_sdp,
                              const std::string &signaling_url,
                              const std::string &media_ip_hint) {
    std::string ip = media_ip_hint.empty() ? signaling_host(signaling_url) : media_ip_hint;
    if (ip.empty() || ip.find_first_of(" \r\n\\") != std::string::npos) return offer_sdp;
    std::string out = offer_sdp;
    size_t pos = 0;
    while ((pos = out.find("0.0.0.0", pos)) != std::string::npos) {
        out.replace(pos, 7, ip);
        pos += ip.size();
    }
    return out;
}

std::string adapt_answer_sdp(const std::string &answer_sdp,
                             const std::string &offer_sdp,
                             const GfnSdpSettings &settings) {
    auto answer_lines = split_lines(answer_sdp);
    std::vector<std::string> session;
    std::vector<Section> sections;
    for (const auto &line : answer_lines) {
        if (line.compare(0, 2, "m=") == 0) {
            sections.push_back({media_kind(line), {line}});
        } else if (sections.empty()) {
            session.push_back(line);
        } else {
            sections.back().lines.push_back(line);
        }
    }

    const auto offer_lines = split_lines(offer_sdp);
    std::vector<std::string> media_order;
    for (const auto &line : offer_lines) {
        const std::string kind = media_kind(line);
        if (!kind.empty()) media_order.push_back(kind);
    }
    for (auto &section : sections) {
        const std::string wanted_mid = find_mid([&] {
            std::vector<Section> tmp;
            for (const auto &line : offer_lines) {
                if (line.compare(0, 2, "m=") == 0) tmp.push_back({media_kind(line), {line}});
                else if (!tmp.empty()) tmp.back().lines.push_back(line);
            }
            return tmp;
        }(), section.kind);
        if (!wanted_mid.empty()) {
            bool replaced = false;
            for (auto &line : section.lines) {
                if (line.compare(0, 6, "a=mid:") == 0) {
                    line = "a=mid:" + wanted_mid;
                    replaced = true;
                    break;
                }
            }
            if (!replaced && section.lines.size() > 1) section.lines.insert(section.lines.begin() + 1, "a=mid:" + wanted_mid);
        }
        if (section.kind == "video") {
            for (auto &line : section.lines) {
                if (line == "a=sendrecv" || line == "a=sendonly") line = "a=recvonly";
            }
            if (settings.bitrate_kbps > 0) {
                auto connection = std::find_if(section.lines.begin(), section.lines.end(),
                    [](const std::string &line) { return line.compare(0, 4, "c=IN") == 0; });
                if (connection != section.lines.end()) {
                    const std::string bandwidth = "b=AS:" + std::to_string(settings.bitrate_kbps);
                    if (std::find(section.lines.begin(), section.lines.end(), bandwidth) == section.lines.end())
                        section.lines.insert(connection + 1, bandwidth);
                }
            }
        }
    }

    std::vector<Section> ordered;
    std::vector<bool> used(sections.size(), false);
    for (const auto &kind : media_order) {
        for (size_t i = 0; i < sections.size(); ++i) {
            if (!used[i] && sections[i].kind == kind) {
                ordered.push_back(sections[i]);
                used[i] = true;
                break;
            }
        }
    }
    for (size_t i = 0; i < sections.size(); ++i)
        if (!used[i]) ordered.push_back(sections[i]);

    std::vector<std::string> out = session;
    for (const auto &section : ordered)
        out.insert(out.end(), section.lines.begin(), section.lines.end());
    return join_lines(out);
}

std::string build_nvst_sdp(const std::string &answer_sdp,
                           const GfnSdpSettings &settings,
                           int partial_reliable_threshold_ms,
                           unsigned hid_device_mask,
                           unsigned partial_reliable_gamepad_mask,
                           unsigned partial_reliable_hid_mask) {
    const std::string ufrag = value_for_prefix(answer_sdp, "a=ice-ufrag:");
    const std::string password = value_for_prefix(answer_sdp, "a=ice-pwd:");
    const std::string fingerprint = value_for_prefix(answer_sdp, "a=fingerprint:sha-256 ");
    if (ufrag.empty() || password.empty() || fingerprint.empty()) return {};
    const int threshold = std::max(1, std::min(5000, partial_reliable_threshold_ms));
    const int width = std::max(320, std::min(3840, settings.width));
    const int height = std::max(240, std::min(2160, settings.height));
    const int fps = std::max(24, std::min(60, settings.fps));
    const unsigned bitrate = std::max(4000u, std::min(50000u, settings.bitrate_kbps));
    std::vector<std::string> lines = {
        "v=0",
        "o=SdpTest test_id_13 14 IN IPv4 127.0.0.1",
        "s=-",
        "t=0 0",
        "a=general.icePassword:" + password,
        "a=general.iceUserNameFragment:" + ufrag,
        "a=general.dtlsFingerprint:" + fingerprint,
        "m=video 0 RTP/AVP",
        "a=msid:fbc-video-0",
        "a=vqos.fec.rateDropWindow:10",
        "a=vqos.fec.minRequiredFecPackets:2",
        "a=vqos.fec.repairMinPercent:10",
        "a=vqos.fec.repairPercent:20",
        "a=vqos.fec.repairMaxPercent:40",
        "a=vqos.dynamicStreamingMode:0",
        "a=vqos.bllFec.enable:0",
        "a=vqos.drc.enable:0",
        "a=video.dx9EnableNv12:1",
        "a=video.dx9EnableHdr:1",
        "a=vqos.qpg.enable:1",
        "a=vqos.resControl.qp.qpg.featureSetting:7",
        "a=bwe.useOwdCongestionControl:1",
        "a=video.enableRtpNack:1",
        "a=vqos.bw.txRxLag.minFeedbackTxDeltaMs:200",
        "a=vqos.drc.bitrateIirFilterFactor:18",
        "a=video.packetSize:1140",
        "a=packetPacing.minNumPacketsPerGroup:3",
        "a=vqos.adjustStreamingFpsDuringOutOfFocus:1",
        "a=vqos.resControl.cpmRtc.ignoreOutOfFocusWindowState:1",
        "a=vqos.resControl.perfHistory.rtcIgnoreOutOfFocusWindowState:1",
        "a=vqos.resControl.cpmRtc.featureMask:0",
        "a=vqos.resControl.cpmRtc.enable:0",
        "a=vqos.resControl.cpmRtc.minResolutionPercent:100",
        "a=vqos.resControl.cpmRtc.resolutionChangeHoldonMs:999999",
        "a=packetPacing.numGroups:2",
        "a=packetPacing.maxDelayUs:4000",
        "a=packetPacing.minNumPacketsFrame:10",
        "a=video.rtpNackQueueLength:1024",
        "a=video.rtpNackQueueMaxPackets:512",
        "a=video.rtpNackMaxPacketCount:25",
        "a=video.clientViewportWd:" + std::to_string(width),
        "a=video.clientViewportHt:" + std::to_string(height),
        "a=video.maxFPS:" + std::to_string(fps),
        "a=video.initialBitrateKbps:" + std::to_string(bitrate),
        "a=video.initialPeakBitrateKbps:" + std::to_string(bitrate),
        "a=vqos.bw.maximumBitrateKbps:" + std::to_string(bitrate),
        "a=vqos.bw.minimumBitrateKbps:4000",
        "a=video.maxNumReferenceFrames:4",
        "a=video.mapRtpTimestampsToFrames:1",
        "a=video.encoderCscMode:3",
        "a=video.encoderHdrCscMode:4",
        "a=video.dynamicRangeMode:0",
        "a=video.bitDepth:8",
        "a=video.scalingFeature1:0",
        "a=video.prefilterParams.prefilterMode:0",
        "a=video.prefilterParams.prefilterModel:0",
        "a=video.prefilterParams.denoiseLevel:0",
        "a=video.prefilterParams.sharpnessLevel:0",
        "m=audio 0 RTP/AVP",
        "a=msid:audio",
        "m=mic 0 RTP/AVP",
        "a=msid:mic",
        "a=rtpmap:0 PCMU/8000",
        "m=application 0 RTP/AVP",
        "a=msid:input_1",
        "a=ri.partialReliableThresholdMs:" + std::to_string(threshold),
        "a=ri.hidDeviceMask:" + std::to_string(hid_device_mask),
        "a=ri.enablePartiallyReliableTransferGamepad:" + std::to_string(partial_reliable_gamepad_mask),
        "a=ri.enablePartiallyReliableTransferHid:" + std::to_string(partial_reliable_hid_mask),
        ""
    };
    return join_lines(lines);
}

}  // namespace xs::gfn
