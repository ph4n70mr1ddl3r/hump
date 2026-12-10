#include <gtest/gtest.h>
#include <optional>
#include <algorithm>
#include "core/hand.hpp"
#include "core/deck.hpp"
#include "core/models/player.hpp"
#include "server/player_action.hpp"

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

// Bug: GameSession::sendActionRequest only offered "call" when the player
// could cover the full call amount (stack >= call_amount). A short-stacked
// player facing a larger bet was therefore never offered the all-in call
// that validateAction() explicitly accepts, leaving them only fold. The
// advertised call_amount was also the full amount owed, which exceeds a
// short stack and would be rejected by the server if the client sent it.
TEST(ActionRequestOptionsTest, ShortStackFacingLargerBetIsOfferedAllInCall) {
    Fixture f;
    // SB has bet 100 this round, BB is in for the 4-chip blind and has
    // only 50 chips behind: a full call would be 96.
    f.hand.player_bets = {100, 4};
    f.hand.min_raise = 196;
    f.bb.stack = 50;

    auto opts = player_action::computeActionOptions(f.hand, f.bb);

    EXPECT_TRUE(offers(opts, "fold"));
    EXPECT_TRUE(offers(opts, "call"));
    // Cannot reach the minimum raise, so no raise (not even a short
    // all-in raise the bot could size inside [min_raise, max_raise]).
    EXPECT_FALSE(offers(opts, "raise"));

    // The advertised call amount must be what the player would actually
    // put in (their whole stack), and the server must accept it.
    EXPECT_EQ(opts.call_amount, 50);
    EXPECT_TRUE(player_action::validateAction(f.hand, f.bb, "call", opts.call_amount));
    EXPECT_FALSE(player_action::validateAction(f.hand, f.bb, "call", 96));
}

// Bug (same code path): max_raise was advertised as stack - call_amount.
// Raise amounts in this protocol are additional chips beyond the player's
// current bet, so the maximum legal raise amount is the player's whole
// stack; subtracting the call amount understated an all-in raise by the
// amount needed to call.
TEST(ActionRequestOptionsTest, MaxRaiseIsWholeStackNotStackMinusCall) {
    Fixture f;
    f.hand.player_bets = {20, 4};
    f.hand.min_raise = 36;

    auto opts = player_action::computeActionOptions(f.hand, f.bb);

    EXPECT_TRUE(offers(opts, "call"));
    EXPECT_EQ(opts.call_amount, 16);
    EXPECT_EQ(opts.min_raise, 32); // additional chips: 36 total - 4 already bet
    EXPECT_EQ(opts.max_raise, f.bb.stack);
    EXPECT_TRUE(offers(opts, "raise"));
    EXPECT_TRUE(player_action::validateAction(f.hand, f.bb, "raise", opts.min_raise));
    EXPECT_TRUE(player_action::validateAction(f.hand, f.bb, "raise", opts.max_raise));
}

TEST(ActionRequestOptionsTest, CheckIsOfferedAsCallZeroWhenNothingToCall) {
    Fixture f;
    f.hand.player_bets = {4, 4};

    auto opts = player_action::computeActionOptions(f.hand, f.bb);

    EXPECT_EQ(opts.call_amount, 0);
    EXPECT_TRUE(offers(opts, "call"));
    EXPECT_TRUE(player_action::validateAction(f.hand, f.bb, "call", opts.call_amount));
}

TEST(ActionRequestOptionsTest, PlayerWithNoChipsIsOfferedNeitherCallNorRaise) {
    Fixture f;
    f.hand.player_bets = {20, 4};
    f.hand.min_raise = 36;
    f.bb.stack = 0;

    auto opts = player_action::computeActionOptions(f.hand, f.bb);

    EXPECT_EQ(opts.call_amount, 0);
    EXPECT_FALSE(offers(opts, "call"));
    EXPECT_FALSE(offers(opts, "raise"));
}
