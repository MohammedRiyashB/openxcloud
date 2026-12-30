#!/usr/bin/env python3
"""Deterministic E2E & byte-for-byte C++ oracle parity test for cast-receiver/.

Verifies:
1. ES2018 compatibility (`check-tizen-js-es2018.py`, zero crypto.randomUUID, zero em dashes).
2. Byte-for-byte parity between compiled C++ `xbox_input_codec.cpp` + `google_cast_input_wire.cpp`
   and `cast-receiver/receiver.js` for V2 (v9/v10), Legacy (v1/v2/v7/v8/v9), ack, rumble, and
   20-byte Route B LAN UDP packets.
3. Real Headless Chromium E2E driving `cast-receiver/receiver.js` with real RTCPeerConnections:
   - CAF start({disableIdleTimeout: true, maxInactivity: 3600})
   - Exact 6 Xbox DataChannels in exact order and protocol/reliability options
   - Real H.264 SDP offer and ontrack playoutDelayHint=0 / jitterBufferTarget=0 + overlay hide
   - Local message/control Handshake -> HandshakeAck -> 6 envelopes -> authorizationRequest
   - Real P2P Route B ("oxc-input" 20-byte binary) + Route A JSON fallback + monotonic seq drop
   - 500 ms deadman neutralization emitting neutral Xbox binary report
"""

import glob
import http.server
import importlib.util
import json
import os
import shutil
import socketserver
import subprocess
import sys
import tempfile
import threading
from pathlib import Path

TESTS_DIR = Path(__file__).resolve().parent
NATIVE_APP = TESTS_DIR.parent
REPO_ROOT = NATIVE_APP.parent
CAST_RECEIVER_DIR = REPO_ROOT / "cast-receiver"
RECEIVER_JS = CAST_RECEIVER_DIR / "receiver.js"
INDEX_HTML = CAST_RECEIVER_DIR / "index.html"


def check_es2018_and_static_guards():
    checker_path = NATIVE_APP / "tools" / "check-tizen-js-es2018.py"
    spec = importlib.util.spec_from_file_location("check_es2018", str(checker_path))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)

    violations, count = mod.check_target_with_count(CAST_RECEIVER_DIR, run_node=True)
    if violations:
        raise AssertionError("ES2018 violations:\n" + "\n".join(violations))
    if count < 2:
        raise AssertionError(f"Expected >= 2 files in cast-receiver/, scanned {count}")

    js_text = RECEIVER_JS.read_text(encoding="utf-8")
    stripped = mod.strip_js_literals_and_comments(js_text)
    if "randomUUID" in stripped:
        raise AssertionError("receiver.js must not call crypto.randomUUID (use crypto.getRandomValues)")

    for path in (INDEX_HTML, RECEIVER_JS, CAST_RECEIVER_DIR / "README.md"):
        text = path.read_text(encoding="utf-8")
        if "\u2014" in text:
            raise AssertionError(f"Forbidden U+2014 em dash found in {path}")
    print(f"  [ok] ES2018 & static checks passed ({count} files)")


