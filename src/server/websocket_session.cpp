#include "websocket_session.hpp"
#include "game_session.hpp"
#include "../common/logging.hpp"
#include <iostream>

WebSocketSession::WebSocketSession(tcp::socket socket)
    : ws_(std::move(socket)), is_writing_(false),
      ping_timer_(ws_.get_executor()),
      pong_timeout_timer_(ws_.get_executor()),
      pong_pending_(false)
{
}

WebSocketSession::~WebSocketSession()
{
    boost::system::error_code ec;
    ping_timer_.cancel(ec);
    pong_timeout_timer_.cancel(ec);
    if (ec && ec != boost::system::errc::operation_not_permitted && ec != boost::asio::error::operation_aborted) {
        common::log::log(common::log::Level::WARN, "WebSocketSession destructor: timer cancel error: " + ec.message());
    }
}

void WebSocketSession::setGameSession(std::shared_ptr<GameSession> game_session)
{
    game_session_ = game_session;
}

void WebSocketSession::start()
{
    ws_.async_accept(
        beast::bind_front_handler(
            &WebSocketSession::on_accept,
            shared_from_this()));
}

void WebSocketSession::send(const std::string& message)
{
    if (message.empty()) {
        common::log::log(common::log::Level::WARN, "WebSocketSession::send: empty message");
        return;
    }
    net::post(ws_.get_executor(),
        [self = shared_from_this(), message]()
        {
            bool should_write = false;
            {
                std::lock_guard<std::mutex> lock(self->write_queue_mutex_);
                self->write_queue_.push(message);
                if (!self->is_writing_)
                {
                    self->is_writing_ = true;
                    should_write = true;
                }
            }
            if (should_write)
            {
                self->do_write();
            }
        });
}

void WebSocketSession::on_accept(beast::error_code ec)
{
    if (ec)
    {
        common::log::log(common::log::Level::ERROR, "WebSocket accept error: " + ec.message());
        return;
    }
    // Send welcome message to client
    if (auto game_session = game_session_.lock())
    {
        game_session->sendWelcome(shared_from_this());
    }
    // Set control callback to handle pong frames
    ws_.control_callback(
        [self = shared_from_this()](beast::websocket::frame_type kind, beast::string_view payload)
        {
            if (kind == beast::websocket::frame_type::pong)
            {
                (void)payload;
                boost::system::error_code ec;
                self->pong_timeout_timer_.cancel(ec);
                if (ec && ec != boost::asio::error::operation_aborted) {
                    common::log::log(common::log::Level::WARN, "Pong timeout timer cancel error: " + ec.message());
                }
                self->pong_pending_ = false;
            }
        });

    // Start periodic ping timer
    start_ping_timer();

    do_read();
}

void WebSocketSession::do_read()
{
    ws_.async_read(
        buffer_,
        beast::bind_front_handler(
            &WebSocketSession::on_read,
            shared_from_this()));
}

void WebSocketSession::on_read(beast::error_code ec, std::size_t bytes_transferred)
{
    (void)bytes_transferred;
    if (ec)
    {
        if (ec != websocket::error::closed)
        {
            common::log::log(common::log::Level::ERROR, "WebSocket read error: " + ec.message());
        }
        stop_timers();
        if (auto game_session = game_session_.lock())
        {
            game_session->onDisconnect(shared_from_this());
        }
        return;
    }

    if (auto game_session = game_session_.lock())
    {
        try {
            std::string message = beast::buffers_to_string(buffer_.data());
            if (message.empty()) {
                common::log::log(common::log::Level::WARN, "WebSocketSession::on_read: empty message");
            } else {
                game_session->handleMessage(message, shared_from_this());
            }
        } catch (const std::exception& e) {
            common::log::log(common::log::Level::ERROR, "WebSocketSession::on_read exception: " + std::string(e.what()));
        }
    }

    buffer_.consume(buffer_.size());
    do_read();
}

void WebSocketSession::do_write()
{
    std::shared_ptr<std::string> message;
    {
        std::lock_guard<std::mutex> lock(write_queue_mutex_);
        if (write_queue_.empty()) {
            is_writing_ = false;
            return;
        }
        message = std::make_shared<std::string>(std::move(write_queue_.front()));
        write_queue_.pop();
    }
    ws_.text(true);
    ws_.async_write(
        net::buffer(*message),
        [self = shared_from_this(), message](beast::error_code ec, std::size_t bytes_transferred)
        {
            self->on_write(ec, bytes_transferred);
        });
}

void WebSocketSession::on_write(beast::error_code ec, std::size_t bytes_transferred)
{
    (void)bytes_transferred;
    if (ec)
    {
        common::log::log(common::log::Level::ERROR, "WebSocket write error: " + ec.message());
        {
            std::lock_guard<std::mutex> lock(write_queue_mutex_);
            while (!write_queue_.empty()) {
                write_queue_.pop();
            }
            is_writing_ = false;
        }
        stop_timers();
        if (auto game_session = game_session_.lock())
        {
            game_session->onDisconnect(shared_from_this());
        }
        return;
    }

    bool should_write = false;
    {
        std::lock_guard<std::mutex> lock(write_queue_mutex_);
        if (!write_queue_.empty())
        {
            should_write = true;
        }
        else
        {
            is_writing_ = false;
        }
    }
    if (should_write)
    {
        do_write();
    }
}

void WebSocketSession::stop_timers()
{
    boost::system::error_code ec;
    ping_timer_.cancel(ec);
    pong_timeout_timer_.cancel(ec);
    pong_pending_ = false;
}

void WebSocketSession::start_ping_timer()
{
    ping_timer_.expires_after(std::chrono::milliseconds(common::constants::PING_INTERVAL_MS));
    ping_timer_.async_wait(
        beast::bind_front_handler(
            &WebSocketSession::on_ping_timer,
            shared_from_this()));
}

void WebSocketSession::on_ping_timer(beast::error_code ec)
{
    if (ec)
    {
        // Timer cancelled
        return;
    }

    // Send ping first, then start pong timeout timer after ping is sent
    // This avoids race condition where pong_pending_ is set but ping fails
    ws_.async_ping("",
        [self = shared_from_this()](beast::error_code ping_ec)
        {
            if (ping_ec)
            {
                // Ping failed, treat as disconnect
                self->stop_timers();
                if (auto game_session = self->game_session_.lock())
                {
                    game_session->onDisconnect(self);
                }
                return;
            }

            // Start pong timeout timer only after ping succeeds
            self->pong_timeout_timer_.expires_after(std::chrono::milliseconds(common::constants::PONG_TIMEOUT_MS));
            self->pong_timeout_timer_.async_wait(
                beast::bind_front_handler(
                    &WebSocketSession::on_pong_timeout,
                    self));
            self->pong_pending_ = true;

            // Schedule next ping after pong is received
            self->start_ping_timer();
        });
}

void WebSocketSession::on_pong_timeout(beast::error_code ec)
{
    if (ec)
    {
        // Timer cancelled
        return;
    }

    if (pong_pending_)
    {
        // Pong not received in time, treat as disconnect
        stop_timers();
        if (auto game_session = game_session_.lock())
        {
            game_session->onDisconnect(shared_from_this());
        }
    }
}

