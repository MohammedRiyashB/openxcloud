// Pure C++17 companion protocol state machine, canonical HMAC signing, pairing PIN/lockout
// lifecycle, replay defense, URI/discovery sanitization and TV cast admission policy.
// No OS, socket, OpenSSL, JSON, thread, mutex, atomic or chrono headers.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "domain/companion.hpp"

namespace xs::companion {

struct KeyPair {
    std::array<uint8_t, kKeyBytes> priv{};
    std::array<uint8_t, kKeyBytes> pub{};
};

// Pure crypto dependency injection so core/ stays free of OpenSSL headers and unit tests can
// drive deterministic fakes alongside real OpenSSL E2E tests.
struct CryptoOps {
    std::function<bool(uint8_t *out, size_t len)> random_bytes;
    std::function<bool(KeyPair &out)> generate_x25519;
    std::function<bool(const std::array<uint8_t, kKeyBytes> &priv,
                       const std::array<uint8_t, kKeyBytes> &peer_pub,
                       std::array<uint8_t, kKeyBytes> &shared_out)>
        x25519_derive;
    std::function<bool(const uint8_t *key, size_t key_len, const uint8_t *msg, size_t msg_len,
                       std::array<uint8_t, kKeyBytes> &mac_out)>
        hmac_sha256;
    std::function<bool(const uint8_t *data, size_t len,
                       std::array<uint8_t, kKeyBytes> &digest_out)>
        sha256;
    std::function<bool(const uint8_t *a, const uint8_t *b, size_t len)> constant_time_eq;
    std::function<void(void *ptr, size_t len)> cleanse;
};

// Validation, encoding and sanitization helpers.
std::string bytes_to_hex(const uint8_t *data, size_t len);
bool hex_to_bytes(std::string_view hex, uint8_t *out, size_t expected_bytes);
bool is_lower_hex(std::string_view text, size_t exact_len);
bool is_valid_id(std::string_view id);
bool is_valid_pin(std::string_view pin);
bool is_valid_nonce(std::string_view nonce);
bool is_valid_key_hex(std::string_view hex);
bool is_valid_fingerprint(std::string_view fp);
bool is_valid_ipv4(std::string_view host);
bool parse_manual_host_port(std::string_view input, std::string &host_out, uint16_t &port_out);
bool is_valid_target_id(std::string_view target_id);
bool has_control_or_nul(std::string_view text);
std::string sanitize_label(std::string_view raw, std::string_view fallback);
void cleanse_string(const CryptoOps &crypto, std::string &text);

// Random ID/nonce/PIN and public-key fingerprint helpers.
std::string generate_random_hex(const CryptoOps &crypto, size_t byte_len);
std::string generate_pin(const CryptoOps &crypto);
std::string compute_pk_fingerprint(const CryptoOps &crypto,
                                   const std::array<uint8_t, kKeyBytes> &pk);

// Canonical signing input & HMAC-SHA256 authentication.
std::string canonical_payload(const AuthEnvelope &env);
std::string canonical_signing_input(const AuthEnvelope &env);
bool sign_envelope(const CryptoOps &crypto, const std::string &shared_secret_hex,
                   AuthEnvelope &env);
bool verify_envelope_hmac(const CryptoOps &crypto, const std::string &shared_secret_hex,
                          const AuthEnvelope &env);

// Pairing URI (openxcloud-cast://v1?h=...&p=...&id=...&pin=...[&fp=...]).
std::string encode_pairing_uri(const PairingUri &uri);
bool parse_pairing_uri(std::string_view raw, PairingUri &out);

// Pure TV cast admission state machine.
AdmissionDecision evaluate_cast_admission(const TvAdmissionContext &ctx, const CastRequest &req,
                                          bool is_launch);

// Pure TV launch preparation policy: ensures an incoming CastLaunch without a physical
// controller stops any replaced stream and leaves non-shell screens (Settings, Pair, Error,
// Streaming) so the controller preflight modal is always visible and interactive on Home.
enum class TvCastLaunchScreen : uint8_t {
    Shell,      // Home, Library, Consoles, GameDetail
    Settings,
    Pair,
    Error,
    Streaming,
    Other
};

struct TvCastLaunchPrep {
    bool stop_active_stream = false;
    bool switch_to_home = false;
};

TvCastLaunchPrep plan_tv_cast_launch_prep(TvCastLaunchScreen screen, bool active_session,
                                          bool has_physical_controller);

// Pure discovery list with tv_id deduplication, sanitization and 15s TTL pruning.
class DiscoveryTable {
public:
    bool observe(const DiscoverReplyMessage &reply, std::string_view host, int64_t now_ms);
    void prune(int64_t now_ms);
    void clear() { entries_.clear(); }
    const std::vector<DiscoveredTv> &entries() const { return entries_; }

private:
    std::vector<DiscoveredTv> entries_;
};

// Pure sender-side pairing message builders and verifiers.
bool build_pair_request(const CryptoOps &crypto, const std::string &device_id,
                        const std::string &device_label, KeyPair &ephemeral_out,
                        PairRequestMessage &req_out);
bool build_pair_confirm(const CryptoOps &crypto, const KeyPair &phone_kp,
                        const std::string &device_id, const std::string &nonce_p,
                        const std::string &pin, const std::string &expected_fp,
                        const PairChallengeMessage &challenge, PairConfirmMessage &confirm_out,
                        std::array<uint8_t, kKeyBytes> &pair_key_out, StatusCode &error_out);
bool verify_pair_complete(const CryptoOps &crypto, const KeyPair &phone_kp,
                          const std::string &device_id, const std::string &nonce_p,
                          const PairChallengeMessage &challenge,
                          const std::array<uint8_t, kKeyBytes> &pair_key,
                          const PairCompleteMessage &complete,
                          std::string &shared_secret_hex_out);

struct PairChallengeResult {
    StatusCode status = StatusCode::Ok;
    PairChallengeMessage challenge;
    int retry_after_s = 0;
};

struct PairCompleteResult {
    StatusCode status = StatusCode::Ok;
    PairCompleteMessage complete;
    int retry_after_s = 0;
    bool store_dirty = false;
};

struct VerifyCommandResult {
    StatusCode status = StatusCode::Ok;
    bool store_dirty = false;
    bool peer_unpaired = false;
};

// Pure receiver-side pairing, lockout, replay and peer state machine (caller synchronizes).
class CompanionReceiverState {
public:
    void configure(std::string tv_id, std::string label, uint32_t caps);
    void load_store_data(const CompanionStoreData &data);
    CompanionStoreData export_store_data() const;

