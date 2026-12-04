#include <gtest/gtest.h>
#include "core/hand.hpp"
#include "core/models/player.hpp"
#include "server/player_action.hpp"

// Bug test: validateAction should allow check (amount=0) when required_call < 0
// but also allow call with required_call amount when facing a bet

TEST(ValidateActionBugHunt, CheckWhenRequiredCallNegative) {
    // Player1 has bet 2, Player2 (current) has bet 5
    // Player2 has already put in more than Player1, so Player2 can check
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    // Player2 bet 5, Player1 bet 2 (after blind posting)
    // required_call = max_bet - player_current_bet = 2 - 5 = -3
    // Player2 should be able to check (amount=0)
    hand.player_bets[0] = 2;
    hand.player_bets[1] = 5;
    hand.folded = {false, false};
    hand.current_player_to_act = &p2;

    bool result = player_action::validateAction(hand, p2, "call", 0);
    EXPECT_TRUE(result) << "Player should be able to check when required_call < 0";
}

TEST(ValidateActionBugHunt, CallWhenFacingExactBet) {
    // Player1 has bet 4, Player2 (current) has bet 2
    // Player2 needs to call 2 to match Player1's bet
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    hand.player_bets[0] = 4;
    hand.player_bets[1] = 2;
    hand.folded = {false, false};
    hand.current_player_to_act = &p2;

    // Player2 must call exactly 2
    bool result = player_action::validateAction(hand, p2, "call", 2);
    EXPECT_TRUE(result) << "Player should be able to call the required amount";

    // Player2 calling with 0 should fail (facing a bet)
    bool result_zero = player_action::validateAction(hand, p2, "call", 0);
    EXPECT_FALSE(result_zero) << "Player should NOT be able to check when facing a bet";
}

TEST(ValidateActionBugHunt, CallWhenBetsEqualCheckValid) {
    // Both players have bet 4 (equal highest)
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    hand.player_bets[0] = 4;
    hand.player_bets[1] = 4;
    hand.folded = {false, false};
    hand.current_player_to_act = &p2;

    // Player2 should be able to check (amount=0) since required_call = 0
    bool result = player_action::validateAction(hand, p2, "call", 0);
    EXPECT_TRUE(result) << "Player should be able to check when bets are equal";
}

TEST(ValidateActionBugHunt, CallPositiveAmountWhenEqualBetsInvalid) {
    // Both players have bet 4 (equal highest)
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    hand.player_bets[0] = 4;
    hand.player_bets[1] = 4;
    hand.folded = {false, false};
    hand.current_player_to_act = &p2;

    // Player2 cannot call with positive amount when bets are equal - that would be a raise
    bool result = player_action::validateAction(hand, p2, "call", 5);
    EXPECT_FALSE(result) << "Player should NOT be able to call with positive amount when bets are equal";
}
