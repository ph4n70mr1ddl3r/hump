#include <gtest/gtest.h>
#include <optional>
#include "core/hand.hpp"
#include "core/deck.hpp"
#include "core/models/player.hpp"
#include "server/player_action.hpp"

namespace {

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
    ASSERT_EQ(f.hand.min_raise, common::constants::BIG_BLIND);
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
