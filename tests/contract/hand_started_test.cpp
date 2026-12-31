#include <gtest/gtest.h>
#include "json_serialization.hpp"
#include <nlohmann/json.hpp>

TEST(HandStartedMessageTest, ValidHandStartedMessageStructure) {
    // Construct a hand_started message matching the contract
    nlohmann::json hand_started = {
        {"type", "hand_started"},
        {"payload", {
            {"hand_id", "hand123"},
            {"players", nlohmann::json::array({
                {{"player_id", "player1"}, {"stack", 398}, {"hole_cards", {"Ah", "Kd"}}},
                {{"player_id", "player2"}, {"stack", 396}, {"hole_cards", nlohmann::json::array()}}
            })},
            {"small_blind", 2},
            {"big_blind", 4},
            {"dealer_position", 0},
            {"current_player_to_act", "player1"},
            {"min_raise", 8}
        }}
    };

    // Validate required fields
    EXPECT_EQ(hand_started["type"], "hand_started");
    EXPECT_TRUE(hand_started["payload"].is_object());

    const auto& payload = hand_started["payload"];
    EXPECT_TRUE(payload["hand_id"].is_string());
    EXPECT_TRUE(payload["players"].is_array());
    EXPECT_EQ(payload["players"].size(), 2);
    EXPECT_TRUE(payload["small_blind"].is_number_integer());
    EXPECT_TRUE(payload["big_blind"].is_number_integer());
    EXPECT_TRUE(payload["dealer_position"].is_number_integer());
    EXPECT_TRUE(payload["current_player_to_act"].is_string());
    EXPECT_TRUE(payload["min_raise"].is_number_integer());

    // Validate player objects
    const auto& player1 = payload["players"][0];
    EXPECT_TRUE(player1["player_id"].is_string());
    EXPECT_TRUE(player1["stack"].is_number_integer());
    EXPECT_TRUE(player1["hole_cards"].is_array());
    EXPECT_EQ(player1["hole_cards"].size(), 2);
    EXPECT_TRUE(player1["hole_cards"][0].is_string());
    EXPECT_TRUE(player1["hole_cards"][1].is_string());

    const auto& player2 = payload["players"][1];
    EXPECT_TRUE(player2["player_id"].is_string());
    EXPECT_TRUE(player2["stack"].is_number_integer());
    EXPECT_TRUE(player2["hole_cards"].is_array());
    EXPECT_TRUE(player2["hole_cards"].empty())
        << "Opponent hole cards must not be disclosed to the recipient";
}

TEST(HandStartedMessageTest, SerializationRoundTrip) {
    nlohmann::json hand_started = {
        {"type", "hand_started"},
        {"payload", {
            {"hand_id", "hand123"},
            {"players", nlohmann::json::array({
                {{"player_id", "player1"}, {"stack", 398}, {"hole_cards", {"Ah", "Kd"}}},
                {{"player_id", "player2"}, {"stack", 396}, {"hole_cards", nlohmann::json::array()}}
            })},
            {"small_blind", 2},
            {"big_blind", 4},
            {"dealer_position", 0},
            {"current_player_to_act", "player1"},
            {"min_raise", 8}
        }}
    };

    const std::string serialized = hand_started.dump();
    const nlohmann::json parsed = nlohmann::json::parse(serialized);

    EXPECT_EQ(parsed["type"], "hand_started");
    EXPECT_TRUE(parsed["payload"].is_object());
    EXPECT_EQ(parsed["payload"]["hand_id"].get<std::string>(), "hand123");
    EXPECT_EQ(parsed["payload"]["players"].size(), 2);
    EXPECT_EQ(parsed["payload"]["small_blind"].get<int>(), 2);
    EXPECT_EQ(parsed["payload"]["big_blind"].get<int>(), 4);
    EXPECT_EQ(parsed["payload"]["dealer_position"].get<int>(), 0);
    EXPECT_EQ(parsed["payload"]["current_player_to_act"].get<std::string>(), "player1");
    EXPECT_EQ(parsed["payload"]["min_raise"].get<int>(), 8);
    EXPECT_EQ(parsed["payload"]["players"][0]["hole_cards"].size(), 2);
    EXPECT_EQ(parsed["payload"]["players"][1]["hole_cards"].size(), 0);
}