#include <gtest/gtest.h>
#include "core/hand.hpp"
#include "core/models/player.hpp"
#include "core/pot.hpp"
#include "server/player_action.hpp"

// Bug: player_action::applyAction resets player_bets to 0 when a betting
// round completes. If the round ended because a short-stacked player
// called all-in for less than the opponent's bet, the opponent's excess
// over the matched amount is uncalled. Resetting the bets erases that
// information before TableManager::endHand calculates side pots, so the
// excess stays in the pot and is awarded to the hand winner instead of
// being returned to the bettor. These tests pin the matched-pot outcome.

namespace {

struct RiverFixture {
    // p2 starts with 300, bets 100 on the river; p1 has 50 behind and
    // calls all-in. Prior streets contributed 100 to the pot.
    Player p1{"p1", "Player1", 50, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 300, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Hand hand;

    RiverFixture() {
        hand.players = {&p1, &p2};
        hand.player_bets = {0, 0};
        hand.folded = {false, false};
        hand.has_acted = {false, false};
        hand.pot = 100;
        hand.current_betting_round = BettingRound::RIVER;
        hand.min_raise = common::constants::BIG_BLIND;
        hand.current_player_to_act = &p2;
    }
};

} // namespace

TEST(UncalledExcessOnRoundAdvance, RiverShortAllInCallDoesNotAwardUncalledExcessToWinner) {
    RiverFixture f;

    // p2 bets 100 on the river.
    ASSERT_TRUE(player_action::applyAction(f.hand, f.p2, "raise", 100));
    ASSERT_EQ(f.p2.stack, 200);
    ASSERT_EQ(f.hand.pot, 200);

    // p1 calls all-in for his last 50 (short all-in call).
    ASSERT_TRUE(player_action::applyAction(f.hand, f.p1, "call", 50));
    ASSERT_EQ(f.p1.stack, 0);

    // River betting is complete and the hand is at showdown.
    ASSERT_EQ(f.hand.current_betting_round, BettingRound::SHOWDOWN);
    EXPECT_EQ(f.hand.current_player_to_act, nullptr);

    // Mirror TableManager::endHand: split side pots, then award to p1,
    // who holds the winning hand in this scenario.
    poker::calculateSidePots(f.hand);
    pot::distributePot(f.hand, {&f.p1});

    // Matched pot is 100 (prior) + 50 + 50 = 200, all to p1. p2's
    // uncalled 50 comes back to p2 regardless of who wins the hand.
    EXPECT_EQ(f.p1.stack, 200);
    EXPECT_EQ(f.p2.stack, 250);
    EXPECT_EQ(f.hand.pot, 0);
}

TEST(UncalledExcessOnRoundAdvance, MatchedBetsAreNotReturnedOnRoundAdvance) {
    RiverFixture f;
    f.p1.stack = 300;
    f.hand.current_betting_round = BettingRound::FLOP;

    ASSERT_TRUE(player_action::applyAction(f.hand, f.p2, "raise", 100));
    ASSERT_TRUE(player_action::applyAction(f.hand, f.p1, "call", 100));

    ASSERT_EQ(f.hand.current_betting_round, BettingRound::TURN);
    // Both bets were matched, so nothing is returned: the full 200 from
    // this round stays in the pot.
    EXPECT_EQ(f.p2.stack, 200);
    EXPECT_EQ(f.p1.stack, 200);
    EXPECT_EQ(f.hand.pot, 300);
}

TEST(UncalledExcessOnRoundAdvance, FlopShortAllInReturnsExcessWhenRoundAdvances) {
    RiverFixture f;
    f.hand.current_betting_round = BettingRound::FLOP;

    ASSERT_TRUE(player_action::applyAction(f.hand, f.p2, "raise", 100));
    ASSERT_TRUE(player_action::applyAction(f.hand, f.p1, "call", 50));

    // With p1 all-in and p2 the only active player with chips, no further
    // betting is possible: the board runs out to showdown.
    ASSERT_EQ(f.hand.current_betting_round, BettingRound::SHOWDOWN);
    EXPECT_EQ(f.hand.current_player_to_act, nullptr);
    // The uncalled 50 is returned as soon as the flop round completes,
    // so it can never be won by p1 on a later street.
    EXPECT_EQ(f.p2.stack, 250);
    EXPECT_EQ(f.p1.stack, 0);
    EXPECT_EQ(f.hand.pot, 200);
}
