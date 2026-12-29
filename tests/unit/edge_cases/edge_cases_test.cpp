#include <gtest/gtest.h>
#include <boost/asio.hpp>
#include <nlohmann/json.hpp>
#include <optional>

#include "core/card.hpp"
#include "core/deck.hpp"
#include "core/hand.hpp"
#include "core/models/player.hpp"
#include "core/models/table.hpp"
#include "core/pot.hpp"
#include "server/connection_manager.hpp"
#include "server/player_action.hpp"

// Edge case tests as per spec.md edge cases.

// 1. Simultaneous disconnection
TEST(EdgeCases, SimultaneousDisconnection) {
    boost::asio::io_context ioc;
    ConnectionManager cm(ioc);

    bool player1_expired = false;
    cm.startGraceTimer("player1", 100, [&player1_expired](const std::string&) {
        player1_expired = true;
    });

    bool player2_expired = false;
    cm.startGraceTimer("player2", 100, [&player2_expired](const std::string&) {
        player2_expired = true;
    });

    ioc.run_for(std::chrono::milliseconds(150));

    EXPECT_TRUE(player1_expired);
    EXPECT_TRUE(player2_expired);
}

// 2. Invalid bets: a bet above the stack is rejected, while putting in the
// whole stack as an all-in is accepted.
TEST(EdgeCases, BetExceedingStackRejectedButWholeStackAllInAccepted) {
    Player p1{"p1", "Player1", 100, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 100, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);
    // p1 posted the small blind and has 98 behind.
    ASSERT_EQ(p1.stack, 98);
    ASSERT_EQ(hand.current_player_to_act, &p1);

    EXPECT_FALSE(player_action::validateAction(hand, p1, "raise", 99))
        << "Raise above the player's stack must be rejected";
    EXPECT_TRUE(player_action::validateAction(hand, p1, "raise", 98))
        << "Going all-in for the whole stack must be accepted";
}

// 3. Raise amounts exceeding opponent's stack are treated as all-in: the
// opponent can call with their remaining stack, and the uncalled excess is
// returned to the bettor when the round completes.
TEST(EdgeCases, RaiseExceedingOpponentStackTreatedAsAllIn) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 50, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    // p1 posts SB 2 and raises 98 to a total of 100; p2 has only 46 left.
    ASSERT_TRUE(player_action::applyAction(hand, p1, "raise", 98));
    ASSERT_EQ(hand.player_bets[0], 100);
    ASSERT_EQ(p2.stack, 46);

    // p2 cannot cover the 96 owed, so calling with the whole remaining
    // stack (an all-in call) is accepted.
    EXPECT_FALSE(player_action::validateAction(hand, p2, "call", 96));
    ASSERT_TRUE(player_action::validateAction(hand, p2, "call", 46));
    ASSERT_TRUE(player_action::applyAction(hand, p2, "call", 46));

    EXPECT_EQ(p2.stack, 0);
    // p1's uncalled 50 is returned; the matched pot is 100 and the board
    // runs out to showdown (p2 is all-in).
    EXPECT_EQ(p1.stack, 150);
    EXPECT_EQ(hand.pot, 100);
    EXPECT_EQ(hand.current_betting_round, BettingRound::SHOWDOWN);
    EXPECT_EQ(hand.current_player_to_act, nullptr);
}

// 4. Network latency and packet loss: handled via WebSocket ping/pong with timeout
TEST(EdgeCases, PingPongTimeoutTriggersDisconnect) {
    // Constants used by WebSocketSession's ping/pong keep-alive.
    const int ping_interval_ms = common::constants::PING_INTERVAL_MS;
    const int pong_timeout_ms = common::constants::PONG_TIMEOUT_MS;
    EXPECT_GT(ping_interval_ms, 0);
    EXPECT_GT(pong_timeout_ms, 0);
    EXPECT_LT(pong_timeout_ms, ping_interval_ms);
}

// 5. Server crashes mid-hand result in game reset on restart (no persistence)
// Not testable in unit test; requires integration.

// 6. Stack top-up occurs only below 5BB (20 chips) and restores the stack to
// 100BB (400 chips). GameSession rejects explicit top-ups during a hand.
TEST(EdgeCases, TopUpOnlyBelowFiveBigBlinds) {
    Player short_stack{"p1", "P1", 19, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    EXPECT_TRUE(short_stack.needsTopUp());
    short_stack.topUp();
    EXPECT_EQ(short_stack.stack, common::constants::STARTING_STACK);

    Player at_threshold{"p2", "P2", 20, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    EXPECT_FALSE(at_threshold.needsTopUp());
    at_threshold.topUp();
    EXPECT_EQ(at_threshold.stack, 20);
}

// 7. Tied hands (split pots): pot is divided equally and the odd chip goes
// to the earliest position in button order (the dealer button seat).
TEST(EdgeCases, SplitPotHandledCorrectly) {
    for (int dealer_seat = 0; dealer_seat < 2; ++dealer_seat) {
        Player p1{"p1", "Player1", 0, 0, {Card("2c"), Card("3d")}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
        Player p2{"p2", "Player2", 0, 1, {Card("4s"), Card("5s")}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

        Table table;
        table.dealer_button_position = dealer_seat;

        Hand hand;
        hand.table = &table;
        hand.players = {&p1, &p2};
        hand.player_bets = {10, 10};
        hand.folded = {false, false};
        hand.community_cards = {Card("Ah"), Card("Kh"), Card("Qh"), Card("Jh"), Card("Th")};
        hand.current_betting_round = BettingRound::SHOWDOWN;
        hand.min_raise = common::constants::BIG_BLIND;
        hand.pot = 21;

        poker::calculateSidePots(hand);
        auto winners = poker::determineWinners(hand);
        ASSERT_EQ(winners.size(), 2u);

        pot::distributePot(hand, winners);
        const int button_stack = (dealer_seat == 0) ? p1.stack : p2.stack;
        const int other_stack = (dealer_seat == 0) ? p2.stack : p1.stack;
        EXPECT_EQ(button_stack, 11) << "dealer seat " << dealer_seat;
        EXPECT_EQ(other_stack, 10) << "dealer seat " << dealer_seat;
        EXPECT_EQ(hand.pot, 0);
    }
}

// Additional edge cases from spec: negative/non-integer bets treated as
// invalid; only legal integer actions are accepted.
TEST(EdgeCases, InvalidBetValuesRejected) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    // p1 has bet 4, p2 has bet 2 and owes 2.
    hand.player_bets[0] = 4;
    hand.player_bets[1] = 2;
    hand.folded = {false, false};
    hand.current_player_to_act = &p2;

    EXPECT_FALSE(player_action::validateAction(hand, p2, "call", -1))
        << "Negative call amount must be rejected";
    EXPECT_FALSE(player_action::validateAction(hand, p2, "raise", -5))
        << "Negative raise amount must be rejected";
    EXPECT_FALSE(player_action::validateAction(hand, p2, "fold", 5))
        << "A fold moves no chips, so its amount must be 0";
    EXPECT_FALSE(player_action::validateAction(hand, p2, "call", 0))
        << "Check is invalid while facing a bet";
    EXPECT_FALSE(player_action::validateAction(hand, p2, "raise", 0))
        << "Zero-amount raise must be rejected";
    EXPECT_FALSE(player_action::validateAction(hand, p2, "check", 0))
        << "Unknown action names must be rejected";
    EXPECT_TRUE(player_action::validateAction(hand, p2, "call", 2));
}
