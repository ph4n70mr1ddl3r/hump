#pragma once

#include <string>
#include <vector>

// Forward declarations
class Hand;
class Player;

namespace player_action {

[[nodiscard]] bool validateAction(const Hand& hand, const Player& player, const std::string& action, int amount);

bool applyAction(Hand& hand, Player& player, const std::string& action, int amount);

[[nodiscard]] bool canAct(const Hand& hand, const Player& player);

// Options advertised to a player in an action_request. Amounts follow
// the wire protocol used by validateAction/applyAction: "call" amount and
// raise amounts are additional chips beyond the player's current bet.
// "raise" is omitted when the player already acted at this bet level and
// a short all-in raise did not reopen the betting.
struct ActionRequestOptions {
    std::vector<std::string> possible_actions;
    int call_amount = 0; // additional chips a call puts in (whole stack if short)
    int min_raise = 0;   // additional chips for the smallest legal raise
    int max_raise = 0;   // additional chips for an all-in raise (whole stack)
};

[[nodiscard]] ActionRequestOptions computeActionOptions(const Hand& hand, const Player& player);

[[nodiscard]] int getMinRaise(const Hand& hand);

[[nodiscard]] int getMaxRaise(const Hand& hand, const Player& player);

} // namespace player_action
