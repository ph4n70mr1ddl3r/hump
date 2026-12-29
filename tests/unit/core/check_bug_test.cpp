#include <gtest/gtest.h>
#include "core/hand.hpp"
#include "core/models/player.hpp"
#include "server/player_action.hpp"

/**
 * Bug hunt test: validateAction should allow check (amount=0)
 * when player already has the highest bet (required_call < 0).
 * 
 * Scenario: Player1 has bet 2, Player2 (current) has bet 5.
 * Player2 has already put in more than Player1, so Player2 can check.
 */
TEST(CoreCheckBugHunt, CheckWhenRequiredCallNegative) {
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
 * Bug hunt test: validateAction should allow check (amount=0)
 * when players have equal bets (required_call == 0).
 */
TEST(CoreCheckBugHunt, CheckWhenBetsEqual) {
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

/**
 * Bug hunt test: validateAction should NOT allow check (amount=0)
 * when player is facing a bet (required_call > 0).
 */
TEST(CoreCheckBugHunt, CheckFailsWhenFacingBet) {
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

/**
 * Bug hunt test: validateAction call with correct amount when facing a bet.
 */
TEST(CoreCheckBugHunt, CallWithCorrectAmountWhenFacingBet) {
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

/**
 * Bug hunt test: validateAction call positive amount when bets are equal is invalid.
 */
TEST(CoreCheckBugHunt, CallPositiveAmountWhenEqualBetsInvalid) {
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

/**
 * Bug hunt test: raise sets min_raise correctly after a raise.
 * Per NLHE rules, after a raise, min_raise = new_total_bet + (new_total_bet - previous_max_bet)
 */
TEST(CoreMinRaiseBugHunt, RaiseSetsMinRaiseCorrectlyHeadsUp) {
    Player p1{"p1", "Player1", 100, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 100, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    // After startHand: player_bets = {2, 4}, min_raise = 4

    // Player 1 (small blind) raises to total bet of 8 (amount = 6 additional)
    // Current max bet is 4 (big blind), player 1's current bet is 2
    // Correct min_raise after raise to 8 should be: 8 + (8 - 4) = 12
    bool applied = poker::applyAction(hand, &p1, "raise", 6);
    EXPECT_TRUE(applied);

    // min_raise should be 12: new_total_bet(8) + raise_size(8-4) = 12
    EXPECT_EQ(hand.min_raise, 12)
        << "min_raise should be 12 after raise to 8 per NLHE rule";
}

/**
 * Bug hunt test: min_raise enforcement for re-raise validation.
 * After a raise to 8, a re-raise to 6 should be invalid (below min_raise=12),
 * and a re-raise to 12 should be valid (at min_raise).
 */
TEST(CoreMinRaiseBugHunt, MinRaiseEnforcesMinimumReRaise) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    // Player 1 (small blind) raises by 6 (total contribution = 8)
    poker::applyAction(hand, &p1, "raise", 6);

    // After the raise, min_raise should be 12
    // A re-raise to 6 should be INVALID (below min_raise)
    // A re-raise to 12 should be VALID (at min_raise)

    // Player 2 (big blind) tries to re-raise to 6 - should fail
    bool result = player_action::validateAction(hand, p2, "raise", 6);
    EXPECT_FALSE(result) << "Re-raise to 6 should be invalid when min_raise = 12";

    // Player 2 tries to re-raise to 12 - should succeed
    result = player_action::validateAction(hand, p2, "raise", 12);
    EXPECT_TRUE(result) << "Re-raise to 12 should be valid when min_raise = 12";
}

/**
 * Bug hunt test: check is valid when player already has highest bet.
 * This tests the fix for the validateAction check bug where required_call < 0
 * should allow check (amount=0).
 */
TEST(CoreCheckBugHunt, CheckValidWhenPlayerHasHighestBet) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    // After startHand: player_bets = {2, 4}
    // Now set player_bets to simulate Player2 having bet more
    hand.player_bets[0] = 4; // Player1 bet 4
    hand.player_bets[1] = 6; // Player2 bet 6 (more than Player1)
    hand.folded = {false, false};
    hand.current_player_to_act = &p2; // It's Player2's turn

    // Player2 should be able to check (amount=0) since they already have the highest bet
    bool result = player_action::validateAction(hand, p2, "call", 0);
    EXPECT_TRUE(result) << "Player should be able to check when they already have the highest bet";
}
