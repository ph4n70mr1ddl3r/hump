#include <gtest/gtest.h>
#include "core/hand.hpp"
#include "core/models/player.hpp"
#include "core/deck.hpp"

TEST(CoreApplyActionShortAllInRaise, AcceptsAllInRaiseBelowMinRaiseTotal) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    // p1 raises to total 8 (min raise becomes 12).
    ASSERT_TRUE(poker::applyAction(hand, &p1, "raise", 6));
    ASSERT_EQ(hand.player_bets[0], 8);
    ASSERT_EQ(hand.min_raise, 12);

    // p2 is short-stacked: can raise all-in to total 9, below min-raise-to 12.
    p2.stack = 5;
    hand.current_player_to_act = &p2;

    EXPECT_TRUE(poker::applyAction(hand, &p2, "raise", 5));
    EXPECT_EQ(hand.player_bets[1], 9);
    EXPECT_EQ(p2.stack, 0);
    // Short all-in raise must not lower the minimum raise-to.
    EXPECT_EQ(hand.min_raise, 12);
}

TEST(CoreApplyActionShortAllInRaise, RejectsNonAllInRaiseBelowMinRaiseTotal) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    ASSERT_TRUE(poker::applyAction(hand, &p1, "raise", 6));
    ASSERT_EQ(hand.min_raise, 12);

    hand.current_player_to_act = &p2;
    // Not all-in, total would be 9 (< 12). Stack remains 196 after posting BB.
    EXPECT_FALSE(poker::applyAction(hand, &p2, "raise", 5));
    EXPECT_EQ(hand.player_bets[1], 4);
    EXPECT_EQ(p2.stack, 196);
}
