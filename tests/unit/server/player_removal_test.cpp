#include <gtest/gtest.h>
#include "../../src/server/player_state.hpp"
#include "../../src/server/connection_manager.hpp"
#include "../../src/server/table_manager.hpp"
#include "../../src/core/models/player.hpp"
#include <boost/asio.hpp>
#include <atomic>
#include <chrono>
#include <memory>
#include <optional>
#include <string>

class PlayerRemovalTest : public ::testing::Test {
protected:
    boost::asio::io_context ioc;
    ConnectionManager connection_manager{ioc};
    TableManager table_manager;

    std::shared_ptr<Player> seatPlayer(const std::string& id, int seat) {
        auto player = std::make_shared<Player>();
        player->id = id;
        player->name = id;
        player->stack = common::constants::STARTING_STACK;
        player->seat = seat;
        player->connection_status = ConnectionStatus::CONNECTED;
        player->last_action_timestamp = 0;
        player->disconnected_at = std::nullopt;
        player->is_sitting_out = false;
        EXPECT_TRUE(table_manager.assignSeat(player, seat));
        return player;
    }

    // Drive the io_context until all pending timer handlers have run,
    // giving up (without hanging) after the budget expires.
    void runUntilIdle(int budget_ms) {
        ioc.restart();
        auto start = std::chrono::steady_clock::now();
        while (ioc.run_one() > 0) {
            if (std::chrono::steady_clock::now() - start >
                std::chrono::milliseconds(budget_ms)) {
                break;
            }
        }
    }
};

// A player who disconnects and never reconnects must be removed from the
// table once the grace period and then the removal period have elapsed --
// not merely announced as removed. Otherwise their seat is never freed.
TEST_F(PlayerRemovalTest, DisconnectedPlayerIsRemovedFromTableAfterRemovalTimeout) {
    auto player = seatPlayer("player-1", common::constants::SEAT_1);
    ASSERT_NE(table_manager.getPlayer("player-1"), nullptr);

    std::atomic<int> callback_count{0};
    std::string callback_player_id;
    PlayerStateManager state_manager(
        connection_manager, table_manager,
        /*grace_time_ms=*/40, /*removal_time_ms=*/40,
        [&callback_count, &callback_player_id](const std::string& player_id) {
            callback_count++;
            callback_player_id = player_id;
        });

    state_manager.onDisconnect(*player);
    runUntilIdle(2000);

    // The removal notification must still fire exactly once...
    EXPECT_EQ(callback_count.load(), 1);
    EXPECT_EQ(callback_player_id, "player-1");
    EXPECT_TRUE(player->is_sitting_out);
    // ...and the player must actually be gone from the table.
    EXPECT_EQ(table_manager.getPlayer("player-1"), nullptr);

    // The freed seat can be taken by a new player.
    auto replacement = std::make_shared<Player>();
    replacement->id = "player-2";
    replacement->name = "player-2";
    replacement->stack = common::constants::STARTING_STACK;
    replacement->connection_status = ConnectionStatus::CONNECTED;
    EXPECT_TRUE(table_manager.assignSeat(replacement, common::constants::SEAT_1));
}

// Removal must not depend on a notification callback being registered:
// with no callback, the expired player is still removed from the table.
TEST_F(PlayerRemovalTest, DisconnectedPlayerIsRemovedEvenWithoutRemovedCallback) {
    auto player = seatPlayer("player-1", common::constants::SEAT_1);
    ASSERT_NE(table_manager.getPlayer("player-1"), nullptr);

    PlayerStateManager state_manager(
        connection_manager, table_manager,
        /*grace_time_ms=*/40, /*removal_time_ms=*/40,
        nullptr);

    state_manager.onDisconnect(*player);
    runUntilIdle(2000);

    EXPECT_EQ(table_manager.getPlayer("player-1"), nullptr);
}

// A player who reconnects during the grace period must not be removed.
TEST_F(PlayerRemovalTest, ReconnectedPlayerIsNotRemoved) {
    auto player = seatPlayer("player-1", common::constants::SEAT_1);
    ASSERT_NE(table_manager.getPlayer("player-1"), nullptr);

    std::atomic<int> callback_count{0};
    PlayerStateManager state_manager(
        connection_manager, table_manager,
        /*grace_time_ms=*/40, /*removal_time_ms=*/40,
        [&callback_count](const std::string&) { callback_count++; });

    state_manager.onDisconnect(*player);
    state_manager.onReconnect(*player);
    runUntilIdle(2000);

    EXPECT_EQ(callback_count.load(), 0);
    EXPECT_NE(table_manager.getPlayer("player-1"), nullptr);
}
