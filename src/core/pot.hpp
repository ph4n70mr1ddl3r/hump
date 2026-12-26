#pragma once

#include "models/table.hpp"
#include "models/hand.hpp"
#include <vector>

namespace pot {

// Split a hand's pot into the contested main pot and any uncalled excess
void calculateSidePots(Hand& hand);

// Distribute pot to winners based on hand ranking
void distributePot(Hand& hand, const std::vector<Player*>& winners);

// Update player stacks after pot distribution
void awardPot(Player* player, int amount);

} // namespace pot
