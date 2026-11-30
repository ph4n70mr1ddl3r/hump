#include <gtest/gtest.h>
#include <optional>
#include "core/hand.hpp"
#include "core/models/player.hpp"
#include "core/pot.hpp"

namespace {

struct PotFixture {
    Player p1{"p1", "P1", 0, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "P2", 0, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Hand hand;

    PotFixture() {
        hand.players = {&p1, &p2};
        hand.player_bets = {0, 0};
        hand.folded = {false, false};
        hand.current_betting_round = BettingRound::SHOWDOWN;
        hand.min_raise = common::constants::BIG_BLIND;
    }
};

} // namespace

TEST(PotDistributionTest, WinnerReceivesMatchedPotExactlyOnce) {
    PotFixture f;
    f.hand.pot = 8;
    f.hand.player_bets = {4, 4};

    poker::calculateSidePots(f.hand);
    ASSERT_EQ(f.hand.side_pots.size(), 0u);
    ASSERT_EQ(f.hand.pot, 8);

    pot::distributePot(f.hand, {&f.p1});
    EXPECT_EQ(f.p1.stack, 8);
    EXPECT_EQ(f.p2.stack, 0);
    EXPECT_EQ(f.hand.pot, 0);
}

TEST(PotDistributionTest, UncalledExcessIsReturnedAndMatchedPotAwardedOnce) {
    PotFixture f;
    f.hand.pot = 150;
    f.hand.player_bets = {50, 100};

    poker::calculateSidePots(f.hand);
    ASSERT_EQ(f.hand.pot, 100);
    ASSERT_EQ(f.hand.side_pots.size(), 1u);
    EXPECT_EQ(f.hand.side_pots[0].amount, 50);
    EXPECT_EQ(f.hand.side_pots[0].eligible_players, std::vector<Player*>{&f.p2});

    pot::distributePot(f.hand, {&f.p1});
    EXPECT_EQ(f.p1.stack, 100);
    EXPECT_EQ(f.p2.stack, 50);
    EXPECT_EQ(f.p1.stack + f.p2.stack, 150);
    EXPECT_EQ(f.hand.side_pots.size(), 0u);
}

TEST(PotDistributionTest, FoldedContributionsStayInMainPot) {
    PotFixture f;
    f.hand.pot = 14;
    f.hand.player_bets = {10, 4};
    f.hand.folded = {true, false};

    poker::calculateSidePots(f.hand);
    ASSERT_EQ(f.hand.side_pots.size(), 0u);
    ASSERT_EQ(f.hand.pot, 14);

    pot::distributePot(f.hand, {&f.p2});
    EXPECT_EQ(f.p2.stack, 14);
    EXPECT_EQ(f.p1.stack, 0);
}