def build_and_run_cpp_oracle():
    """Compile a small C++ oracle linked against real xbox_input_codec.cpp + google_cast_input_wire.cpp."""
    cxx = os.environ.get("CXX") or shutil.which("clang++") or shutil.which("g++")
    if not cxx:
        raise RuntimeError("No C++ compiler found for xbox_input_codec oracle")

    json_inc = NATIVE_APP / "third_party" / "libdatachannel" / "deps" / "json" / "include"
    if not (json_inc / "nlohmann" / "json.hpp").is_file():
        raise RuntimeError(f"Missing nlohmann/json.hpp at {json_inc}")

    oracle_src = r"""
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "adapters/cast/google_cast_input_wire.hpp"
#include "adapters/protocol/xbox/xbox_protocol.hpp"

namespace {
std::string to_hex(const uint8_t *data, size_t len) {
    static const char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(len * 2);
    for (size_t i = 0; i < len; ++i) {
        out.push_back(kHex[(data[i] >> 4) & 0xFu]);
        out.push_back(kHex[data[i] & 0xFu]);
    }
    return out;
}
std::string to_hex(const std::vector<uint8_t> &v) { return to_hex(v.data(), v.size()); }
}  // namespace

int main() {
    using namespace xs;
    using namespace xs::cast;

    const auto meta_v9 = make_modern_input_client_metadata(9, 1, 1234.5);
    const auto meta_v10 = make_modern_input_client_metadata(10, 42, 9876.25);

    ModernGamepadSlot slot;
    slot.attach();
    GamepadState s1;
    s1.buttons = GamepadButton::kA | GamepadButton::kRB | GamepadButton::kUp | GamepadButton::kGuide;
    s1.lt = 40000;
    s1.rt = 65535;
    s1.lx = -32767;
    s1.ly = 16384;
    s1.rx = 1200;
    s1.ry = -900;
    slot.record(s1);
    ModernInputFrame f1;
    f1.frame_id = 7;
    f1.pad_count = 1;
    f1.pads[0] = slot.snapshot(0);
    const auto rep_v9_f1 = make_modern_input_report(9, 2, 1250.25, f1);
    const auto rep_v10_f1 = make_modern_input_report(10, 2, 1250.25, f1);

    // Release A, press Y, settle right stick (hypot < 0.1).
    GamepadState s2 = s1;
    s2.buttons = GamepadButton::kY | GamepadButton::kRB | GamepadButton::kUp | GamepadButton::kGuide;
    slot.record(s2);
    slot.settle_physicality();
    ModernInputFrame f2;
    f2.frame_id = 8;
    f2.pad_count = 1;
    f2.pads[0] = slot.snapshot(0);
    const auto rep_v9_f2 = make_modern_input_report(9, 3, 1266.75, f2);

    const auto leg_meta_v3 = make_legacy_input_client_metadata(3, 5, 100.0, 0);
    const auto leg_meta_v8 = make_legacy_input_client_metadata(8, 6, 200.5, 0);

    LegacyGamepadEntry leg_entry;
    leg_entry.index = 0;
    leg_entry.state = s1;
    const auto leg_v1 = make_legacy_input_report(1, 10, 500.0, &leg_entry, 1);
    const auto leg_v2 = make_legacy_input_report(2, 11, 500.0, &leg_entry, 1);
    const auto leg_v7 = make_legacy_input_report(7, 12, 500.5, &leg_entry, 1);
    const auto leg_v8 = make_legacy_input_report(8, 13, 500.5, &leg_entry, 1);
    const auto leg_empty_v8 = make_legacy_input_report(8, 14, 510.0, nullptr, 0);

    CastInputPacket route_b_pkt;
    route_b_pkt.seq = 101;
    route_b_pkt.state = s1;
    route_b_pkt.flags = kCastInputFlagKeyframe;
    const auto route_b_bin = encode_cast_input_binary(route_b_pkt);

    std::printf("{\n");
    std::printf("  \"meta_v9\": \"%s\",\n", to_hex(meta_v9).c_str());
    std::printf("  \"meta_v10\": \"%s\",\n", to_hex(meta_v10).c_str());
    std::printf("  \"rep_v9_f1\": \"%s\",\n", to_hex(rep_v9_f1).c_str());
    std::printf("  \"rep_v10_f1\": \"%s\",\n", to_hex(rep_v10_f1).c_str());
    std::printf("  \"rep_v9_f2\": \"%s\",\n", to_hex(rep_v9_f2).c_str());
    std::printf("  \"leg_meta_v3\": \"%s\",\n", to_hex(leg_meta_v3).c_str());
    std::printf("  \"leg_meta_v8\": \"%s\",\n", to_hex(leg_meta_v8).c_str());
    std::printf("  \"leg_v1\": \"%s\",\n", to_hex(leg_v1).c_str());
    std::printf("  \"leg_v2\": \"%s\",\n", to_hex(leg_v2).c_str());
    std::printf("  \"leg_v7\": \"%s\",\n", to_hex(leg_v7).c_str());
    std::printf("  \"leg_v8\": \"%s\",\n", to_hex(leg_v8).c_str());
    std::printf("  \"leg_empty_v8\": \"%s\",\n", to_hex(leg_empty_v8).c_str());
    std::printf("  \"route_b_bin\": \"%s\",\n", to_hex(route_b_bin.data(), route_b_bin.size()).c_str());
    std::printf("  \"phys_s1\": %u,\n", gamepad_physicality(s1, 0.0));
    std::printf("  \"phys_s1_settled\": %u\n", gamepad_physicality(s1, 0.1));
    std::printf("}\n");
    return 0;
}
"""
    with tempfile.TemporaryDirectory(prefix="oxc-cast-oracle-") as tmpdir:
        src_path = Path(tmpdir) / "oracle.cpp"
        bin_path = Path(tmpdir) / "oracle"
        src_path.write_text(oracle_src, encoding="utf-8")
        cmd = [
            cxx,
            "-std=c++17",
            "-Wall",
            "-Wextra",
            "-O1",
            f"-I{NATIVE_APP}",
            f"-I{NATIVE_APP / 'core'}",
            f"-I{json_inc}",
            str(src_path),
            str(NATIVE_APP / "adapters" / "protocol" / "xbox" / "xbox_input_codec.cpp"),
            str(NATIVE_APP / "adapters" / "cast" / "google_cast_input_wire.cpp"),
            "-o",
            str(bin_path),
        ]
        subprocess.run(cmd, check=True)
        res = subprocess.run([str(bin_path)], capture_output=True, text=True, check=True)
        return json.loads(res.stdout)


