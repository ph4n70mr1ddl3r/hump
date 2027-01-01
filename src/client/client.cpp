#include "client.hpp"
#include "../common/json_serialization.hpp"
#include "random_strategy.hpp"
#include "delay.hpp"
#include "stack_management.hpp"
#include <boost/beast.hpp>
#include <boost/asio.hpp>
#include <nlohmann/json.hpp>
#include <iostream>
#include <string>

namespace beast = boost::beast;
namespace websocket = beast::websocket;
namespace net = boost::asio;
using tcp = net::ip::tcp;

Client::Client(const std::string& host, const std::string& port, const std::string& name)
    : host_(host), port_(port), name_(name), player_id_(""), stack_(0)
{
}

void Client::run()
{
    try
    {
        net::io_context ioc;
        tcp::resolver resolver(ioc);
        auto endpoints = resolver.resolve(host_, port_);

        websocket::stream<tcp::socket> ws(ioc);
        net::connect(ws.next_layer(), endpoints);

        ws.handshake(host_, "/table");

        std::cout << "Connected to server at " << host_ << ":" << port_ << std::endl;

        beast::flat_buffer buffer;

        // Receive welcome message
        ws.read(buffer);
        std::string welcome_msg = beast::buffers_to_string(buffer.data());
        buffer.consume(buffer.size());

        nlohmann::json welcome_json;
        try {
            welcome_json = nlohmann::json::parse(welcome_msg);
        }
        catch (const nlohmann::json::parse_error& e) {
            std::cerr << "Failed to parse welcome message: " << e.what() << std::endl;
            ws.close(websocket::close_code::abnormal);
            return;
        }
        catch (const nlohmann::json::exception& e) {
            std::cerr << "JSON error in welcome message: " << e.what() << std::endl;
            ws.close(websocket::close_code::abnormal);
            return;
        }
        if (!welcome_json.contains("type") || welcome_json.at("type") != "welcome")
        {
            std::cerr << "Expected welcome message, got: " << welcome_msg << std::endl;
            return;
        }
        if (!welcome_json.contains("payload") || !welcome_json.at("payload").contains("player_id")) {
            std::cerr << "Invalid welcome message: missing payload or player_id" << std::endl;
            return;
        }

        std::string player_id = welcome_json.at("payload").at("player_id").get<std::string>();
        player_id_ = player_id;
        std::cout << "Assigned player ID: " << player_id << std::endl;

        // Send join message
        nlohmann::json join_msg = {
            {"type", "join"},
            {"payload", {
                {"name", name_}
            }}
        };
        ws.write(net::buffer(join_msg.dump()));

        // Receive join acknowledgment
        ws.read(buffer);
        std::string join_ack_msg = beast::buffers_to_string(buffer.data());
        buffer.consume(buffer.size());

        nlohmann::json join_ack_json;
        try {
            join_ack_json = nlohmann::json::parse(join_ack_msg);
        }
        catch (const nlohmann::json::parse_error& e) {
            std::cerr << "Failed to parse join_ack message: " << e.what() << std::endl;
            ws.close(websocket::close_code::abnormal);
            return;
        }
        catch (const nlohmann::json::exception& e) {
            std::cerr << "JSON error in join_ack message: " << e.what() << std::endl;
            ws.close(websocket::close_code::abnormal);
            return;
        }
        if (!join_ack_json.contains("type") || join_ack_json.at("type") != "join_ack")
        {
            std::cerr << "Expected join_ack, got: " << join_ack_msg << std::endl;
            return;
        }
        if (!join_ack_json.contains("payload") || !join_ack_json.at("payload").contains("seat")) {
            std::cerr << "Invalid join_ack message: missing payload or seat" << std::endl;
            return;
        }

        int seat = join_ack_json.at("payload").at("seat").get<int>();
        std::cout << "Joined table at seat " << seat << std::endl;

        // Main message loop
        while (ws.is_open())
        {
            ws.read(buffer);
            std::string msg = beast::buffers_to_string(buffer.data());
            buffer.consume(buffer.size());

            nlohmann::json json;
            try {
                json = nlohmann::json::parse(msg);
            }
            catch (const nlohmann::json::parse_error& e) {
                std::cerr << "Failed to parse message: " << e.what() << std::endl;
                ws.close(websocket::close_code::abnormal);
                break;
            }
            catch (const nlohmann::json::exception& e) {
                std::cerr << "JSON error in message: " << e.what() << std::endl;
                ws.close(websocket::close_code::abnormal);
                break;
            }
            if (!json.contains("type")) {
                std::cerr << "Message missing 'type' field: " << msg << std::endl;
                break;
            }
            std::string type = json.at("type").get<std::string>();

            if (type == "hand_started")
            {
                std::cout << "Hand started" << std::endl;
                // Could store hand info
            }
            else if (type == "action_request")
            {
                if (!json.contains("payload")) {
                    std::cerr << "action_request missing payload" << std::endl;
                    break;
                }
                const auto& payload = json.at("payload");
                if (!payload.contains("hand_id") || !payload.contains("possible_actions") ||
                    !payload.contains("call_amount") || !payload.contains("min_raise") ||
                    !payload.contains("max_raise")) {
                    std::cerr << "action_request missing required fields" << std::endl;
                    break;
                }
                std::string hand_id = payload.at("hand_id").get<std::string>();
                nlohmann::json possible_actions = payload.at("possible_actions");
                int call_amount = payload.at("call_amount").get<int>();
                int min_raise = payload.at("min_raise").get<int>();
                int max_raise = payload.at("max_raise").get<int>();

                // Convert possible actions JSON array to vector<string>
                std::vector<std::string> actions;
                for (const auto& action : possible_actions) {
                    actions.push_back(action.get<std::string>());
                }

                // Use random strategy to choose action
                RandomStrategy strategy;
                std::string action;
                int amount;
                try {
                    std::tie(action, amount) = strategy.chooseAction(actions, call_amount, min_raise, max_raise);
                } catch (const std::exception& e) {
                    std::cerr << "Strategy error: " << e.what() << ", defaulting to fold" << std::endl;
                    action = "fold";
                    amount = 0;
                }

                // Add human-like delay before responding
                delay::randomDelay();

                nlohmann::json action_msg = {
                    {"type", "action"},
                    {"payload", {
                        {"hand_id", hand_id},
                        {"action", action},
                        {"amount", amount}
                    }}
                };
                ws.write(net::buffer(action_msg.dump()));
                std::cout << "Sent action: " << action << " amount " << amount << std::endl;
            }
            else if (type == "action_applied")
            {
                // Just log
                std::cout << "Action applied: " << msg << std::endl;
            }
            else if (type == "hand_completed")
            {
                std::cout << "Hand completed: " << msg << std::endl;
                if (!json.contains("payload")) {
                    std::cerr << "hand_completed missing payload" << std::endl;
                    break;
                }
                const auto& payload = json.at("payload");
                if (!payload.contains("updated_stacks")) {
                    std::cerr << "hand_completed missing updated_stacks" << std::endl;
                    break;
                }
                const auto& updated_stacks = payload.at("updated_stacks");
                if (updated_stacks.contains(player_id_)) {
                    stack_ = updated_stacks.at(player_id_).get<int>();
                    // The server auto-tops up stacks between hands (TableManager::endHand).
                    // Avoid sending an explicit top_up request here: the next hand may
                    // already have started, which would make the request fail with
                    // top_up_during_hand.
                    if (stack_management::shouldTopUp(stack_)) {
                        std::cout << "Stack below top-up threshold (" << stack_
                                  << "); server will auto top up between hands." << std::endl;
                    }
                }
            }
            else if (type == "top_up_ack")
            {
                if (!json.contains("payload") || !json.at("payload").contains("new_stack")) {
                    std::cerr << "top_up_ack missing required fields" << std::endl;
                    break;
                }
                const auto& payload = json.at("payload");
                stack_ = payload.at("new_stack").get<int>();
                std::cout << "Stack topped up to " << stack_ << std::endl;
            }
            else if (type == "community_cards_dealt" ||
                     type == "player_disconnected" ||
                     type == "player_reconnected" ||
                     type == "player_removed" ||
                     type == "pong" ||
                     type == "join_ack")
            {
                std::cout << "Server event: " << msg << std::endl;
            }
            else if (type == "error")
            {
                // Log recoverable errors and keep the session alive; the server
                // will close the connection if the error is fatal.
                std::cerr << "Server error: " << msg << std::endl;
            }
            else
            {
                std::cout << "Unknown message type: " << type << std::endl;
            }
        }

        ws.close(websocket::close_code::normal);
    }
    catch (const std::exception& e)
    {
        std::cerr << "Client error: " << e.what() << std::endl;
    }
}