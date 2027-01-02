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
    // not just the triggering player, and must be based on the side pot's
    // bet threshold, not just the overall matched_bet.

    // Check that side pots exist and have correct amounts
    EXPECT_GE(hand.side_pots.size(), 1u);

    // Verify total chips conserved: hand.pot + sum of side pot amounts
    int total_in_pots = hand.pot;
    for (const auto& sp : hand.side_pots) {
        total_in_pots += sp.amount;
    }
    EXPECT_EQ(total_in_pots, 225); // 50 + 100 + 75

    // Check eligible players are correct
    // Side pot with amount 50: eligible should be p2 and p3 (both bet >= 75)
    // Side pot with amount 25: eligible should be p2 only (player who bet >= 100)
    // Note: eligible_players are added in bet-amount sorted order, so check
    // the set of players regardless of order.
    ASSERT_GE(hand.side_pots.size(), 2u);

    // Find the side pot with amount 50 (beyond bet 75)
    const SidePot* pot_50 = nullptr;
    // Find the side pot with amount 25 (beyond bet 100)
    const SidePot* pot_25 = nullptr;

    for (const auto& sp : hand.side_pots) {
        if (sp.amount == 50) pot_50 = &sp;
        if (sp.amount == 25) pot_25 = &sp;
    }

    // Side pot with amount 50: eligible should contain p2 and p3
    ASSERT_NE(pot_50, nullptr) << "Should find side pot with amount 50";
    // Check that both p2 and p3 are in eligible players (order may vary)
    bool has_p2_50 = std::find(pot_50->eligible_players.begin(), pot_50->eligible_players.end(), &p2) != pot_50->eligible_players.end();
    bool has_p3_50 = std::find(pot_50->eligible_players.begin(), pot_50->eligible_players.end(), &p3) != pot_50->eligible_players.end();
    EXPECT_TRUE(has_p2_50) << "Side pot 50 should have p2 as eligible player";
    EXPECT_TRUE(has_p3_50) << "Side pot 50 should have p3 as eligible player";
    EXPECT_EQ(pot_50->eligible_players.size(), 2u) << "Side pot 50 should have exactly 2 eligible players";

    // Side pot with amount 25: eligible should be p2 only
    ASSERT_NE(pot_25, nullptr) << "Should find side pot with amount 25";
    EXPECT_EQ(pot_25->eligible_players.size(), 1u) << "Side pot 25 should have exactly 1 eligible player";
    EXPECT_EQ(pot_25->eligible_players[0], &p2) << "Side pot 25 eligible player should be p2";

    // Verify total chips conserved
    total_in_pots = hand.pot;
    for (const auto& sp : hand.side_pots) {
        total_in_pots += sp.amount;
    }
    EXPECT_EQ(total_in_pots, 225);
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
TEST(TotalPotAmount, SumsMainPotAndSidePots) {
    Player p1{"p1", "P1", 400, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "P2", 400, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Hand hand;
    hand.players = {&p1, &p2};
    hand.player_bets = {50, 100};
    hand.folded = {false, false};
    hand.current_betting_round = BettingRound::SHOWDOWN;
    hand.min_raise = 10;
    hand.pot = 150;

    // Before side pots exist the total is just the main pot.
    EXPECT_EQ(pot::totalPotAmount(hand), 150);

    poker::calculateSidePots(hand);
    // Bets {50, 100}: main pot 100, side pot 50 (uncalled excess kept as a
    // one-eligible side pot), so the total is unchanged: 150.
    EXPECT_EQ(pot::totalPotAmount(hand), 150);
    EXPECT_EQ(hand.pot + (hand.side_pots.empty() ? 0 : hand.side_pots[0].amount),
              pot::totalPotAmount(hand));
}

TEST(TotalPotAmount, EmptyHandAndNegativePotAreClamped) {
    Hand hand; // no players, no pots
    // Hand is an aggregate without default member initializers, so pot must
    // be set explicitly before it is read.
    hand.pot = 0;
    EXPECT_EQ(pot::totalPotAmount(hand), 0);

    hand.pot = -5; // defensive: calculateSidePots clamps, callers may not
    EXPECT_EQ(pot::totalPotAmount(hand), 0);
}

TEST(TotalPotAmount, IgnoresZeroAndNegativeSidePotAmounts) {
    Player p1{"p1", "P1", 400, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "P2", 400, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Hand hand;
    hand.players = {&p1, &p2};
    hand.pot = 100;
    SidePot settled;
    settled.amount = 0;     // already distributed (distributePot zeroes these)
    settled.eligible_players = {&p1};
    SidePot bogus;
    bogus.amount = -7;      // defensive: never counted toward the total
    bogus.eligible_players = {&p2};
    hand.side_pots = {settled, bogus};

    EXPECT_EQ(pot::totalPotAmount(hand), 100);
}
