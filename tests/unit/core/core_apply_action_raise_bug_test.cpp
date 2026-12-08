#include <gtest/gtest.h>
#include "core/hand.hpp"
#include "core/models/player.hpp"
#include "core/deck.hpp"

// Bug hunt: poker::applyAction must reject raises that do not actually
// increase the current maximum bet (including zero-amount "raises").

TEST(CoreApplyActionRaiseBug, ZeroRaiseWhenPlayerHasHighestBetIsInvalid) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    // Player2 already has the highest bet (6 vs 4).
    hand.player_bets[0] = 4;
    hand.player_bets[1] = 6;
    hand.folded = {false, false};
    hand.min_raise = 6;

    // A "raise" of 0 does not increase the bet -> invalid.
    EXPECT_FALSE(poker::applyAction(hand, &p2, "raise", 0))
        << "Zero-amount raise should not be applied";
    // State unchanged
    EXPECT_EQ(hand.player_bets[1], 6);
}

TEST(CoreApplyActionRaiseBug, RaiseThatDoesNotExceedCurrentMaxBetIsInvalid) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    // Player1 has bet 10, Player2 has bet 4 (facing a bet).
    hand.player_bets[0] = 10;
    hand.player_bets[1] = 4;
    hand.folded = {false, false};
    hand.min_raise = 4;

    // Raising by 2 gives total 6, still below current max bet 10 -> not a real raise.
    EXPECT_FALSE(poker::applyAction(hand, &p2, "raise", 2))
        << "Raise that does not exceed current max bet should not be applied";
    EXPECT_EQ(hand.player_bets[1], 4);
}

TEST(CoreApplyActionRaiseBug, ValidRaiseStillAccepted) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    hand.player_bets[0] = 4;
    hand.player_bets[1] = 2;
    hand.folded = {false, false};
    hand.min_raise = 8;

    // Raising by 6 gives total 8, exceeding current max bet 4 and meeting min_raise.
    EXPECT_TRUE(poker::applyAction(hand, &p2, "raise", 6))
        << "Valid raise should be accepted";
    EXPECT_EQ(hand.player_bets[1], 8);
}