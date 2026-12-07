#include <gtest/gtest.h>
#include "core/hand.hpp"
#include "core/models/player.hpp"
#include "server/player_action.hpp"

/**
 * Edge case test: validateAction check/raise behavior
 * when player already has the highest bet.
 */

/**
 * Test: Check is valid when required_call < 0 (player has contributed more than highest bet)
 * This verifies the bug fix: player should be able to check (amount=0) when required_call is negative.
 */
TEST(ValidateActionEdge, CheckWhenRequiredCallNegative) {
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

/**
 * Test: Check is valid when required_call == 0 (bets are equal)
 */
TEST(ValidateActionEdge, CheckWhenRequiredCallZero) {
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
    EXPECT_TRUE(result) << "Player should be able to check when required_call == 0";
}

/**
 * Test: Check fails when facing a bet (required_call > 0)
 */
TEST(ValidateActionEdge, CheckFailsWhenFacingBet) {
    // Player1 has bet 4, Player2 has bet 2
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

    // Player2 cannot check (amount=0) when facing a bet of 2
    bool result = player_action::validateAction(hand, p2, "call", 0);
    EXPECT_FALSE(result) << "Player should NOT be able to check when facing a bet";
}

/**
 * Test: Call with correct amount when facing a bet
 */
TEST(ValidateActionEdge, CallWithCorrectAmountWhenFacingBet) {
    // Player1 has bet 4, Player2 has bet 2
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    hand.player_bets[0] = 4;
    hand.player_bets[1] = 2;
    hand.folded = {false, false};
    hand.current_player_to_act = &p2;

    // Player2 must call exactly 2 to match Player1's bet
    bool result = player_action::validateAction(hand, p2, "call", 2);
    EXPECT_TRUE(result) << "Player should be able to call the required amount";

    // Calling with 0 should fail (player is facing a bet)
    bool result_zero = player_action::validateAction(hand, p2, "call", 0);
    EXPECT_FALSE(result_zero) << "Player should NOT be able to check when facing a bet";
}

/**
 * Test: Call positive amount when bets are equal is invalid (would be a raise)
 */
TEST(ValidateActionEdge, CallPositiveAmountWhenEqualBetsInvalid) {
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

/**
 * Test: Raise is valid when player already has highest bet
 * as separate from call validation
 */
TEST(ValidateActionEdge, RaiseWhenPlayerHasHighestBet) {
    // Player1 has bet 4, Player2 (current) has bet 6
    // Player2 has already put in more than Player1, so Player2 can raise
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    // After startHand: player_bets = {2, 4}
    // Now set Player2's bet to 6 (highest) and Player1's to 4
    hand.player_bets[0] = 4; // Player1 bet 4
    hand.player_bets[1] = 6; // Player2 bet 6 (more than Player1)
    hand.folded = {false, false};
    hand.current_player_to_act = &p2; // It's Player2's turn
    hand.min_raise = 4; // Set min_raise

    // Player2 should be able to raise (amount > 0 is valid for raise action
    // when player already has highest bet, as separate from call validation)
    bool result = player_action::validateAction(hand, p2, "raise", 8);
    // Raising should be valid - the raise has separate logic from call
    EXPECT_TRUE(result) << "Player should be able to raise when they already have highest bet";
}

/**
 * Test: Re-raise below min_raise is invalid even when player has highest bet
 */
TEST(ValidateActionEdge, ReRaiseBelowMinRaiseInvalid) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    // Set up: Player1 bet 4, Player2 bet 6 (highest)
    hand.player_bets[0] = 4;
    hand.player_bets[1] = 6;
    hand.folded = {false, false};
    hand.current_player_to_act = &p2;
    hand.min_raise = 12; // Set min_raise to 12 (from previous raise)

    // Player2 re-raises by 6 (total bet becomes 12)
    // This should be valid since 12 >= min_raise(12)
    bool result = player_action::validateAction(hand, p2, "raise", 6);
    EXPECT_TRUE(result) << "Re-raise to min_raise should be valid";

    // Player2 re-raises by 5 (total bet becomes 11)
    // This should be invalid since 11 < min_raise(12)
    bool result_below = player_action::validateAction(hand, p2, "raise", 5);
    EXPECT_FALSE(result_below) << "Re-raise below min_raise should be invalid";
}
