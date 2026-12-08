#include <gtest/gtest.h>
#include "core/models/hand.hpp"
#include "core/models/player.hpp"

// Bug hunt: betting round should be complete when an all-in player has not
// acted this round, since they cannot respond to any further bet. Only
// non-all-in players are required to have acted.

TEST(ShortAllInHasActedRoundCompletion, RoundCompletesWhenAllInPlayerHasNotActed) {
    Player p1{"p1", "P1", 100, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "P2", 0, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Hand hand;
    hand.players = {&p1, &p2};
    hand.player_bets = {100, 50}; // p2 all-in for less
    hand.folded = {false, false};
    hand.has_acted = {true, false}; // all-in p2 has not acted this round
    hand.current_betting_round = BettingRound::PREFLOP;
    hand.current_player_to_act = &p1;
    hand.min_raise = 100;

    EXPECT_TRUE(hand.isBettingRoundComplete());
}

TEST(ShortAllInHasActedRoundCompletion, RoundNotCompleteWhenNonAllInPlayerHasNotActed) {
    Player p1{"p1", "P1", 100, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "P2", 50, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Hand hand;
    hand.players = {&p1, &p2};
    hand.player_bets = {100, 50}; // p2 short but still has chips behind
    hand.folded = {false, false};
    hand.has_acted = {true, false}; // p2 has not acted
    hand.current_betting_round = BettingRound::PREFLOP;
    hand.current_player_to_act = &p2;
    hand.min_raise = 100;

    EXPECT_FALSE(hand.isBettingRoundComplete());
}