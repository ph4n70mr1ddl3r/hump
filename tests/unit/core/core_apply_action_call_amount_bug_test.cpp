#include <gtest/gtest.h>
#include "core/hand.hpp"
#include "core/models/player.hpp"
#include "core/deck.hpp"

// Bug hunt: poker::applyAction accepted a "call" for any amount up to the
// player's stack, unlike the server-side validator
// (player_action::validateAction), which requires the exact amount needed
// to match the highest bet (or a short all-in call for the player's whole
// remaining stack), and a zero "call" (check) only when nothing is owed.
// In core, a player facing a bet could "call" 0 (or any amount short of
// matching it), be marked as having acted, and move the turn without
// putting in the chips owed; a player could also "call" far more than
// owed, becoming the highest bettor without going through raise
// validation (minimum raise, reopening the betting). A fold with a
// non-zero amount was likewise accepted and recorded in the history.

namespace {

struct CallAmountFixture {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Deck deck;
    Hand hand;

    CallAmountFixture() {
        // Blinds posted: player_bets {2, 4}, pot 6, stacks {198, 196}.
        // The small blind (p1) owes 2 more to call.
        poker::startHand(hand, deck, &p1, &p1, &p2);
    }

    void expectStateUnchangedAfterRejectedCall(int amount) {
        const int pot_before = hand.pot;
        const int stack_before = p1.stack;
        Player* actor_before = hand.current_player_to_act;

        EXPECT_FALSE(poker::applyAction(hand, &p1, "call", amount))
            << "Call of " << amount << " must be rejected";
        EXPECT_EQ(p1.stack, stack_before);
        EXPECT_EQ(hand.pot, pot_before);
        EXPECT_EQ(hand.player_bets, std::vector<int>({2, 4}));
        EXPECT_TRUE(hand.history.empty());
        EXPECT_EQ(hand.current_player_to_act, actor_before);
        EXPECT_FALSE(hand.has_acted[0]);
    }
};

} // namespace

TEST(CoreApplyActionCallAmount, ZeroCallFacingBetIsRejected) {
    CallAmountFixture f;
    f.expectStateUnchangedAfterRejectedCall(0);
}

TEST(CoreApplyActionCallAmount, UnderCallIsRejected) {
    CallAmountFixture f;
    f.expectStateUnchangedAfterRejectedCall(1);
}

TEST(CoreApplyActionCallAmount, OverCallIsRejected) {
    CallAmountFixture f;
    // Owing only 2, "calling" 50 makes p1 the highest bettor without a
    // raise ever being validated.
    f.expectStateUnchangedAfterRejectedCall(50);
}

TEST(CoreApplyActionCallAmount, PositiveCallWhenNothingOwedIsRejected) {
    CallAmountFixture f;
    ASSERT_TRUE(poker::applyAction(f.hand, &f.p1, "call", 2));
    ASSERT_EQ(f.hand.player_bets, std::vector<int>({4, 4}));

    const int stack_before = f.p2.stack;
    const int pot_before = f.hand.pot;

    EXPECT_FALSE(poker::applyAction(f.hand, &f.p2, "call", 10))
        << "With bets matched, a positive call amount would be a raise";
    EXPECT_EQ(f.p2.stack, stack_before);
    EXPECT_EQ(f.hand.pot, pot_before);
    EXPECT_EQ(f.hand.player_bets, std::vector<int>({4, 4}));
    EXPECT_EQ(f.hand.history.size(), 1u);
}

TEST(CoreApplyActionCallAmount, ExactCallStillAccepted) {
    CallAmountFixture f;
    EXPECT_TRUE(poker::applyAction(f.hand, &f.p1, "call", 2));
    EXPECT_EQ(f.hand.player_bets, std::vector<int>({4, 4}));
    EXPECT_EQ(f.hand.pot, 8);
    EXPECT_EQ(f.p1.stack, 196);
}

TEST(CoreApplyActionCallAmount, CheckWithZeroWhenNothingOwedAccepted) {
    CallAmountFixture f;
    ASSERT_TRUE(poker::applyAction(f.hand, &f.p1, "call", 2));

    EXPECT_TRUE(poker::applyAction(f.hand, &f.p2, "call", 0));
    EXPECT_EQ(f.hand.player_bets, std::vector<int>({4, 4}));
    EXPECT_EQ(f.hand.pot, 8);
}

TEST(CoreApplyActionCallAmount, ShortAllInCallStillAccepted) {
    Player p1{"p1", "Player1", 10, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    ASSERT_TRUE(poker::applyAction(hand, &p2, "raise", 50));

    // p1 owes 54 - 2 = 52 but has only 8 left: a call for the whole
    // remaining stack is a legitimate short all-in call.
    EXPECT_TRUE(poker::applyAction(hand, &p1, "call", 8));
    EXPECT_EQ(p1.stack, 0);
    EXPECT_EQ(hand.player_bets[0], 10);
}

TEST(CoreApplyActionCallAmount, FoldWithAmountIsRejected) {
    CallAmountFixture f;

    EXPECT_FALSE(poker::applyAction(f.hand, &f.p1, "fold", 5))
        << "A fold moves no chips, so its amount must be 0";
    EXPECT_EQ(f.hand.folded, std::vector<bool>({false, false}));
    EXPECT_TRUE(f.hand.history.empty());
}
