#include <gtest/gtest.h>
#include <optional>
#include <algorithm>
#include "core/hand.hpp"
#include "core/deck.hpp"
#include "core/models/player.hpp"
#include "server/player_action.hpp"

// Bug hunt: computeActionOptions only offered "raise" when the player's
// stack covered the full minimum raise (max_raise >= min_raise). But
// validateAction explicitly accepts a short all-in raise: putting in the
// whole remaining stack is legal when it takes the player's total bet
// above the current maximum, even if it cannot reach min_raise (see
// all_in_short_raise_validation_test). A short-stacked player in that
// spot was therefore never offered the all-in raise the server would
// accept -- mirroring the earlier short all-in *call* bug, but for raises.
// The advertised min_raise must also be capped at the stack in that case:
// it is the smallest (only) legal raise amount, and an uncapped value
// above max_raise makes the bot throw and fold by default.

namespace {

struct Fixture {
    Player sb{"sb", "SB", 400, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player bb{"bb", "BB", 400, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Deck deck;
    Hand hand;

    Fixture() {
        poker::startHand(hand, deck, &sb, &sb, &bb);
        hand.current_player_to_act = &bb;
    }
};

bool offers(const player_action::ActionRequestOptions& opts, const std::string& action) {
    return std::find(opts.possible_actions.begin(), opts.possible_actions.end(), action) !=
           opts.possible_actions.end();
}

} // namespace

TEST(ActionRequestShortAllInRaise, ShortAllInRaiseBelowMinRaiseIsOffered) {
    Fixture f;
    // SB has bet 20 this round, BB is in for 10 and has only 15 behind:
    // a full raise needs 20 more to reach the min-raise total of 30.
    f.hand.player_bets = {20, 10};
    f.hand.min_raise = 30;
    f.bb.stack = 15;

    // The all-in raise (total 25) is legal even though it is below the
    // minimum raise: it puts in the whole stack and beats the bet of 20.
    ASSERT_TRUE(player_action::validateAction(f.hand, f.bb, "raise", 15));

    auto opts = player_action::computeActionOptions(f.hand, f.bb);

    EXPECT_TRUE(offers(opts, "raise"))
        << "A legal short all-in raise must be offered in action_request";
    EXPECT_EQ(opts.max_raise, 15);
    // The only legal raise amount is the whole stack, so the advertised
    // minimum must be capped at max_raise; otherwise the advertised
    // range [min_raise, max_raise] is empty and no offered amount works.
    EXPECT_EQ(opts.min_raise, 15);
    EXPECT_LE(opts.min_raise, opts.max_raise);
    EXPECT_TRUE(player_action::validateAction(f.hand, f.bb, "raise", opts.min_raise));
    EXPECT_TRUE(player_action::validateAction(f.hand, f.bb, "raise", opts.max_raise));
}

TEST(ActionRequestShortAllInRaise, ShortAllInRaiseWhenBetsMatchedIsOffered) {
    Fixture f;
    // Bets matched at 20, so BB owes nothing. BB has 10 behind, less
    // than the 20 additional chips a minimum raise to 40 would need,
    // but an all-in raise to 30 is still a legal raise above the bet.
    f.hand.player_bets = {20, 20};
    f.hand.min_raise = 40;
    f.bb.stack = 10;

    ASSERT_TRUE(player_action::validateAction(f.hand, f.bb, "raise", 10));

    auto opts = player_action::computeActionOptions(f.hand, f.bb);

    EXPECT_TRUE(offers(opts, "raise"));
    EXPECT_EQ(opts.call_amount, 0);
    EXPECT_EQ(opts.min_raise, 10);
    EXPECT_EQ(opts.max_raise, 10);
    EXPECT_TRUE(player_action::validateAction(f.hand, f.bb, "raise", opts.min_raise));
}

TEST(ActionRequestShortAllInRaise, AllInForExactlyTheBetOwedIsNotARaise) {
    Fixture f;
    // BB's whole stack only reaches the current bet: that is an all-in
    // call, not a raise, and must not be offered as one.
    f.hand.player_bets = {20, 10};
    f.hand.min_raise = 30;
    f.bb.stack = 10;

    ASSERT_TRUE(player_action::validateAction(f.hand, f.bb, "call", 10));
    ASSERT_FALSE(player_action::validateAction(f.hand, f.bb, "raise", 10));

    auto opts = player_action::computeActionOptions(f.hand, f.bb);

    EXPECT_TRUE(offers(opts, "call"));
    EXPECT_EQ(opts.call_amount, 10);
    EXPECT_FALSE(offers(opts, "raise"));
}

TEST(ActionRequestShortAllInRaise, AllInBelowTheBetOwedIsNotARaise) {
    Fixture f;
    // BB's whole stack does not even reach SB's bet of 100.
    f.hand.player_bets = {100, 4};
    f.hand.min_raise = 196;
    f.bb.stack = 50;

    auto opts = player_action::computeActionOptions(f.hand, f.bb);

    EXPECT_TRUE(offers(opts, "call"));
    EXPECT_EQ(opts.call_amount, 50);
    EXPECT_FALSE(offers(opts, "raise"));
}

TEST(ActionRequestShortAllInRaise, FullMinRaiseStillAdvertisedWhenStackCoversIt) {
    Fixture f;
    f.hand.player_bets = {20, 4};
    f.hand.min_raise = 36;
    f.bb.stack = 400;

    auto opts = player_action::computeActionOptions(f.hand, f.bb);

    EXPECT_TRUE(offers(opts, "raise"));
    // Unchanged behaviour when the stack can reach the minimum raise.
    EXPECT_EQ(opts.min_raise, 32);
    EXPECT_EQ(opts.max_raise, 400);
    EXPECT_TRUE(player_action::validateAction(f.hand, f.bb, "raise", opts.min_raise));
    EXPECT_TRUE(player_action::validateAction(f.hand, f.bb, "raise", opts.max_raise));
}
