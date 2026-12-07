#include <gtest/gtest.h>
#include "core/hand.hpp"
#include "core/models/player.hpp"
#include "server/player_action.hpp"

TEST(AllInCallValidation, ShortStackCanCallAllInForLessThanRequired) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    // Simulate p1 has made a big bet and p2 is short-stacked.
    hand.player_bets[0] = 100; // p1 bet 100
    hand.player_bets[1] = 20;  // p2 already in for 20
    p2.stack = 50;             // p2 can only afford a partial (all-in) call
    hand.current_player_to_act = &p2;
    hand.folded = {false, false};

    // Required call is 80, but p2 only has 50. All-in call for 50 should be valid.
    EXPECT_TRUE(player_action::validateAction(hand, p2, "call", 50));
}

TEST(AllInCallValidation, ShortStackCannotUnderCallWhenNotAllIn) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    hand.player_bets[0] = 100;
    hand.player_bets[1] = 20;
    p2.stack = 200;
    hand.current_player_to_act = &p2;
    hand.folded = {false, false};

    // Required call is 80 and p2 has enough chips; calling 50 is not allowed.
    EXPECT_FALSE(player_action::validateAction(hand, p2, "call", 50));
}

TEST(AllInCallValidation, ExactCallStillRequiredWhenStackCoversIt) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    hand.player_bets[0] = 100;
    hand.player_bets[1] = 20;
    p2.stack = 80; // exactly enough to cover required call
    hand.current_player_to_act = &p2;
    hand.folded = {false, false};

    EXPECT_TRUE(player_action::validateAction(hand, p2, "call", 80));
    EXPECT_FALSE(player_action::validateAction(hand, p2, "call", 79));
}
