#include <gtest/gtest.h>
#include "core/hand.hpp"
#include "core/models/player.hpp"
#include "server/player_action.hpp"

TEST(AllInShortRaiseValidation, AllInRaiseBelowMinRaiseIsAllowed) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    // p1 has bet 20, p2 has bet 10, min raise-to is 30.
    hand.player_bets[0] = 20;
    hand.player_bets[1] = 10;
    hand.min_raise = 30;
    hand.folded = {false, false};
    hand.current_player_to_act = &p2;
    p2.stack = 15; // can cover call (10) but cannot reach min raise total (30)

    // All-in raise for 15 (total 25) is legal even though below min-raise.
    EXPECT_TRUE(player_action::validateAction(hand, p2, "raise", 15));
}

TEST(AllInShortRaiseValidation, NonAllInRaiseBelowMinRaiseIsRejected) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    hand.player_bets[0] = 20;
    hand.player_bets[1] = 10;
    hand.min_raise = 30;
    hand.folded = {false, false};
    hand.current_player_to_act = &p2;
    p2.stack = 200;

    // Raise to total 25 is below min-raise and not all-in, so it must be rejected.
    EXPECT_FALSE(player_action::validateAction(hand, p2, "raise", 15));
}
