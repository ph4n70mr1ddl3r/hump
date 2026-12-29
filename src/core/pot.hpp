#pragma once

#include "models/table.hpp"
#include "models/hand.hpp"
#include <vector>

namespace pot {

// Split a hand's pot into the contested main pot and any uncalled excess
void calculateSidePots(Hand& hand);

// Position of a seat in button order: 0 is the dealer button seat, followed
// by seats clockwise. Used to award odd chips to the earliest position in
// button order. Falls back to the seat number when no table is attached.
[[nodiscard]] int buttonOrderPosition(const Hand& hand, int seat);

// Distribute pot to winners based on hand ranking
void distributePot(Hand& hand, const std::vector<Player*>& winners);

// Update player stacks after pot distribution
void awardPot(Player* player, int amount);

} // namespace pot
