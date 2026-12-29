#include <gtest/gtest.h>
#include <algorithm>
#include <optional>
#include "core/hand.hpp"
#include "core/deck.hpp"
#include "core/models/player.hpp"
#include "core/models/table.hpp"
#include "server/player_action.hpp"

namespace {

bool offers(const player_action::ActionRequestOptions& opts, const std::string& action) {
    return std::find(opts.possible_actions.begin(), opts.possible_actions.end(), action) !=
           opts.possible_actions.end();
}

struct RaiseFixture {
    Player sb{"sb", "SB", 400, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player bb{"bb", "BB", 400, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Deck deck;
    Hand hand;

    RaiseFixture() {
        poker::startHand(hand, deck, &sb, &sb, &bb);
    }
};

} // namespace

TEST(PlayerActionTest, RaiseSetsMinRaiseToNewTotalPlusIncrement) {
    RaiseFixture f;
    // Preflop minimum raise-to is one big blind above the current bet (BB).
    ASSERT_EQ(f.hand.min_raise, common::constants::BIG_BLIND * 2);
    ASSERT_EQ(f.hand.player_bets[0], common::constants::SMALL_BLIND);
    ASSERT_EQ(f.hand.player_bets[1], common::constants::BIG_BLIND);

    // SB has posted 2. Raising by 8 makes the total bet 10, a raise of 6
    // over the big blind of 4.
    ASSERT_TRUE(player_action::applyAction(f.hand, f.sb, "raise", 8));
    EXPECT_EQ(f.hand.player_bets[0], 10);

    // Under NLHE the next raise must be at least the previous total bet
    // plus the size of the previous raise: 10 + 6 = 16.
    EXPECT_EQ(f.hand.min_raise, 16);
}

TEST(PlayerActionTest, PreflopRaiseCannotBeJustACallOfBigBlind) {
    RaiseFixture f;
    // SB posted 2, BB is 4. "Raising" by 2 would only match the BB (total 4),
    // which is a call, not a legal raise. Min raise-to preflop is 8 total.
    EXPECT_FALSE(player_action::validateAction(f.hand, f.sb, "raise", 2));
    EXPECT_FALSE(player_action::applyAction(f.hand, f.sb, "raise", 2));

    // Minimum legal raise is to 8 total => SB adds 6 more (2 + 6 = 8).
    EXPECT_FALSE(player_action::validateAction(f.hand, f.sb, "raise", 5));
    EXPECT_TRUE(player_action::validateAction(f.hand, f.sb, "raise", 6));
    EXPECT_TRUE(player_action::applyAction(f.hand, f.sb, "raise", 6));
    EXPECT_EQ(f.hand.player_bets[0], 8);
    EXPECT_EQ(f.hand.min_raise, 12); // raise size was 4 (8-4), so next min is 12
}

TEST(PlayerActionTest, ReRaiseBelowCurrentBetIsRejected) {
    RaiseFixture f;
    ASSERT_TRUE(player_action::applyAction(f.hand, f.sb, "raise", 8));
    ASSERT_EQ(f.hand.player_bets[0], 10);

    // BB has posted 4, so raising by 2 would put in only 6 total - less
    // than the current bet of 10. It must not be accepted as a raise.
    EXPECT_FALSE(player_action::validateAction(f.hand, f.bb, "raise", 2));
    EXPECT_FALSE(player_action::applyAction(f.hand, f.bb, "raise", 2));
    EXPECT_EQ(f.hand.player_bets[1], common::constants::BIG_BLIND);
    EXPECT_EQ(f.hand.min_raise, 16);
}

TEST(PlayerActionTest, LimpingDoesNotEndPreflopBeforeBigBlindActs) {
    RaiseFixture f;
    ASSERT_EQ(f.hand.current_player_to_act, &f.sb);

    // SB limps by calling the extra 2 to match the big blind of 4. The
    // big blind must still get the option to check or raise.
    ASSERT_TRUE(player_action::applyAction(f.hand, f.sb, "call", 2));
    EXPECT_EQ(f.hand.current_betting_round, BettingRound::PREFLOP);
    EXPECT_EQ(f.hand.current_player_to_act, &f.bb);
    EXPECT_TRUE(f.hand.community_cards.empty());
    EXPECT_EQ(f.hand.player_bets[0], 4);
    EXPECT_EQ(f.hand.player_bets[1], 4);

    ASSERT_TRUE(player_action::applyAction(f.hand, f.bb, "call", 0));
    EXPECT_EQ(f.hand.current_betting_round, BettingRound::FLOP);
    // Heads-up postflop: big blind acts first.
    EXPECT_EQ(f.hand.current_player_to_act, &f.bb);
    EXPECT_EQ(f.hand.community_cards.size(), 3u);
}

TEST(PlayerActionTest, CheckOnFlopDoesNotEndRoundBeforeOpponentActs) {
    RaiseFixture f;
    ASSERT_TRUE(player_action::applyAction(f.hand, f.sb, "call", 2));
    ASSERT_TRUE(player_action::applyAction(f.hand, f.bb, "call", 0));
    ASSERT_EQ(f.hand.current_betting_round, BettingRound::FLOP);
    // Heads-up postflop: big blind acts first.
    ASSERT_EQ(f.hand.current_player_to_act, &f.bb);

    // One check is not a completed round - the other player still acts.
    ASSERT_TRUE(player_action::applyAction(f.hand, f.bb, "call", 0));
    EXPECT_EQ(f.hand.current_betting_round, BettingRound::FLOP);
    EXPECT_EQ(f.hand.current_player_to_act, &f.sb);
    EXPECT_EQ(f.hand.community_cards.size(), 3u);

    ASSERT_TRUE(player_action::applyAction(f.hand, f.sb, "call", 0));
    EXPECT_EQ(f.hand.current_betting_round, BettingRound::TURN);
    EXPECT_EQ(f.hand.community_cards.size(), 4u);
}

TEST(PlayerActionTest, RaiseReopensBettingForPlayerWhoAlreadyActed) {
    RaiseFixture f;
    ASSERT_TRUE(player_action::applyAction(f.hand, f.sb, "call", 2));

    // BB raises to 12; SB has already limped but must still answer the raise.
    ASSERT_TRUE(player_action::applyAction(f.hand, f.bb, "raise", 8));
    EXPECT_EQ(f.hand.current_betting_round, BettingRound::PREFLOP);
    EXPECT_EQ(f.hand.current_player_to_act, &f.sb);
    EXPECT_EQ(f.hand.player_bets[1], 12);

    ASSERT_TRUE(player_action::applyAction(f.hand, f.sb, "call", 8));
    EXPECT_EQ(f.hand.current_betting_round, BettingRound::FLOP);
    EXPECT_EQ(f.hand.community_cards.size(), 3u);
    EXPECT_EQ(f.hand.player_bets[0], 0);
    EXPECT_EQ(f.hand.player_bets[1], 0);
}

TEST(PlayerActionTest, MinRaiseResetsAtStartOfEachBettingRound) {
    RaiseFixture f;
    ASSERT_TRUE(player_action::applyAction(f.hand, f.sb, "raise", 100));
    ASSERT_TRUE(player_action::applyAction(f.hand, f.bb, "call", 98));
    ASSERT_EQ(f.hand.current_betting_round, BettingRound::FLOP);

    // The preflop minimum no longer applies once a new street begins.
    // Heads-up postflop: big blind acts first.
    EXPECT_EQ(f.hand.current_player_to_act, &f.bb);
    EXPECT_EQ(f.hand.min_raise, common::constants::BIG_BLIND);
    EXPECT_TRUE(player_action::validateAction(f.hand, f.bb, "raise", 20));

    ASSERT_TRUE(player_action::applyAction(f.hand, f.bb, "raise", 20));
    // A bet of 20 sets the next minimum raise to 40 (20 + 20).
    EXPECT_EQ(f.hand.min_raise, 40);
}

TEST(PlayerActionTest, FoldToWinDoesNotAdvanceBettingRoundOrDealCommunityCards) {
    RaiseFixture f;
    ASSERT_EQ(f.hand.current_betting_round, BettingRound::PREFLOP);
    ASSERT_TRUE(f.hand.community_cards.empty());
    int pot_before = f.hand.pot;
    int sb_bet_before = f.hand.player_bets[0];
    int bb_bet_before = f.hand.player_bets[1];

    ASSERT_TRUE(player_action::applyAction(f.hand, f.sb, "fold", 0));

    EXPECT_TRUE(f.hand.folded[0]);
    EXPECT_FALSE(f.hand.folded[1]);
    EXPECT_EQ(f.hand.current_betting_round, BettingRound::PREFLOP);
    EXPECT_TRUE(f.hand.community_cards.empty());
    EXPECT_EQ(f.hand.pot, pot_before);
    EXPECT_EQ(f.hand.player_bets[0], sb_bet_before);
    EXPECT_EQ(f.hand.player_bets[1], bb_bet_before);
    EXPECT_TRUE(poker::isHandComplete(f.hand));
    EXPECT_EQ(f.hand.last_advanced_round, BettingRound::SHOWDOWN);
}

TEST(PlayerActionTest, PostflopActionStartsWithBigBlindInHeadsUp) {
    RaiseFixture f;
    ASSERT_TRUE(player_action::applyAction(f.hand, f.sb, "call", 2));
    ASSERT_TRUE(player_action::applyAction(f.hand, f.bb, "call", 0));
    ASSERT_EQ(f.hand.current_betting_round, BettingRound::FLOP);

    // Heads-up rule: preflop the button/SB acts first, postflop the BB acts first.
    EXPECT_EQ(f.hand.current_player_to_act, &f.bb);

    ASSERT_TRUE(player_action::applyAction(f.hand, f.bb, "call", 0));
    EXPECT_EQ(f.hand.current_betting_round, BettingRound::FLOP);
    EXPECT_EQ(f.hand.current_player_to_act, &f.sb);

    ASSERT_TRUE(player_action::applyAction(f.hand, f.sb, "call", 0));
    EXPECT_EQ(f.hand.current_betting_round, BettingRound::TURN);
    EXPECT_EQ(f.hand.current_player_to_act, &f.bb);
}

TEST(PlayerActionTest, AllInRaiseWaitsForOpponentBeforeRunningOutBoard) {
    RaiseFixture f;
    // SB shoves all-in (398 remaining on top of the 2-chip small blind).
    ASSERT_TRUE(player_action::applyAction(f.hand, f.sb, "raise", 398));
    EXPECT_EQ(f.hand.current_betting_round, BettingRound::PREFLOP);
    EXPECT_EQ(f.hand.current_player_to_act, &f.bb);
    EXPECT_TRUE(f.hand.community_cards.empty())
        << "Board must not run out while the opponent still owes a response";

    // BB calls the all-in (396 remaining after the 4-chip big blind). Both
    // players are now all-in and the board runs out to showdown.
    ASSERT_TRUE(player_action::applyAction(f.hand, f.bb, "call", 396));
    EXPECT_EQ(f.hand.current_betting_round, BettingRound::SHOWDOWN);
    EXPECT_EQ(f.hand.current_player_to_act, nullptr);
    EXPECT_EQ(f.hand.community_cards.size(), 5u);
}

TEST(PlayerActionTest, ShortAllInRaiseDoesNotReopenBettingForPlayerWhoActed) {
    RaiseFixture f;
    // SB raises to a total bet of 20 (18 more on top of the 2-chip blind).
    // Current max is 4, raise size is 16, so the next minimum raise-to is 36.
    ASSERT_TRUE(player_action::applyAction(f.hand, f.sb, "raise", 18));
    ASSERT_EQ(f.hand.player_bets[0], 20);
    ASSERT_EQ(f.hand.min_raise, 36);
    ASSERT_TRUE(f.hand.has_acted[0]);

    // BB is short-stacked: putting in the whole remaining 26 (32 needed to
    // reach the minimum raise-to) is a short all-in raise to a total of 30.
    f.bb.stack = 26;
    f.hand.current_player_to_act = &f.bb;
    ASSERT_TRUE(player_action::validateAction(f.hand, f.bb, "raise", 26));
    ASSERT_TRUE(player_action::applyAction(f.hand, f.bb, "raise", 26));
    ASSERT_EQ(f.hand.player_bets[1], 30);
    ASSERT_EQ(f.bb.stack, 0);
    EXPECT_EQ(f.hand.min_raise, 36);

    // The short all-in raise does not reopen the action for SB, who already
    // acted at this bet level: SB may call or fold, but not raise.
    EXPECT_TRUE(f.hand.has_acted[0]);
    auto opts = player_action::computeActionOptions(f.hand, f.sb);
    EXPECT_TRUE(offers(opts, "fold"));
    EXPECT_TRUE(offers(opts, "call"));
    EXPECT_FALSE(offers(opts, "raise"));
    EXPECT_EQ(opts.call_amount, 10);
    EXPECT_FALSE(player_action::validateAction(f.hand, f.sb, "raise", 16))
        << "A short all-in raise must not reopen betting for a player who acted";
    EXPECT_TRUE(player_action::validateAction(f.hand, f.sb, "call", 10));

    ASSERT_TRUE(player_action::applyAction(f.hand, f.sb, "call", 10));
    EXPECT_EQ(f.hand.current_betting_round, BettingRound::SHOWDOWN);
    EXPECT_EQ(f.hand.current_player_to_act, nullptr);
}

TEST(PlayerActionTest, FullRaiseReopensBettingForPlayerWhoActed) {
    RaiseFixture f;
    ASSERT_TRUE(player_action::applyAction(f.hand, f.sb, "raise", 18));
    ASSERT_EQ(f.hand.player_bets[0], 20);
    ASSERT_EQ(f.hand.min_raise, 36);

    // BB makes a full re-raise to a total of 50 (>= min-raise total 36).
    ASSERT_TRUE(player_action::applyAction(f.hand, f.bb, "raise", 46));
    ASSERT_EQ(f.hand.player_bets[1], 50);
    EXPECT_EQ(f.hand.min_raise, 80); // 50 + (50 - 20)
    EXPECT_FALSE(f.hand.has_acted[0]) << "A full raise reopens the action";

    auto opts = player_action::computeActionOptions(f.hand, f.sb);
    EXPECT_TRUE(offers(opts, "raise"));
    EXPECT_EQ(opts.min_raise, 60); // 80 total - 20 already bet
    EXPECT_TRUE(player_action::validateAction(f.hand, f.sb, "raise", 60));
    EXPECT_FALSE(player_action::validateAction(f.hand, f.sb, "raise", 59));
}
