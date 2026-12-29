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

TEST(PotDistributionTest, SidePotIsAwardedToBestEligibleHand) {
    Player p1{"p1", "P1", 0, 0, {Card("Ah"), Card("Ad")}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "P2", 0, 1, {Card("Kh"), Card("Kd")}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p3{"p3", "P3", 0, 2, {Card("2c"), Card("3c")}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Hand hand;
    hand.players = {&p1, &p2, &p3};
    hand.player_bets = {50, 100, 100};
    hand.folded = {false, false, false};
    hand.community_cards = {Card("Qs"), Card("Jh"), Card("9c"), Card("7d"), Card("5s")};
    hand.pot = 250;
    hand.current_betting_round = BettingRound::SHOWDOWN;
    hand.min_raise = common::constants::BIG_BLIND;

    poker::calculateSidePots(hand);
    ASSERT_EQ(hand.pot, 150); // 3 players x 50 matched
    ASSERT_EQ(hand.side_pots.size(), 1u);
    ASSERT_EQ(hand.side_pots[0].amount, 100); // p2 and p3 x 50

    // p1 (short all-in) wins the main pot; the side pot goes to p2, the best
    // eligible hand among p2 and p3, not split among all eligible players.
    pot::distributePot(hand, {&p1});
    EXPECT_EQ(p1.stack, 150);
    EXPECT_EQ(p2.stack, 100);
    EXPECT_EQ(p3.stack, 0);
    EXPECT_EQ(hand.pot, 0);
    EXPECT_TRUE(hand.side_pots.empty());
}

TEST(PotDistributionTest, OddChipGoesToDealerButtonSeatInButtonOrder) {
    for (int dealer_seat = 0; dealer_seat < 2; ++dealer_seat) {
        Player p1{"p1", "P1", 0, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
        Player p2{"p2", "P2", 0, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

        Table table;
        table.dealer_button_position = dealer_seat;

        Hand hand;
        hand.table = &table;
        hand.players = {&p1, &p2};
        hand.player_bets = {4, 4};
        hand.folded = {false, false};
        hand.current_betting_round = BettingRound::SHOWDOWN;
        hand.min_raise = common::constants::BIG_BLIND;
        hand.pot = 9; // odd chip to split

        poker::calculateSidePots(hand);
        ASSERT_EQ(hand.side_pots.size(), 0u);
        ASSERT_EQ(hand.pot, 9);

        // Winners passed in raw seat order: distribution must still give
        // the odd chip to the dealer button seat first (button order).
        pot::distributePot(hand, {&p1, &p2});
        const int button_stack = (dealer_seat == 0) ? p1.stack : p2.stack;
        const int other_stack = (dealer_seat == 0) ? p2.stack : p1.stack;
        EXPECT_EQ(button_stack, 5) << "dealer seat " << dealer_seat;
        EXPECT_EQ(other_stack, 4) << "dealer seat " << dealer_seat;
        EXPECT_EQ(hand.pot, 0);
    }
}
