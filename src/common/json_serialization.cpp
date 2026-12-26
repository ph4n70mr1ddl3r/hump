#include "json_serialization.hpp"
#include <stdexcept>

// Card serialization
void to_json(nlohmann::json& j, const Card& card) {
    j = card.toString();
}

void from_json(const nlohmann::json& j, Card& card) {
    if (!j.is_string()) {
        throw std::invalid_argument("Card must be a string");
    }
    card = Card(j.get<std::string>());
}

// HandRank serialization
void to_json(nlohmann::json& j, HandRank rank) {
    j = HandRanking::rankToString(rank);
}

void from_json(const nlohmann::json& j, HandRank& rank) {
    if (!j.is_string()) {
        throw std::invalid_argument("HandRank must be a string");
    }
    std::string str = j.get<std::string>();
    // Simple mapping - could use a map
    if (str == "high_card") rank = HandRank::HIGH_CARD;
    else if (str == "one_pair") rank = HandRank::ONE_PAIR;
    else if (str == "two_pair") rank = HandRank::TWO_PAIR;
    else if (str == "three_of_a_kind") rank = HandRank::THREE_OF_A_KIND;
    else if (str == "straight") rank = HandRank::STRAIGHT;
    else if (str == "flush") rank = HandRank::FLUSH;
    else if (str == "full_house") rank = HandRank::FULL_HOUSE;
    else if (str == "four_of_a_kind") rank = HandRank::FOUR_OF_A_KIND;
    else if (str == "straight_flush") rank = HandRank::STRAIGHT_FLUSH;
    else if (str == "royal_flush") rank = HandRank::ROYAL_FLUSH;
    else throw std::invalid_argument("Invalid HandRank string");
}

// Vector of cards
void to_json(nlohmann::json& j, const std::vector<Card>& cards) {
    j = nlohmann::json::array();
    for (const auto& card : cards) {
        j.push_back(card);
    }
}

void from_json(const nlohmann::json& j, std::vector<Card>& cards) {
    if (!j.is_array()) {
        throw std::invalid_argument("Cards must be an array");
    }
    cards.clear();
    for (const auto& item : j) {
        cards.push_back(item.get<Card>());
    }
}

namespace json_serialization {

// WelcomeMessage serialization
void to_json(nlohmann::json& j, const WelcomeMessage& msg) {
    j = nlohmann::json::object();
    j["player_id"] = msg.player_id;
}

void from_json(const nlohmann::json& j, WelcomeMessage& msg) {
    if (!j.is_object()) {
        throw std::invalid_argument("WelcomeMessage must be an object");
    }
    msg.player_id = j.at("player_id").get<std::string>();
}

} // namespace json_serialization