def run_node_parity_check(oracle):
    node_bin = shutil.which("node")
    if not node_bin:
        print("  [skip] node not found; skipping direct Node.js parity pass")
        return False

    script = r"""
const assert = require('assert');
const rx = require(process.argv[1]);
const oracle = JSON.parse(process.argv[2]);

function toHex(u8) {
    return Buffer.from(u8.buffer, u8.byteOffset, u8.byteLength).toString('hex');
}
function fromHex(h) {
    return new Uint8Array(Buffer.from(h, 'hex'));
}

assert.strictEqual(toHex(rx.encodeModernClientMetadata(9, 1, 1234.5)), oracle.meta_v9, 'meta_v9');
assert.strictEqual(toHex(rx.encodeModernClientMetadata(10, 42, 9876.25)), oracle.meta_v10, 'meta_v10');

const s1 = {
    buttons: rx.BUTTON.A | rx.BUTTON.RB | rx.BUTTON.UP | rx.BUTTON.GUIDE,
    lt: 40000, rt: 65535, lx: -32767, ly: 16384, rx: 1200, ry: -900
};
assert.strictEqual(rx.gamepadPhysicality(s1, 0.0), oracle.phys_s1, 'phys_s1');
assert.strictEqual(rx.gamepadPhysicality(s1, 0.1), oracle.phys_s1_settled, 'phys_s1_settled');

const slot = new rx.ModernGamepadSlot();
slot.attach();
assert.strictEqual(slot.record(s1), true);
const f1 = { frameId: 7, pads: [slot.snapshot(0)] };
assert.strictEqual(toHex(rx.encodeModernInputReport(9, 2, 1250.25, f1)), oracle.rep_v9_f1, 'rep_v9_f1');
assert.strictEqual(toHex(rx.encodeModernInputReport(10, 2, 1250.25, f1)), oracle.rep_v10_f1, 'rep_v10_f1');

const s2 = Object.assign({}, s1, {
    buttons: rx.BUTTON.Y | rx.BUTTON.RB | rx.BUTTON.UP | rx.BUTTON.GUIDE
});
assert.strictEqual(slot.record(s2), true);
assert.strictEqual(slot.settlePhysicality(), true);
const f2 = { frameId: 8, pads: [slot.snapshot(0)] };
assert.strictEqual(toHex(rx.encodeModernInputReport(9, 3, 1266.75, f2)), oracle.rep_v9_f2, 'rep_v9_f2');

assert.strictEqual(toHex(rx.encodeLegacyClientMetadata(3, 5, 100.0, 0)), oracle.leg_meta_v3, 'leg_meta_v3');
assert.strictEqual(toHex(rx.encodeLegacyClientMetadata(8, 6, 200.5, 0)), oracle.leg_meta_v8, 'leg_meta_v8');
assert.strictEqual(toHex(rx.encodeLegacyInputReport(1, 10, 500.0, [{ index: 0, state: s1 }])), oracle.leg_v1, 'leg_v1');
assert.strictEqual(toHex(rx.encodeLegacyInputReport(2, 11, 500.0, [{ index: 0, state: s1 }])), oracle.leg_v2, 'leg_v2');
assert.strictEqual(toHex(rx.encodeLegacyInputReport(7, 12, 500.5, [{ index: 0, state: s1 }])), oracle.leg_v7, 'leg_v7');
assert.strictEqual(toHex(rx.encodeLegacyInputReport(8, 13, 500.5, [{ index: 0, state: s1 }])), oracle.leg_v8, 'leg_v8');
assert.strictEqual(toHex(rx.encodeLegacyInputReport(8, 14, 510.0, [])), oracle.leg_empty_v8, 'leg_empty_v8');

// Route B 20-byte binary packet encoded by C++ decoded by receiver.js.
const decRouteB = rx.decodeRouteBInputPacket(fromHex(oracle.route_b_bin));
assert.ok(decRouteB, 'decodeRouteBInputPacket');
assert.strictEqual(decRouteB.seq, 101);
assert.strictEqual(decRouteB.flags, rx.INPUT_FLAG_KEYFRAME);
assert.deepStrictEqual(decRouteB.state, s1);

// V2 ack + rumble parsing (including 0x10 ServerMetadata prefix).
const ackBuf = new Uint8Array([0x00, 0x04, 0x78, 0x56, 0x34, 0x12]);
assert.deepStrictEqual(rx.parseModernInputAck(ackBuf), { frameId: 0x12345678 });

const rumbleWithMeta = new Uint8Array([
    0x90, 0x00, // flags = 0x80 | 0x10 (wide flags for v9)
    1, 2, 3, 4, 5, 6, 7, 8, // 8-byte ServerMetadata
    0, 0, 80, 45, 20, 120, 0xe8, 0x03, 0x10, 0x00, 2
]);
const r = rx.parseInputRumble(rumbleWithMeta, 9);
assert.ok(r);
assert.strictEqual(r.leftMotor, 80);
assert.strictEqual(r.rightMotor, 45);
assert.strictEqual(r.leftTrigger, 20);
assert.strictEqual(r.rightTrigger, 100); // clamped to 100
assert.strictEqual(r.durationMs, 1000);
assert.strictEqual(r.delayMs, 16);
assert.strictEqual(r.repeat, 2);

// Wrap-safe monotonic sequence checks.
assert.strictEqual(rx.isNewerSeq(1, 0, false), true);
assert.strictEqual(rx.isNewerSeq(2, 1, true), true);
assert.strictEqual(rx.isNewerSeq(1, 1, true), false);
assert.strictEqual(rx.isNewerSeq(0, 0xffffffff, true), true);
assert.strictEqual(rx.isNewerSeq(0xffffffff, 0, true), false);

console.log('NODE_PARITY_OK');
"""
    res = subprocess.run(
        [node_bin, "-e", script, str(RECEIVER_JS), json.dumps(oracle)],
        capture_output=True,
        text=True,
        check=False,
    )
    if res.returncode != 0 or "NODE_PARITY_OK" not in res.stdout:
        raise AssertionError(
            f"Node.js C++ oracle parity failed:\nSTDOUT:\n{res.stdout}\nSTDERR:\n{res.stderr}"
        )
    print("  [ok] Node.js byte-for-byte C++ xbox_input_codec oracle parity passed")
    return True


