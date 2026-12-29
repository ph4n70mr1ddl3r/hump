#include <gtest/gtest.h>
#include <boost/asio.hpp>
#include <boost/beast.hpp>
#include <boost/beast/websocket.hpp>
#include <nlohmann/json.hpp>
#include <sys/socket.h>
#include <sys/time.h>

#include <thread>

#include "common/constants.hpp"
#include "server/server.hpp"

namespace beast = boost::beast;
namespace net = boost::asio;
namespace websocket = beast::websocket;
using tcp = net::ip::tcp;

namespace {

// Synchronous loopback WebSocket client with a receive timeout so a protocol
// regression fails the test instead of hanging ctest.
struct WsClient {
    net::io_context ioc;
    websocket::stream<tcp::socket> ws;
    beast::flat_buffer buffer;

    WsClient(const std::string& host, unsigned short port) : ws(ioc) {
        tcp::resolver resolver(ioc);
        auto endpoints = resolver.resolve(host, std::to_string(port));
        net::connect(ws.next_layer(), endpoints);
        timeval tv{};
        tv.tv_sec = 5;
        ::setsockopt(ws.next_layer().native_handle(), SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        ws.handshake(host + ":" + std::to_string(port), "/table");
    }

    void sendJson(const nlohmann::json& json) {
        ws.write(net::buffer(json.dump()));
    }

    void sendText(const std::string& text) {
        ws.write(net::buffer(text));
    }

    nlohmann::json readJson() {
        buffer.consume(buffer.size());
        ws.read(buffer);
        return nlohmann::json::parse(beast::buffers_to_string(buffer.data()));
    }
};

nlohmann::json expectError(WsClient& client, const std::string& code) {
    nlohmann::json msg = client.readJson();
    EXPECT_EQ(msg.at("type"), "error");
    if (msg.at("type") == "error") {
        EXPECT_EQ(msg.at("payload").at("code"), code);
        EXPECT_TRUE(msg.at("payload").at("message").is_string());
    }
    return msg;
}

} // namespace

TEST(ServerProtocolTest, HandLifecycleAndErrorResponses) {
    net::io_context ioc;
    Server server(ioc, 0);
    const unsigned short port = server.port();
    std::thread server_thread([&ioc]() { ioc.run(); });

    WsClient alice("127.0.0.1", port);

    // --- Connection and join ---
    nlohmann::json welcome_alice = alice.readJson();
    ASSERT_EQ(welcome_alice.at("type"), "welcome");
    const std::string alice_id = welcome_alice.at("payload").at("player_id").get<std::string>();
    EXPECT_TRUE(welcome_alice.at("payload").at("table").at("seat_1").is_null());
    EXPECT_TRUE(welcome_alice.at("payload").at("table").at("seat_2").is_null());
    EXPECT_TRUE(welcome_alice.at("payload").at("table").at("current_hand").is_null());

    alice.sendJson({
        {"type", "join"},
        {"payload", {{"name", "Alice"}}}
    });
    nlohmann::json alice_ack = alice.readJson();
    ASSERT_EQ(alice_ack.at("type"), "join_ack");
    EXPECT_EQ(alice_ack.at("payload").at("player_id"), alice_id);
    EXPECT_EQ(alice_ack.at("payload").at("seat"), 0);

    // Second client's welcome shows the live table state (Alice seated).
    WsClient bob("127.0.0.1", port);
    nlohmann::json welcome_bob = bob.readJson();
    ASSERT_EQ(welcome_bob.at("type"), "welcome");
    const std::string bob_id = welcome_bob.at("payload").at("player_id").get<std::string>();
    const auto& welcome_table = welcome_bob.at("payload").at("table");
    ASSERT_TRUE(welcome_table.at("seat_1").is_object());
    EXPECT_EQ(welcome_table.at("seat_1").at("player_id"), alice_id);
    EXPECT_EQ(welcome_table.at("seat_1").at("stack"), 400);
    EXPECT_EQ(welcome_table.at("seat_1").at("connected"), true);
    EXPECT_TRUE(welcome_table.at("seat_2").is_null());

    bob.sendJson({
        {"type", "join"},
        {"payload", {{"name", "Bob"}}}
    });
    nlohmann::json bob_ack = bob.readJson();
    ASSERT_EQ(bob_ack.at("type"), "join_ack");
    EXPECT_EQ(bob_ack.at("payload").at("seat"), 1);

    // --- Hand starts automatically once both seats are filled ---
    nlohmann::json alice_hand = alice.readJson();
    nlohmann::json bob_hand = bob.readJson();
    ASSERT_EQ(alice_hand.at("type"), "hand_started");
    ASSERT_EQ(bob_hand.at("type"), "hand_started");
    const std::string hand_id = alice_hand.at("payload").at("hand_id").get<std::string>();
    EXPECT_EQ(alice_hand.at("payload").at("dealer_position"), 0);
    EXPECT_EQ(alice_hand.at("payload").at("current_player_to_act"), alice_id);
    EXPECT_EQ(alice_hand.at("payload").at("min_raise"), 8);
    EXPECT_EQ(alice_hand.at("payload").at("small_blind"), 2);
    EXPECT_EQ(alice_hand.at("payload").at("big_blind"), 4);

    const auto& alice_players = alice_hand.at("payload").at("players");
    ASSERT_EQ(alice_players.size(), 2u);
    EXPECT_EQ(alice_players[0].at("player_id"), alice_id);
    EXPECT_EQ(alice_players[0].at("stack"), 398);
    EXPECT_EQ(alice_players[0].at("hole_cards").size(), 2u);
    EXPECT_EQ(alice_players[1].at("player_id"), bob_id);
    EXPECT_EQ(alice_players[1].at("stack"), 396);
    EXPECT_TRUE(alice_players[1].at("hole_cards").empty())
        << "Opponent hole cards must not be disclosed";

    const auto& bob_players = bob_hand.at("payload").at("players");
    EXPECT_TRUE(bob_players[0].at("hole_cards").empty());
    EXPECT_EQ(bob_players[1].at("hole_cards").size(), 2u);

    // First action request goes to the small blind (the dealer button).
    nlohmann::json alice_request = alice.readJson();
    ASSERT_EQ(alice_request.at("type"), "action_request");
    EXPECT_EQ(alice_request.at("payload").at("hand_id"), hand_id);
    EXPECT_EQ(alice_request.at("payload").at("possible_actions"),
              nlohmann::json::array({"fold", "call", "raise"}));
    EXPECT_EQ(alice_request.at("payload").at("call_amount"), 2);
    EXPECT_EQ(alice_request.at("payload").at("min_raise"), 6);
    EXPECT_EQ(alice_request.at("payload").at("max_raise"), 398);
    EXPECT_EQ(alice_request.at("payload").at("timeout_ms"),
              common::constants::ACTION_TIMEOUT_MS);

    // --- Error handling ---
    alice.sendText("{not valid json");
    expectError(alice, "invalid_json");

    alice.sendJson(nlohmann::json::array({1, 2, 3}));
    expectError(alice, "invalid_message");

    alice.sendJson({{"payload", nlohmann::json::object()}});
    expectError(alice, "invalid_message");

    alice.sendJson({{"type", "bogus"}, {"payload", nlohmann::json::object()}});
    expectError(alice, "invalid_message_type");

    alice.sendJson({{"type", "ping"}, {"payload", nlohmann::json::object()}});
    nlohmann::json pong = alice.readJson();
    EXPECT_EQ(pong.at("type"), "pong");

    alice.sendJson({{"type", "top_up"}, {"payload", nlohmann::json::object()}});
    expectError(alice, "top_up_during_hand");

    alice.sendJson({
        {"type", "action"},
        {"payload", {{"hand_id", hand_id}, {"action", "call"}, {"amount", 2.5}}}
    });
    expectError(alice, "invalid_amount");

    alice.sendJson({
        {"type", "action"},
        {"payload", {{"hand_id", hand_id}, {"action", "raise"}, {"amount", -5}}}
    });
    expectError(alice, "invalid_amount");

    alice.sendJson({
        {"type", "action"},
        {"payload", {{"hand_id", hand_id}, {"action", "raise"}, {"amount", 2147483648LL}}}
    });
    expectError(alice, "invalid_amount");

    alice.sendJson({
        {"type", "action"},
        {"payload", {{"hand_id", hand_id}, {"action", "check"}, {"amount", 0}}}
    });
    expectError(alice, "invalid_action");

    // Acting out of turn is rejected.
    bob.sendJson({
        {"type", "action"},
        {"payload", {{"hand_id", hand_id}, {"action", "call"}, {"amount", 0}}}
    });
    expectError(bob, "invalid_action");

    // --- Valid action: Alice (SB) limps for 2 ---
    alice.sendJson({
        {"type", "action"},
        {"payload", {{"hand_id", hand_id}, {"action", "call"}, {"amount", 2}}}
    });

    nlohmann::json alice_applied = alice.readJson();
    nlohmann::json bob_applied = bob.readJson();
    ASSERT_EQ(alice_applied.at("type"), "action_applied");
    EXPECT_EQ(alice_applied.at("payload").at("player_id"), alice_id);
    EXPECT_EQ(alice_applied.at("payload").at("action"), "call");
    EXPECT_EQ(alice_applied.at("payload").at("amount"), 2);
    EXPECT_EQ(alice_applied.at("payload").at("new_stack"), 396);
    EXPECT_EQ(alice_applied.at("payload").at("pot"), 8);
    EXPECT_EQ(alice_applied.at("payload").at("next_player_to_act"), bob_id);
    EXPECT_EQ(bob_applied, alice_applied);

    // Big blind gets to check or raise.
    nlohmann::json bob_request = bob.readJson();
    ASSERT_EQ(bob_request.at("type"), "action_request");
    EXPECT_EQ(bob_request.at("payload").at("call_amount"), 0);
    EXPECT_EQ(bob_request.at("payload").at("min_raise"), 4);
    EXPECT_EQ(bob_request.at("payload").at("max_raise"), 396);
    EXPECT_EQ(bob_request.at("payload").at("possible_actions"),
              nlohmann::json::array({"fold", "call", "raise"}));

    // --- Bob folds; Alice wins the pot; next hand starts with rotated button ---
    bob.sendJson({
        {"type", "action"},
        {"payload", {{"hand_id", hand_id}, {"action", "fold"}, {"amount", 0}}}
    });

    nlohmann::json alice_fold = alice.readJson();
    nlohmann::json bob_fold = bob.readJson();
    ASSERT_EQ(alice_fold.at("type"), "action_applied");
    EXPECT_EQ(alice_fold.at("payload").at("player_id"), bob_id);
    EXPECT_EQ(alice_fold.at("payload").at("action"), "fold");
    EXPECT_EQ(alice_fold.at("payload").at("new_stack"), 396);
    EXPECT_EQ(alice_fold.at("payload").at("pot"), 8);
    EXPECT_EQ(alice_fold.at("payload").at("next_player_to_act"), "");
    EXPECT_EQ(bob_fold, alice_fold);

    nlohmann::json alice_completed = alice.readJson();
    nlohmann::json bob_completed = bob.readJson();
    ASSERT_EQ(alice_completed.at("type"), "hand_completed");
    ASSERT_EQ(alice_completed.at("payload").at("hand_id"), hand_id);
    EXPECT_EQ(alice_completed.at("payload").at("winners").size(), 1u);
    EXPECT_EQ(alice_completed.at("payload").at("winners")[0].at("player_id"), alice_id);
    EXPECT_EQ(alice_completed.at("payload").at("winners")[0].at("amount_won"), 8);
    EXPECT_EQ(alice_completed.at("payload").at("winners")[0].at("hand_rank"), "unknown");
    EXPECT_EQ(alice_completed.at("payload").at("pot_distribution").size(), 1u);
    EXPECT_EQ(alice_completed.at("payload").at("pot_distribution")[0].at("pot_index"), 0);
    EXPECT_EQ(alice_completed.at("payload").at("pot_distribution")[0].at("winner_id"), alice_id);
    EXPECT_EQ(alice_completed.at("payload").at("pot_distribution")[0].at("amount"), 8);
    EXPECT_TRUE(alice_completed.at("payload").at("side_pots").empty());
    EXPECT_EQ(alice_completed.at("payload").at("updated_stacks").at(alice_id), 404);
    EXPECT_EQ(alice_completed.at("payload").at("updated_stacks").at(bob_id), 396);
    EXPECT_EQ(bob_completed, alice_completed);

    // Dealer rotates to seat 2 (Bob); new hand starts immediately.
    nlohmann::json alice_next = alice.readJson();
    nlohmann::json bob_next = bob.readJson();
    ASSERT_EQ(alice_next.at("type"), "hand_started");
    ASSERT_EQ(bob_next.at("type"), "hand_started");
    EXPECT_NE(alice_next.at("payload").at("hand_id"), hand_id);
    EXPECT_EQ(alice_next.at("payload").at("dealer_position"), 1);
    EXPECT_EQ(alice_next.at("payload").at("current_player_to_act"), bob_id);
    EXPECT_EQ(alice_next.at("payload").at("players")[0].at("stack"), 400);
    EXPECT_EQ(alice_next.at("payload").at("players")[1].at("stack"), 394);

    nlohmann::json bob_next_request = bob.readJson();
    ASSERT_EQ(bob_next_request.at("type"), "action_request");
    EXPECT_EQ(bob_next_request.at("payload").at("hand_id"),
              alice_next.at("payload").at("hand_id"));
    EXPECT_EQ(bob_next_request.at("payload").at("call_amount"), 2);
    EXPECT_EQ(bob_next_request.at("payload").at("min_raise"), 6);
    EXPECT_EQ(bob_next_request.at("payload").at("max_raise"), 394);

    ioc.stop();
    server_thread.join();
}
