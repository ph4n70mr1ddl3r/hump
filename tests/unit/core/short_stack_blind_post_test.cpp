#include <gtest/gtest.h>
#include "core/hand.hpp"
#include "core/models/player.hpp"
#include "common/constants.hpp"

// Bug hunt: in standard NLHE a player who cannot cover a blind posts all of
// their remaining chips (an all-in blind). poker::startHand previously
// posted nothing at all when stack < blind amount, letting a short-stack
// player play the hand for free (stack untouched, blind missing from the
// pot and from player_bets). TableManager::startHand already posts
// min(stack, blind); the core startHand must do the same.

TEST(ShortStackBlindPost, ShortBigBlindPostsAllRemainingChips) {
    Player sb{"p1", "P1", 400, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player bb{"p2", "P2", 3, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false}; // < BIG_BLIND (4)

    Hand hand;
    Deck deck;
    poker::startHand(hand, deck, &sb, &sb, &bb);

    EXPECT_EQ(bb.stack, 0); // all-in for the blind
    EXPECT_EQ(hand.player_bets[1], 3);
    EXPECT_EQ(hand.player_bets[0], common::constants::SMALL_BLIND);
    EXPECT_EQ(hand.pot, common::constants::SMALL_BLIND + 3);
    EXPECT_EQ(sb.stack, 400 - common::constants::SMALL_BLIND);
}

TEST(ShortStackBlindPost, ShortSmallBlindPostsAllRemainingChips) {
    Player sb{"p1", "P1", 1, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false}; // < SMALL_BLIND (2)
    Player bb{"p2", "P2", 400, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Hand hand;
    Deck deck;
    poker::startHand(hand, deck, &sb, &sb, &bb);

    EXPECT_EQ(sb.stack, 0); // all-in for the blind
    EXPECT_EQ(hand.player_bets[0], 1);
    EXPECT_EQ(hand.player_bets[1], common::constants::BIG_BLIND);
    EXPECT_EQ(hand.pot, 1 + common::constants::BIG_BLIND);
    EXPECT_EQ(bb.stack, 400 - common::constants::BIG_BLIND);
}

TEST(ShortStackBlindPost, ZeroStackPostsNothing) {
    Player sb{"p1", "P1", 0, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player bb{"p2", "P2", 400, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Hand hand;
    Deck deck;
    poker::startHand(hand, deck, &sb, &sb, &bb);

    EXPECT_EQ(sb.stack, 0);
    EXPECT_EQ(hand.player_bets[0], 0);
    EXPECT_EQ(hand.pot, common::constants::BIG_BLIND);
}

TEST(ShortStackBlindPost, FullBlindsPostedWhenStackCoversThem) {
    Player sb{"p1", "P1", 400, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player bb{"p2", "P2", 400, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Hand hand;
    Deck deck;
    poker::startHand(hand, deck, &sb, &sb, &bb);

    EXPECT_EQ(hand.player_bets[0], common::constants::SMALL_BLIND);
    EXPECT_EQ(hand.player_bets[1], common::constants::BIG_BLIND);
    EXPECT_EQ(hand.pot, common::constants::SMALL_BLIND + common::constants::BIG_BLIND);
}
