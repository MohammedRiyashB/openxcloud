// GeForce NOW account adapter. Provider wire details stay inside this package.
#pragma once

#include <mutex>
#include <string>
#include <vector>

#include "ports/auth_port.hpp"
#include "ports/console_control_port.hpp"
#include "ports/clock_port.hpp"
#include "ports/http_port.hpp"
#include "ports/session_auth_port.hpp"
#include "ports/storage_port.hpp"

namespace xs::gfn {

class GfnAuthClient final : public ports::AuthPort, public ports::SessionAuthPort, public ports::ConsoleControlPort {
public:
    GfnAuthClient(ports::HttpPort &http, ports::StoragePort &storage, ports::ClockPort &clock);

    bool has_session() const override;
    Result<AuthSession> sign_in(const CodeCallback &on_code, const CancelCheck &cancelled) override;
    Result<AuthSession> restore_session() override;
    Result<PlayerProfile> profile() override;
    void sign_out() override;
    void reload_session() override;

    std::vector<ports::CloudCredential> cloud_credentials() override;
    ports::CloudCredential cloud_credential() override;
    ports::XhomeCredential xhome_credential() override;
    std::string transfer_token() override;
    Result<void> restart_console(const ConsoleId &console_id) override;

private:
    struct State {
        std::string idp_id;
        std::string provider_code;
        std::string streaming_service_url;
        std::string access_token;
        std::string id_token;
        std::string refresh_token;
        std::string user_id;
        std::string display_name;
        std::string picture_url;
        double expires_at = 0.0;
    };

    Result<AuthSession> load_or_refresh();
    Result<State> read_state();
    Result<void> persist_state(const State &state);
    Result<State> refresh_state(const State &state);
    Result<PlayerProfile> fetch_profile(const State &state);
    AuthSession domain_session(const State &state) const;

    ports::HttpPort &http_;
    ports::StoragePort &storage_;
    ports::ClockPort &clock_;
    mutable std::mutex state_mutex_;
    State state_;
};

}  // namespace xs::gfn
