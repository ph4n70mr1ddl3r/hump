#pragma once

#include "../card.hpp"
#include <cstdint>
#include <vector>
#include <optional>
#include <string>

// Forward declarations
class Player;
class Hand;

enum class TableState {
    WAITING_FOR_PLAYERS,
    HAND_IN_PROGRESS,
    HAND_COMPLETE
};

struct SidePot {
    int amount;
    std::vector<Player*> eligible_players;
};

struct Table {
    std::string id; // UUID
    // Raw pointers are non-owning references to players managed by TableManager
    // These pointers are guaranteed to be valid while the player is seated
    // Neither seat owns the button permanently: the button (small blind in
    // heads-up) is whichever seat dealer_button_position points at and it
    // rotates to the other seat after every hand, so seat_1 is only the
    // initial/default button (dealer_button_position == 0).
    Player* seat_1; // reference to Player in seat 1
    Player* seat_2; // reference to Player in seat 2
    Hand* current_hand; // nullable, owned by TableManager as unique_ptr
    int pot; // total chips in main pot
    std::vector<SidePot> side_pots;
    std::vector<Card> community_cards; // 0-5 cards
    int dealer_button_position; // 0 = SEAT_1 (button/SB), 1 = SEAT_2
    TableState state;

    [[nodiscard]] bool isValid() const {
        return (seat_1 != nullptr && seat_2 != nullptr) &&
               (community_cards.size() <= 5) &&
               (dealer_button_position == 0 || dealer_button_position == 1);
    }

    [[nodiscard]] bool isReadyForHand() const {
        return state == TableState::WAITING_FOR_PLAYERS &&
               seat_1 != nullptr && seat_2 != nullptr;
    }
};
