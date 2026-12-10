#include <gtest/gtest.h>
#include "core/hand.hpp"
#include "core/models/player.hpp"
#include "core/deck.hpp"

// Bug hunt: poker::applyAction must reject actions from a player who is
// not in the hand, and from a player who has already folded. The
// server-side validator already enforces this (player_action::canAct),
// but the core applyAction mutated state for such actors instead: an
// outsider's call/raise took chips into the pot with no matching entry
// in player_bets (corrupting pot accounting), a folded player's
// call/raise put chips in behind a hand they had left, and an
// outsider's fold advanced the turn to the other player.

TEST(CoreApplyActionInvalidActor, OutsiderCallIsRejectedAndStateUnchanged) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player outsider{"p3", "Outsider", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    const int pot_before = hand.pot;
    Player* actor_before = hand.current_player_to_act;

    EXPECT_FALSE(poker::applyAction(hand, &outsider, "call", 50))
        << "A player who is not in the hand must not be able to call";
    EXPECT_EQ(outsider.stack, 200);
    EXPECT_EQ(hand.pot, pot_before);
    EXPECT_EQ(hand.player_bets, std::vector<int>({2, 4}));
    EXPECT_TRUE(hand.history.empty());
    EXPECT_EQ(hand.current_player_to_act, actor_before);
}

TEST(CoreApplyActionInvalidActor, OutsiderRaiseIsRejectedAndStateUnchanged) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player outsider{"p3", "Outsider", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    const int pot_before = hand.pot;

    EXPECT_FALSE(poker::applyAction(hand, &outsider, "raise", 50))
        << "A player who is not in the hand must not be able to raise";
    EXPECT_EQ(outsider.stack, 200);
    EXPECT_EQ(hand.pot, pot_before);
    EXPECT_EQ(hand.player_bets, std::vector<int>({2, 4}));
    EXPECT_TRUE(hand.history.empty());
}

TEST(CoreApplyActionInvalidActor, OutsiderFoldIsRejectedAndDoesNotAdvanceTurn) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player outsider{"p3", "Outsider", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    Player* actor_before = hand.current_player_to_act;

    EXPECT_FALSE(poker::applyAction(hand, &outsider, "fold", 0))
        << "A player who is not in the hand must not be able to fold";
    EXPECT_EQ(hand.current_player_to_act, actor_before)
        << "An outsider's fold must not move the turn";
    EXPECT_TRUE(hand.history.empty());
    EXPECT_EQ(hand.folded, std::vector<bool>({false, false}));
}

TEST(CoreApplyActionInvalidActor, FoldedPlayerCannotCallAgain) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    ASSERT_TRUE(poker::applyAction(hand, &p1, "fold", 0));

    const int stack_before = p1.stack;
    const int pot_before = hand.pot;

    EXPECT_FALSE(poker::applyAction(hand, &p1, "call", 20))
        << "A folded player must not be able to put more chips in the pot";
    EXPECT_EQ(p1.stack, stack_before);
    EXPECT_EQ(hand.pot, pot_before);
    EXPECT_EQ(hand.player_bets[0], 2);
    EXPECT_EQ(hand.history.size(), 1u) << "Only the original fold should be recorded";
}

TEST(CoreApplyActionInvalidActor, FoldedPlayerCannotRaiseOrFoldAgain) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    ASSERT_TRUE(poker::applyAction(hand, &p1, "fold", 0));

    const int stack_before = p1.stack;
    const int pot_before = hand.pot;

    EXPECT_FALSE(poker::applyAction(hand, &p1, "raise", 20))
        << "A folded player must not be able to raise";
    EXPECT_FALSE(poker::applyAction(hand, &p1, "fold", 0))
        << "A folded player must not be able to fold a second time";
    EXPECT_EQ(p1.stack, stack_before);
    EXPECT_EQ(hand.pot, pot_before);
    EXPECT_EQ(hand.history.size(), 1u);
}

TEST(CoreApplyActionInvalidActor, PlayerInHandCanStillAct) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    // Small blind completes to the big blind: a legitimate call by a
    // player in the hand must still be accepted after the fix.
    EXPECT_TRUE(poker::applyAction(hand, &p1, "call", 2));
    EXPECT_EQ(hand.player_bets[0], 4);
}
