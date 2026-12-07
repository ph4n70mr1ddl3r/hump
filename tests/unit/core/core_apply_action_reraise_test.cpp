#include <gtest/gtest.h>
#include "core/hand.hpp"
#include "core/models/player.hpp"
#include "core/deck.hpp"

TEST(CoreApplyActionRaise, ReRaiseAcceptsExactMinRaiseTotal) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    // p1 (SB, current bet 2) raises by 6: total bet becomes 8, min_raise becomes 12.
    ASSERT_TRUE(poker::applyAction(hand, &p1, "raise", 6));
    ASSERT_EQ(hand.player_bets[0], 8);
    ASSERT_EQ(hand.min_raise, 12);

    // p2 (BB, current bet 4) re-raises by 8: total bet becomes 12.
    // This meets the min-raise total exactly and must be accepted.
    EXPECT_TRUE(poker::applyAction(hand, &p2, "raise", 8));
    EXPECT_EQ(hand.player_bets[1], 12);
}

TEST(CoreApplyActionRaise, ReRaiseRejectsBelowMinRaiseTotal) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    ASSERT_TRUE(poker::applyAction(hand, &p1, "raise", 6));
    ASSERT_EQ(hand.min_raise, 12);

    // p2 tries to raise by 6 (total 10), below min_raise total of 12.
    EXPECT_FALSE(poker::applyAction(hand, &p2, "raise", 6));
    EXPECT_EQ(hand.player_bets[1], 4); // unchanged (big blind)
}
