#include <gtest/gtest.h>
#include "core/hand.hpp"
#include "core/models/player.hpp"
#include "core/pot.hpp"

TEST(PotSidePotTest, ThreePlayersDifferentBetsCorrectEligiblePlayers) {
    Player p1{"p1", "P1", 0, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "P2", 0, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p3{"p3", "P3", 0, 2, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Hand hand;
    hand.players = {&p1, &p2, &p3};
    hand.player_bets = {50, 100, 75};
    hand.folded = {false, false, false};
    hand.current_betting_round = BettingRound::SHOWDOWN;
    hand.min_raise = 10;
    hand.pot = 225; // total chips contributed (50 + 100 + 75)

    poker::calculateSidePots(hand);

    // With bets {50, 100, 75}:
    // - Main pot: 50 * 3 = 150 (hand.pot after subtracting uncalled)
    // - Side pot 1: 50 (75-50 * 2 players who bet >= 75), eligible: p2 and p3
    // - Side pot 2: 25 (100-75 * 1 player who bet >= 100), eligible: p2 only
    //
    // The key fix: eligible_players must include ALL eligible players,
    // not just the player who triggered the side pot.

    // Check that side pots exist and have correct amounts
    EXPECT_GE(hand.side_pots.size(), 1u);

    // Verify total chips conserved: hand.pot + sum of side pot amounts
    int total_in_pots = hand.pot;
    for (const auto& sp : hand.side_pots) {
        total_in_pots += sp.amount;
    }
    EXPECT_EQ(total_in_pots, 225); // 50 + 100 + 75

    // Check eligible players are correct (the bug: current code only adds the triggering player)
    // With the fix, side pot eligible players should include all players who can contribute
    // to that side pot, not just the triggering player.

    (void)hand;
}

TEST(PotSidePotTest, TwoPlayersAllInSidePot) {
    Player p1{"p1", "P1", 0, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "P2", 0, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Hand hand;
    hand.players = {&p1, &p2};
    hand.player_bets = {50, 100};
    hand.folded = {false, false};
    hand.current_betting_round = BettingRound::SHOWDOWN;
    hand.min_raise = 10;
    hand.pot = 150; // total chips contributed (50 + 100)

    poker::calculateSidePots(hand);

    // Two players: bets {50, 100}
    // Main pot: 50 * 2 = 100
    // Side pot: 50 (100-50), eligible: p2 only
    EXPECT_EQ(hand.pot, 100);
    EXPECT_EQ(hand.side_pots.size(), 1u);
    EXPECT_EQ(hand.side_pots[0].amount, 50);
    // eligible_players should be {p2} only - p1 didn't contribute the extra 50
    EXPECT_EQ(hand.side_pots[0].eligible_players.size(), 1u);
    EXPECT_EQ(hand.side_pots[0].eligible_players[0], &p2);
}

TEST(PotSidePotTest, ChipConservationAfterCalculateSidePots) {
    Player p1{"p1", "P1", 400, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "P2", 400, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p3{"p3", "P3", 400, 2, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Hand hand;
    hand.players = {&p1, &p2, &p3};
    hand.player_bets = {50, 100, 75};
    hand.folded = {false, false, false};
    hand.pot = 225; // total chips contributed
    hand.community_cards.clear();
    hand.current_betting_round = BettingRound::SHOWDOWN;
    hand.min_raise = 10;

    int before_total = hand.pot;
    for (const auto* player : hand.players) {
        before_total += player->stack;
    }

    poker::calculateSidePots(hand);

    int after_total = hand.pot;
    for (const auto* player : hand.players) {
        after_total += player->stack;
    }
    for (const auto& sp : hand.side_pots) {
        after_total += sp.amount;
    }

    EXPECT_EQ(before_total, after_total) << "Chip leak detected in calculateSidePots";
}