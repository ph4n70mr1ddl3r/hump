#include <gtest/gtest.h>
#include "json_serialization.hpp"
#include <nlohmann/json.hpp>

TEST(HandCompletedMessageTest, ValidHandCompletedMessageStructure) {
    // Construct a hand_completed message matching the contract
    nlohmann::json hand_completed = {
        {"type", "hand_completed"},
        {"payload", {
            {"hand_id", "hand123"},
            {"winners", nlohmann::json::array({
                {{"player_id", "player1"}, {"amount_won", 200}, {"hand_rank", "two_pair"}}
            })},
            {"pot_distribution", nlohmann::json::array({
                {{"pot_index", 0}, {"winner_id", "player1"}, {"amount", 200}}
            })},
            {"side_pots", nlohmann::json::array({
                {{"pot_index", 1}, {"amount", 50}, {"eligible_seats", nlohmann::json::array({0, 1})}}
            })},
            {"updated_stacks", {
                {"player1", 600},
                {"player2", 200}
            }}
        }}
    };

    // Validate required fields
    EXPECT_EQ(hand_completed["type"], "hand_completed");
    EXPECT_TRUE(hand_completed["payload"].is_object());

    const auto& payload = hand_completed["payload"];
    EXPECT_TRUE(payload["hand_id"].is_string());
    EXPECT_TRUE(payload["winners"].is_array());
    EXPECT_TRUE(payload["pot_distribution"].is_array());
    EXPECT_TRUE(payload["updated_stacks"].is_object());

    // Validate winners array
    const auto& winner = payload["winners"][0];
    EXPECT_TRUE(winner["player_id"].is_string());
    EXPECT_TRUE(winner["amount_won"].is_number_integer());
    EXPECT_TRUE(winner["hand_rank"].is_string());

    // Validate pot distribution
    const auto& pot = payload["pot_distribution"][0];
    EXPECT_TRUE(pot["pot_index"].is_number_integer());
    EXPECT_TRUE(pot["winner_id"].is_string());
    EXPECT_TRUE(pot["amount"].is_number_integer());

    // Validate side pots
    EXPECT_TRUE(payload["side_pots"].is_array());
    const auto& side_pot = payload["side_pots"][0];
    EXPECT_TRUE(side_pot["pot_index"].is_number_integer());
    EXPECT_TRUE(side_pot["amount"].is_number_integer());
    EXPECT_TRUE(side_pot["eligible_seats"].is_array());

    // Validate updated stacks object
    const auto& stacks = payload["updated_stacks"];
    EXPECT_TRUE(stacks["player1"].is_number_integer());
    EXPECT_TRUE(stacks["player2"].is_number_integer());
}

TEST(HandCompletedMessageTest, SerializationRoundTrip) {
    nlohmann::json hand_completed = {
        {"type", "hand_completed"},
        {"payload", {
            {"hand_id", "hand123"},
            {"winners", nlohmann::json::array({
                {{"player_id", "player1"}, {"amount_won", 200}, {"hand_rank", "two_pair"}}
            })},
            {"pot_distribution", nlohmann::json::array({
                {{"pot_index", 0}, {"winner_id", "player1"}, {"amount", 200}}
            })},
            {"side_pots", nlohmann::json::array({
                {{"pot_index", 1}, {"amount", 50}, {"eligible_seats", nlohmann::json::array({0, 1})}}
            })},
            {"updated_stacks", {
                {"player1", 600},
                {"player2", 200}
            }}
        }}
    };

    const std::string serialized = hand_completed.dump();
    const nlohmann::json parsed = nlohmann::json::parse(serialized);

    EXPECT_EQ(parsed["type"], "hand_completed");
    EXPECT_TRUE(parsed["payload"].is_object());
    EXPECT_EQ(parsed["payload"]["hand_id"].get<std::string>(), "hand123");
    EXPECT_EQ(parsed["payload"]["winners"].size(), 1);
    EXPECT_EQ(parsed["payload"]["winners"][0]["player_id"].get<std::string>(), "player1");
    EXPECT_EQ(parsed["payload"]["winners"][0]["amount_won"].get<int>(), 200);
    EXPECT_EQ(parsed["payload"]["winners"][0]["hand_rank"].get<std::string>(), "two_pair");
    EXPECT_EQ(parsed["payload"]["pot_distribution"].size(), 1);
    EXPECT_EQ(parsed["payload"]["pot_distribution"][0]["amount"].get<int>(), 200);
    EXPECT_EQ(parsed["payload"]["side_pots"].size(), 1);
    EXPECT_EQ(parsed["payload"]["side_pots"][0]["eligible_seats"].size(), 2);
    EXPECT_EQ(parsed["payload"]["updated_stacks"]["player1"].get<int>(), 600);
    EXPECT_EQ(parsed["payload"]["updated_stacks"]["player2"].get<int>(), 200);
}