def find_chromium_binary():
    env_bin = os.environ.get("CHROME_BIN")
    if env_bin and os.path.isfile(env_bin) and os.access(env_bin, os.X_OK):
        return env_bin
    for name in ("google-chrome", "google-chrome-stable", "chromium", "chromium-browser"):
        found = shutil.which(name)
        if found:
            return found
    home = Path.home()
    candidates = sorted(
        glob.glob(str(home / ".cache/ms-playwright/chromium-*/chrome-linux*/chrome")),
        reverse=True,
    ) + sorted(
        glob.glob(str(home / ".cache/ms-playwright/chromium_headless_shell-*/chrome-linux*/headless_shell")),
        reverse=True,
    )
    for cand in candidates:
        if os.path.isfile(cand) and os.access(cand, os.X_OK):
            return cand
    return None


def run_headless_chromium_e2e(oracle):
    chrome = find_chromium_binary()
    if not chrome:
        if os.environ.get("OXC_REQUIRE_CHROMIUM") == "1":
            raise RuntimeError("OXC_REQUIRE_CHROMIUM=1 set, but no Chromium binary found")
        print("  [skip] No Headless Chromium binary found on host; skipping browser WebRTC E2E")
        return False

    result_event = threading.Event()
    result_box = {}

    harness_html = """<!DOCTYPE html>
<html>
<head><meta charset="utf-8"><title>OpenXCloud Cast Receiver E2E</title></head>
<body>
<video id="stream" autoplay playsinline></video>
<div id="overlay"><p id="status">Waiting</p></div>
<script>
window.__OXC_CAST_NO_AUTOSTART__ = true;
</script>
<script src="/receiver.js"></script>
<script>
(function () {
    'use strict';
    var oracle = __ORACLE_JSON__;
    var reportSent = false;

    function finish(ok, details) {
        if (reportSent) return;
        reportSent = true;
        fetch('/report', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({ ok: ok, details: details })
        }).catch(function () {});
    }

    window.addEventListener('error', function (ev) {
        finish(false, { error: 'window.error: ' + (ev && ev.message ? ev.message : String(ev)) });
    });
    window.addEventListener('unhandledrejection', function (ev) {
        finish(false, { error: 'unhandledrejection: ' + String(ev && ev.reason ? ev.reason : ev) });
    });

    function assert(cond, msg) {
        if (!cond) throw new Error('Assertion failed: ' + msg);
    }

    function toHex(buf) {
        var u8 = buf instanceof Uint8Array ? buf : new Uint8Array(buf);
        var out = '';
        for (var i = 0; i < u8.length; i += 1) {
            var h = u8[i].toString(16);
            out += (h.length === 1 ? '0' + h : h);
        }
        return out;
    }

    function fromHex(h) {
        var out = new Uint8Array(h.length / 2);
        for (var i = 0; i < out.length; i += 1) {
            out[i] = parseInt(h.substr(i * 2, 2), 16);
        }
        return out;
    }

    try {
        var rxMod = window.OpenXCloudCastReceiver;
        assert(rxMod && typeof rxMod.createReceiver === 'function', 'module exported');

        // 1. Verify CAF context.start options & custom namespace registration via mock window.cast.
        var cafStartOpts = null;
        var cafListeners = {};
        var cafSent = [];
        window.cast = {
            framework: {
                system: { EventType: { SENDER_CONNECTED: 'sc', SENDER_DISCONNECTED: 'sd' } },
                CastReceiverContext: {
                    getInstance: function () {
                        return {
                            addCustomMessageListener: function (ns, cb) { cafListeners[ns] = cb; },
                            addEventListener: function () {},
                            getSenders: function () { return [{ id: 'sender-test' }]; },
                            sendCustomMessage: function (ns, sid, data) {
                                cafSent.push({ ns: ns, sid: sid, data: JSON.parse(data) });
                            },
                            start: function (opts) { cafStartOpts = opts; }
                        };
                    }
                }
            }
        };

        // Track exact DataChannel creation order & options on RTCPeerConnection.
        var NativeRTCPC = window.RTCPeerConnection;
        var createdChannels = [];
        var trackedPcs = [];
        function InstrumentedRTCPC(cfg) {
            var pc = new NativeRTCPC(cfg);
            trackedPcs.push(pc);
            var origCreateDc = pc.createDataChannel.bind(pc);
            pc.createDataChannel = function (label, opts) {
                createdChannels.push({ label: label, options: opts || {} });
                return origCreateDc(label, opts);
            };
            return pc;
        }
        InstrumentedRTCPC.prototype = NativeRTCPC.prototype;

        var fakeNow = 10000;
        var receiver = rxMod.createReceiver({
            window: window,
            document: document,
            RTCPeerConnection: InstrumentedRTCPC,
            RTCRtpReceiver: window.RTCRtpReceiver,
            now: function () { return fakeNow; },
            perfNow: function () { return 1250.25; }
        });
        receiver.start();

        assert(cafStartOpts && cafStartOpts.disableIdleTimeout === true, 'CAF disableIdleTimeout');
        assert(cafStartOpts.maxInactivity === 3600, 'CAF maxInactivity');
        assert(typeof cafListeners[rxMod.NAMESPACE] === 'function', 'CAF namespace registered');

        // 2. Drive xbox_session_init -> verify exact 6 DataChannels & real H.264 SDP offer!
        cafListeners[rxMod.NAMESPACE]({
            senderId: 'sender-test',
            data: JSON.stringify({
                type: 'xbox_session_init',
                sessionNonce: 'nonce-1',
                homeMode: false,
                width: 1920,
                height: 1080,
                maxFps: 60,
                iceServers: []
            })
        });

        var expected = [
            { label: 'unreliableinput', protocol: '2.0', ordered: false, maxRetransmits: 0 },
            { label: 'reliableinput', protocol: '2.0', ordered: true },
            { label: 'input', protocol: '1.0', ordered: true },
            { label: 'chat', protocol: 'chatV1', ordered: true },
            { label: 'control', protocol: 'controlV1', ordered: true },
            { label: 'message', protocol: 'messageV1', ordered: true }
        ];
        assert(createdChannels.length === 6, '6 Xbox DataChannels created');
        for (var i = 0; i < 6; i += 1) {
            assert(createdChannels[i].label === expected[i].label, 'DC order ' + i);
            assert(createdChannels[i].options.protocol === expected[i].protocol, 'DC proto ' + i);
            assert(createdChannels[i].options.ordered === expected[i].ordered, 'DC ordered ' + i);
            if (typeof expected[i].maxRetransmits === 'number') {
                assert(createdChannels[i].options.maxRetransmits === expected[i].maxRetransmits, 'DC maxRetransmits ' + i);
            }
        }

        // Wait for real SDP offer emitted to Phone.
        function waitFor(pred, timeoutMs, label) {
            return new Promise(function (resolve, reject) {
                var start = Date.now();
                function poll() {
                    var v = pred();
                    if (v) return resolve(v);
                    if (Date.now() - start > timeoutMs) {
                        return reject(new Error('Timeout waiting for: ' + label));
                    }
                    setTimeout(poll, 20);
                }
                poll();
            });
        }

        waitFor(function () {
            for (var k = 0; k < cafSent.length; k += 1) {
                if (cafSent[k].data.type === 'xbox_sdp_offer') return cafSent[k].data;
            }
            return null;
        }, 5000, 'xbox_sdp_offer').then(function (offerMsg) {
            assert(offerMsg.sessionNonce === 'nonce-1', 'offer nonce');
            assert(offerMsg.sdp.indexOf('m=audio') !== -1, 'SDP has m=audio');
            assert(offerMsg.sdp.indexOf('m=video') !== -1, 'SDP has m=video');
            assert(offerMsg.sdp.indexOf('H264') !== -1, 'SDP has H264');
            assert(offerMsg.sdp.indexOf('m=application') !== -1, 'SDP has DataChannel');
            assert(offerMsg.iceUfrag.length > 0, 'iceUfrag extracted');

            // 3. Connect a real simulated Xbox RTCPeerConnection to receiver's xboxPc!
            var simXbox = new NativeRTCPC({ iceServers: [] });
            var xboxDcs = {};
            var xboxMsgRx = [];
            var xboxCtrlRx = [];
            var xboxUnrelRx = [];
            var xboxRelRx = [];

            simXbox.ondatachannel = function (ev) {
                var dc = ev.channel;
                dc.binaryType = 'arraybuffer';
                xboxDcs[dc.label] = dc;
                dc.onmessage = function (mev) {
                    if (dc.label === 'message') {
                        var parsed = JSON.parse(mev.data);
                        xboxMsgRx.push(parsed);
                        if (parsed.type === 'Handshake') {
                            dc.send(JSON.stringify({ type: 'HandshakeAck', version: 'messageV1', id: parsed.id, cv: '0' }));
                        }
                    } else if (dc.label === 'control') {
                        xboxCtrlRx.push(JSON.parse(mev.data));
                    } else if (dc.label === 'unreliableinput') {
                        xboxUnrelRx.push(new Uint8Array(mev.data));
                    } else if (dc.label === 'reliableinput') {
                        xboxRelRx.push(new Uint8Array(mev.data));
                    }
                };
            };

            // Verify ontrack sets playoutDelayHint = 0 on video and 0.02 on audio & hides overlay.
            var fakeVideoReceiver = { playoutDelayHint: 0.5, jitterBufferTarget: 100 };
            var fakeAudioReceiver = { playoutDelayHint: 0.5, jitterBufferTarget: 100 };
            var canvas = document.createElement('canvas');
            canvas.width = 64;
            canvas.height = 36;
            canvas.getContext('2d').fillRect(0, 0, 64, 36);
            var realVideoStream = canvas.captureStream(5);
            var realVideoTrack = realVideoStream.getVideoTracks()[0];
            var st = receiver.getState();
            st.xboxPc.ontrack({ track: realVideoTrack, receiver: fakeVideoReceiver, streams: [realVideoStream] });
            st.xboxPc.ontrack({ track: { kind: 'audio' }, receiver: fakeAudioReceiver, streams: [realVideoStream] });
            assert(fakeVideoReceiver.playoutDelayHint === 0, 'video playoutDelayHint=0');
            assert(fakeVideoReceiver.jitterBufferTarget === 0, 'video jitterBufferTarget=0');
            assert(fakeAudioReceiver.playoutDelayHint === 0.02, 'audio playoutDelayHint=0.02');
            assert(fakeAudioReceiver.jitterBufferTarget === 20, 'audio jitterBufferTarget=20');
            assert(document.getElementById('overlay').style.display === 'none', 'overlay hidden on video');

            var xboxCandidates = [];
            simXbox.onicecandidate = function (ev) {
                if (ev.candidate) {
                    xboxCandidates.push({
                        candidate: ev.candidate.candidate,
                        sdpMid: ev.candidate.sdpMid,
                        sdpMLineIndex: ev.candidate.sdpMLineIndex
                    });
                }
            };

            return simXbox.setRemoteDescription({ type: 'offer', sdp: offerMsg.sdp }).then(function () {
                var p = Promise.resolve();
                for (var c = 0; c < offerMsg.candidates.length; c += 1) {
                    (function (cand) {
                        p = p.then(function () { return simXbox.addIceCandidate(cand).catch(function () {}); });
                    })(offerMsg.candidates[c]);
                }
                return p;
            }).then(function () {
                return simXbox.createAnswer();
            }).then(function (ans) {
                return simXbox.setLocalDescription(ans);
            }).then(function () {
                return new Promise(function (r) { setTimeout(r, 250); });
            }).then(function () {
                cafListeners[rxMod.NAMESPACE]({
                    senderId: 'sender-test',
                    data: JSON.stringify({
                        type: 'xbox_sdp_answer',
                        sessionNonce: 'nonce-1',
                        sdp: simXbox.localDescription.sdp,
                        inputMode: { modern: true, version: 9, reliableVersion: 9 },
                        remoteCandidates: xboxCandidates
                    })
                });
                return waitFor(function () {
                    return xboxMsgRx.length >= 7 && xboxCtrlRx.length >= 2 && xboxRelRx.length >= 1;
                }, 5000, 'Xbox handshake + 6 envelopes + control bootstrap + clientMetadata');
            }).then(function () {
                // Verify handshake + 6 system envelopes + authorizationRequest + metadata!
                assert(xboxMsgRx[0].type === 'Handshake', 'Handshake sent');
                var targets = xboxMsgRx.slice(1).map(function (m) { return m.target; });
                assert(targets.indexOf('/streaming/systemUi/configuration') !== -1, 'env 1');
                assert(targets.indexOf('/streaming/characteristics/dimensionschanged') !== -1, 'env 6');
                var hasAuth = xboxCtrlRx.some(function (m) { return m.message === 'authorizationRequest'; });
                assert(hasAuth, 'authorizationRequest sent');
                assert(xboxRelRx[0].byteLength === 15, '15-byte V2 clientMetadata received');

                // Advance clock past 8 ms metadata settle window so gamepad input flows immediately.
                fakeNow += 20;

                // 4. Real P2P Route B ("oxc-input") DataChannel over local RTCPeerConnection!
                var phoneLocalPc = new NativeRTCPC({ iceServers: [] });
                var phoneLocalDc = phoneLocalPc.createDataChannel('oxc-input', { ordered: false, maxRetransmits: 0 });
                phoneLocalDc.binaryType = 'arraybuffer';
                var phoneCands = [];
                phoneLocalPc.onicecandidate = function (ev) {
                    if (ev.candidate) {
                        phoneCands.push({
                            candidate: ev.candidate.candidate,
                            sdpMid: ev.candidate.sdpMid,
                            sdpMLineIndex: ev.candidate.sdpMLineIndex
                        });
                    }
                };
                return phoneLocalPc.createOffer().then(function (lo) {
                    return phoneLocalPc.setLocalDescription(lo);
                }).then(function () {
                    return new Promise(function (r) { setTimeout(r, 200); });
                }).then(function () {
                    cafListeners[rxMod.NAMESPACE]({
                        senderId: 'sender-test',
                        data: JSON.stringify({
                            type: 'local_input_offer',
                            sessionNonce: 'nonce-1',
                            sdp: phoneLocalPc.localDescription.sdp,
                            candidates: phoneCands
                        })
                    });
                    return waitFor(function () {
                        for (var k = 0; k < cafSent.length; k += 1) {
                            if (cafSent[k].data.type === 'local_input_answer') return cafSent[k].data;
                        }
                        return null;
                    }, 5000, 'local_input_answer');
                }).then(function (la) {
                    return phoneLocalPc.setRemoteDescription({ type: 'answer', sdp: la.sdp }).then(function () {
                        var p = Promise.resolve();
                        for (var c = 0; c < la.candidates.length; c += 1) {
                            (function (cand) {
                                p = p.then(function () { return phoneLocalPc.addIceCandidate(cand).catch(function () {}); });
                            })(la.candidates[c]);
                        }
                        return p;
                    });
                }).then(function () {
                    return waitFor(function () { return phoneLocalDc.readyState === 'open'; }, 5000, 'oxc-input open');
                }).then(function () {
                    // Send exact C++-encoded 20-byte Route B packet (seq=101, keyframe flag set)!
                    var beforeUnrel = xboxUnrelRx.length;
                    phoneLocalDc.send(fromHex(oracle.route_b_bin));
                    return waitFor(function () {
                        return xboxUnrelRx.length > beforeUnrel && receiver.getState().activeInputRoute === 'local_udp';
                    }, 5000, 'Route B binary input forwarded to Xbox');
                }).then(function () {
                    var lastReport = xboxUnrelRx[xboxUnrelRx.length - 1];
                    assert(lastReport.byteLength === 60, 'V2 v9 1-pad report is 60 bytes');
                    assert(receiver.getState().lastSeq === 101, 'Route B seq=101 tracked');

                    // 5. Route A JSON fallback: stale seq=100 MUST be dropped; newer seq=102 accepted!
                    cafListeners[rxMod.NAMESPACE]({
                        senderId: 'sender-test',
                        data: JSON.stringify({
                            type: 'input', seq: 100, b: 0, lt: 0, rt: 0, lx: 0, ly: 0, rx: 0, ry: 0
                        })
                    });
                    assert(receiver.getState().lastSeq === 101, 'stale seq=100 dropped');
                    assert(receiver.getState().currentState.buttons !== 0, 'stale packet did not zero state');

                    cafListeners[rxMod.NAMESPACE]({
                        senderId: 'sender-test',
                        data: JSON.stringify({
                            type: 'input', seq: 102, b: rxMod.BUTTON.B, lt: 0, rt: 0, lx: 20000, ly: 0, rx: 0, ry: 0
                        })
                    });
                    assert(receiver.getState().lastSeq === 102, 'Route A seq=102 accepted');
                    assert(receiver.getState().activeInputRoute === 'cast_fallback', 'route switched to cast_fallback');
                    assert(receiver.getState().currentState.buttons === rxMod.BUTTON.B, 'Route A state applied');

                    // 6. 500 ms deadman neutralization when phone drops!
                    var countBeforeDeadman = xboxUnrelRx.length;
                    fakeNow += 550;
                    receiver.runInputTick();
                    return waitFor(function () {
                        return xboxUnrelRx.length > countBeforeDeadman;
                    }, 2000, 'deadman neutral report sent to Xbox').then(function () {
                        var stAfter = receiver.getState();
                        assert(stAfter.deadmanNeutralized === true, 'deadmanNeutralized flag set');
                        assert(stAfter.currentState.buttons === 0 && stAfter.currentState.lx === 0, 'state zeroed by deadman');

                        // 7. Full C++ oracle parity inside Chromium V8 as well!
                        assert(toHex(rxMod.encodeModernClientMetadata(9, 1, 1234.5)) === oracle.meta_v9, 'v8 meta_v9');
                        assert(toHex(rxMod.encodeLegacyInputReport(8, 13, 500.5, [{
                            index: 0,
                            state: { buttons: rxMod.BUTTON.A | rxMod.BUTTON.RB | rxMod.BUTTON.UP | rxMod.BUTTON.GUIDE,
                                     lt: 40000, rt: 65535, lx: -32767, ly: 16384, rx: 1200, ry: -900 }
                        }])) === oracle.leg_v8, 'v8 leg_v8');

                        phoneLocalPc.close();
                        simXbox.close();
                        receiver.closeXboxSession('Done');
                        finish(true, {
                            channels: createdChannels.map(function (c) { return c.label; }),
                            envelopes: targets.length,
                            unreliableReports: xboxUnrelRx.length
                        });
                    });
                });
            });
        }).catch(function (err) {
            finish(false, { error: String(err && err.stack ? err.stack : err) });
        });
    } catch (err) {
        finish(false, { error: String(err && err.stack ? err.stack : err) });
    }
})();
</script>
</body>
</html>
""".replace("__ORACLE_JSON__", json.dumps(oracle))

    class Handler(http.server.BaseHTTPRequestHandler):
        def log_message(self, fmt, *args):
            pass

        def do_GET(self):
            if self.path == "/e2e.html":
                body = harness_html.encode("utf-8")
                self.send_response(200)
                self.send_header("Content-Type", "text/html; charset=utf-8")
                self.send_header("Content-Length", str(len(body)))
                self.send_header("Connection", "close")
                self.end_headers()
                self.wfile.write(body)
            elif self.path == "/receiver.js":
                body = RECEIVER_JS.read_bytes()
                self.send_response(200)
                self.send_header("Content-Type", "application/javascript; charset=utf-8")
                self.send_header("Content-Length", str(len(body)))
                self.send_header("Connection", "close")
                self.end_headers()
                self.wfile.write(body)
            else:
                self.send_response(404)
                self.send_header("Connection", "close")
                self.end_headers()

        def do_POST(self):
            if self.path == "/report":
                length = int(self.headers.get("Content-Length", "0"))
                raw = self.rfile.read(length)
                result_box["report"] = json.loads(raw.decode("utf-8"))
                self.send_response(200)
                self.send_header("Connection", "close")
                self.end_headers()
                self.wfile.write(b"ok")
                result_event.set()
            else:
                self.send_response(404)
                self.send_header("Connection", "close")
                self.end_headers()

    class ReusableServer(http.server.ThreadingHTTPServer):
        allow_reuse_address = True

    with ReusableServer(("127.0.0.1", 0), Handler) as httpd:
        port = httpd.server_address[1]
        server_thread = threading.Thread(target=httpd.serve_forever, daemon=True)
        server_thread.start()

        with tempfile.TemporaryDirectory(prefix="oxc-chrome-profile-") as profile_dir:
            cmd = [chrome]
            if Path(chrome).name != "headless_shell":
                cmd.append("--headless=new")
            cmd.extend([
                "--no-sandbox",
                "--disable-gpu",
                "--disable-dev-shm-usage",
                "--disable-background-networking",
                "--autoplay-policy=no-user-gesture-required",
                f"--user-data-dir={profile_dir}",
                f"http://127.0.0.1:{port}/e2e.html",
            ])
            proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            try:
                got = result_event.wait(timeout=20.0)
            finally:
                proc.terminate()
                try:
                    proc.wait(timeout=5.0)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait()
                httpd.shutdown()

            if not got:
                stderr = proc.stderr.read().decode("utf-8", errors="replace") if proc.stderr else ""
                raise AssertionError(
                    f"Headless Chromium E2E timed out without posting report.\nChrome: {chrome}\nSTDERR:\n{stderr[-1200:]}"
                )

    report = result_box.get("report", {})
    if not report.get("ok"):
        raise AssertionError(f"Headless Chromium E2E failed: {json.dumps(report, indent=2)}")
    print(f"  [ok] Headless Chromium real WebRTC E2E passed ({Path(chrome).name}): {report.get('details')}")
    return True


def main():
    print("-- cast-receiver-e2e")
    check_es2018_and_static_guards()
    oracle = build_and_run_cpp_oracle()
    node_ran = run_node_parity_check(oracle)
    chrome_ran = run_headless_chromium_e2e(oracle)
    if not node_ran and not chrome_ran:
        raise RuntimeError("Neither Node.js nor Chromium was available to verify receiver.js runtime parity")
    print("test_cast_receiver_e2e: all assertions passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
