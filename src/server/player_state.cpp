#include "player_state.hpp"
#include "../common/time.hpp"

PlayerStateManager::PlayerStateManager(ConnectionManager& connection_manager, TableManager& table_manager, int grace_time_ms, int removal_time_ms, std::function<void(const std::string&)> on_player_removed_callback)
    : connection_manager_(connection_manager),
      grace_time_ms_(grace_time_ms),
      removal_time_ms_(removal_time_ms),
      table_manager_(table_manager),
      on_player_removed_callback_(on_player_removed_callback)
{
}

void PlayerStateManager::onDisconnect(Player& player)
{
    player.connection_status = ConnectionStatus::DISCONNECTED;
    player.disconnected_at = now();
    player.is_sitting_out = false; // not yet folded

    // Start grace timer
    connection_manager_.startGraceTimer(player.id, grace_time_ms_,
        [this](const std::string& player_id) {
            onGraceTimerExpired(player_id);
        });
}

void PlayerStateManager::onReconnect(Player& player)
{
    // Cancel any active timers
    connection_manager_.cancelTimers(player.id);

    // Update player state
    player.connection_status = ConnectionStatus::CONNECTED;
    player.disconnected_at = std::nullopt;
    player.is_sitting_out = false;
}

void PlayerStateManager::onGraceTimerExpired(const std::string& player_id)
{
    // Mark player as sitting out (folded)
    auto player = table_manager_.getPlayer(player_id);
    if (player)
    {
        player->is_sitting_out = true;
    }
    // Per FR-004, mark the player folded in any active hand and let the
    // session advance the game (otherwise the opponent is left waiting
    // indefinitely on a player who can no longer act).
    if (on_grace_expired_callback_)
    {
        on_grace_expired_callback_(player_id);
    }
    // Start removal timer. It must route through onRemovalTimerExpired --
    // merely invoking the removed-callback here announced the removal
    // without ever taking the player off the table, so their seat was
    // never freed. The timer is started even without a callback, since
    // removal from the table does not depend on notification.
    connection_manager_.startRemovalTimer(player_id, removal_time_ms_,
        [this](const std::string& pid) { onRemovalTimerExpired(pid); });
}

void PlayerStateManager::onRemovalTimerExpired(const std::string& player_id)
{
    // Notify first: listeners (e.g. GameSession::broadcastPlayerRemoved)
    // look the player up to report details such as their seat, which is
    // no longer available once they have been removed from the table.
    if (on_player_removed_callback_)
    {
        on_player_removed_callback_(player_id);
    }
    // Remove player from table
    table_manager_.removePlayer(player_id);
}

bool PlayerStateManager::isActive(const Player& player) const
{
    return player.connection_status == ConnectionStatus::CONNECTED && !player.is_sitting_out;
}

uint64_t PlayerStateManager::now() const
{
    return common::nowMs();
}