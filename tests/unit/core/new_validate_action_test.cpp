/**
 * Test: validateAction correctly handles all check/call scenarios
 * per NLHE rules.
 */

#include <gtest/gtest.h>
#include "core/hand.hpp"
#include "core/models/player.hpp"
#include "server/player_action.hpp"

// Test: Check is valid when player has highest bet (required_call < 0)
// This is the bug fix: previously required_call == 0 was needed, but
// player should be able to check when they've contributed more than opponents.
TEST(ValidateActionNew, CheckWhenPlayerHasHighestBet) {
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

// Test: Check is valid when players have equal bets (required_call == 0)
TEST(ValidateActionNew, CheckWhenBetsEqual) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    // Both players have bet 4 (equal highest)
    hand.player_bets[0] = 4;
    hand.player_bets[1] = 4;
    hand.folded = {false, false};
    hand.current_player_to_act = &p2;

    // Player2 should be able to check (amount=0) since required_call = 0
    bool result = player_action::validateAction(hand, p2, "call", 0);
    EXPECT_TRUE(result) << "Player should be able to check when bets are equal";
}

// Test: Check fails when facing a bet (required_call > 0)
TEST(ValidateActionNew, CheckFailsWhenFacingBet) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    // Player1 has bet 4, Player2 has bet 2
    // Player2 needs to call 2 to match Player1's bet
    hand.player_bets[0] = 4;
    hand.player_bets[1] = 2;
    hand.folded = {false, false};
    hand.current_player_to_act = &p2;

    // Player2 cannot check (amount=0) when facing a bet of 2
    bool result = player_action::validateAction(hand, p2, "call", 0);
    EXPECT_FALSE(result) << "Player should NOT be able to check when facing a bet";
}

// Test: Call with correct amount when facing a bet
TEST(ValidateActionNew, CallWithCorrectAmountWhenFacingBet) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    // Player1 has bet 4, Player2 has bet 2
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

// Test: Call is invalid with positive amount when bets are equal (would be a raise)
TEST(ValidateActionNew, CallPositiveAmountWhenEqualBetsInvalid) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    // Both players have bet 4 (equal highest)
    hand.player_bets[0] = 4;
    hand.player_bets[1] = 4;
    hand.folded = {false, false};
    hand.current_player_to_act = &p2;

    // Player2 cannot call with positive amount when bets are equal - that would be a raise
    bool result = player_action::validateAction(hand, p2, "call", 5);
    EXPECT_FALSE(result) << "Player should NOT be able to call with positive amount when bets are equal";
}

// Test: Raise sets min_raise correctly after a raise
TEST(ValidateActionNew, RaiseSetsMinRaiseCorrectly) {
    Player p1{"p1", "Player1", 100, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 100, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    // After startHand: small blind (p1) posted 2, big blind (p2) posted 4
    // player_bets = {2, 4}, min_raise = 4

    // Player 1 (small blind) raises to total bet of 8 (amount = 6 additional)
    bool applied = poker::applyAction(hand, &p1, "raise", 6);
    EXPECT_TRUE(applied);

    // min_raise should be 12: new_total_bet(8) + raise_size(8-4) = 12
    EXPECT_EQ(hand.min_raise, 12) << "min_raise should be 12 after raise to 8 per NLHE rule";
}

// Test: Re-raise to below min_raise is invalid
TEST(ValidateActionNew, ReRaiseBelowMinRaiseInvalid) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    // Player 1 raises by 6 (total contribution = 8)
    poker::applyAction(hand, &p1, "raise", 6);

    // After the raise, min_raise should be 12
    // A re-raise to 6 should be INVALID (below min_raise)
    bool result = player_action::validateAction(hand, p2, "raise", 6);
    EXPECT_FALSE(result) << "Re-raise to 6 should be invalid when min_raise = 12";

    // A re-raise to 12 should be VALID (at min_raise)
    result = player_action::validateAction(hand, p2, "raise", 12);
    EXPECT_TRUE(result) << "Re-raise to 12 should be valid when min_raise = 12";
}

// Test: Raise is valid when player already has highest bet
// Tests that a player with the highest bet can still raise,
// and that min_raise is properly enforced for re-raises
TEST(ValidateActionNew, RaiseWhenPlayerHasHighestBet) {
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
    hand.min_raise = 8; // Set min_raise-to (BB*2)

    // Player2 should be able to raise (amount > 0 is valid for raise action
    // when player already has highest bet, as separate from call validation)
    bool result = player_action::validateAction(hand, p2, "raise", 8);
    // Raising should be valid - the raise has separate logic from call
    EXPECT_TRUE(result) << "Player should be able to raise when they already have highest bet";
}