    const std::string &tv_id() const { return tv_id_; }
    const std::string &label() const { return label_; }
    uint32_t capabilities() const { return caps_; }

    void tick(const CryptoOps &crypto, int64_t now_ms);
    bool is_pairing_open(int64_t now_ms) const;

    PairingSessionInfo open_pairing(const CryptoOps &crypto, int64_t now_ms,
                                    const std::string &host, uint16_t tcp_port,
                                    bool rotate = false);
    void close_pairing(const CryptoOps &crypto);
    PairingSessionInfo pairing_info(int64_t now_ms, const std::string &host,
                                    uint16_t tcp_port) const;

    PairChallengeResult handle_pair_request(const CryptoOps &crypto, int64_t now_ms,
                                            const PairRequestMessage &req);
    PairCompleteResult handle_pair_confirm(const CryptoOps &crypto, int64_t now_ms,
                                           int64_t now_unix_s, const PairConfirmMessage &confirm);
    VerifyCommandResult verify_command(const CryptoOps &crypto, int64_t now_unix_s,
                                       const AuthEnvelope &env);

    std::vector<PairedPeer> paired_peers() const;
    bool unpair_peer(const CryptoOps &crypto, const std::string &device_id);
    void wipe_all(const CryptoOps &crypto, std::string replacement_tv_id = {});

private:
    struct PeerSlot {
        PairedPeer peer;
        std::array<std::string, kNonceRingSize> seen_nonces{};
        size_t nonce_cursor = 0;
        size_t nonce_count = 0;
    };

    void clear_active_pin(const CryptoOps &crypto);
    bool rotate_ephemeral_session(const CryptoOps &crypto, int64_t now_ms);
    int lockout_retry_seconds(int64_t now_ms) const;
    PeerSlot *find_peer(const std::string &device_id);

    std::string tv_id_;
    std::string label_ = "OpenXCloud TV";
    uint32_t caps_ = caps::kCast;
    std::vector<PeerSlot> peers_;

    bool pairing_open_ = false;
    std::string pin_;
    KeyPair ephemeral_kp_;
    std::string pk_t_hex_;
    std::string fp_;
    int64_t pin_expires_ms_ = 0;
    int failed_pin_attempts_ = 0;
    int64_t lockout_until_ms_ = 0;

    bool pending_valid_ = false;
    std::string pending_device_id_;
    std::string pending_device_label_;
    std::string pending_pk_p_hex_;
    std::string pending_nonce_p_;
    std::string pending_nonce_t_;
    int64_t pending_expires_ms_ = 0;
};

}  // namespace xs::companion
