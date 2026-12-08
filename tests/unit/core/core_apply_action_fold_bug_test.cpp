#include <gtest/gtest.h>
#include "core/hand.hpp"
#include "core/models/player.hpp"
#include "core/deck.hpp"

// Bug hunt: poker::applyAction must mark the hand complete when a fold
// leaves only one active player, clearing the actor (current_player_to_act
// becomes nullptr) instead of toggling to the (folded-out) opponent.
// Mirrors the server-side fold-to-win fix.

TEST(CoreApplyActionFoldBug, FoldToWinClearsCurrentPlayerToAct) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    // Player1 folds -> only Player2 remains; hand is complete.
    EXPECT_TRUE(poker::applyAction(hand, &p1, "fold", 0));
    EXPECT_TRUE(hand.folded[0]);
    EXPECT_FALSE(hand.folded[1]);

    EXPECT_TRUE(poker::isHandComplete(hand))
        << "Hand should be complete after a fold leaves one player";
    EXPECT_EQ(hand.current_player_to_act, nullptr)
        << "No one should be to act once the hand is complete";
    EXPECT_EQ(hand.last_advanced_round, BettingRound::SHOWDOWN);
}

TEST(CoreApplyActionFoldBug, FoldToWinDoesNotToggleToOpponent) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    poker::applyAction(hand, &p1, "fold", 0);

    // The winner must not be incorrectly asked to act.
    EXPECT_NE(hand.current_player_to_act, &p2);
}

TEST(CoreApplyActionFoldBug, ValidFoldStillMarksFolded) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    EXPECT_TRUE(poker::applyAction(hand, &p1, "fold", 0));
    EXPECT_TRUE(hand.folded[0]);
}