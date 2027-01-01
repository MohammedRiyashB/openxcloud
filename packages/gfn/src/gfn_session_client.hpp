// GeForce NOW CloudMatch session lifecycle adapter.
#pragma once

#include <map>
#include <mutex>
#include <string>

#include "ports/clock_port.hpp"
#include "ports/http_port.hpp"
#include "ports/session_auth_port.hpp"
#include "ports/session_port.hpp"
#include "ports/storage_port.hpp"

namespace xs::gfn {

class GfnSessionClient final : public ports::SessionPort {
public:
    GfnSessionClient(ports::HttpPort &http, ports::SessionAuthPort &auth,
                     ports::StoragePort &storage, ports::ClockPort &clock);

    Result<Session> start_cloud(const GameId &game_id) override;
    Result<Session> start_console(const ConsoleId &console_id) override;
    Result<Session> poll_state(const SessionId &id) override;
    Result<void> authorize_transfer(const SessionId &id, const AuthToken &transfer_token) override;
    Result<void> keep_alive(const SessionId &id) override;
    Result<void> stop(const SessionId &id, bool delete_session = true) override;

private:
    struct SessionRecord {
        std::string base_url;
        std::string signaling_url;
        std::string session_token;
        std::string media_ip;
        int media_port = 0;
    };

    Result<Session> request_session(const std::string &method, const std::string &url,
                                    const CloudCredential &credential,
                                    const std::string &body = {});
    Result<Session> parse_session(const ports::HttpResponse &response,
                                  const std::string &expected_id,
                                  const std::string &base_url,
                                  const std::optional<GameId> &game_id);
    std::string device_id();
    ports::HttpHeaders cloud_headers(const CloudCredential &credential);
    std::string session_url(const std::string &base_url, const std::string &session_id) const;

    ports::HttpPort &http_;
    ports::SessionAuthPort &auth_;
    ports::StoragePort &storage_;
    ports::ClockPort &clock_;
    std::string device_id_;
    std::mutex mutex_;
    std::map<SessionId, SessionRecord> sessions_;
};

}  // namespace xs::gfn
