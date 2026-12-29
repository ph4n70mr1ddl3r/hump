#pragma once

#include "websocket_session.hpp"
#include "game_session.hpp"
#include <boost/asio.hpp>
#include <memory>

class Server {
public:
    Server(boost::asio::io_context& ioc, unsigned short port,
           int action_timeout_ms = common::constants::ACTION_TIMEOUT_MS,
           int disconnect_grace_time_ms = common::constants::DISCONNECT_GRACE_TIME_MS,
           int removal_timeout_ms = common::constants::REMOVAL_TIMEOUT_MS);

    // Local port the acceptor is bound to (useful when constructed with port 0).
    [[nodiscard]] unsigned short port() const {
        return acceptor_.local_endpoint().port();
    }

private:
    void start_accept();

    boost::asio::ip::tcp::acceptor acceptor_;
    int action_timeout_ms_;
    int disconnect_grace_time_ms_;
    int removal_timeout_ms_;
    std::shared_ptr<GameSession> game_session_;
};
