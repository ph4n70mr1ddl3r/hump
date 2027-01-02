#pragma once

#include "models/table.hpp"
#include "models/hand.hpp"
#include <vector>

namespace pot {

// Total chips in play for a hand: the main pot plus every side pot. Callers
// that report or log a hand's stake no longer have to remember to add the
// side pots themselves (a bare hand.pot silently omits the layered amounts).
// Chip conservation gives the identity
// totalPotAmount(hand) == chips contributed by all players, so it is also a
// handy assertion target in tests that build hands by hand.
[[nodiscard]] int totalPotAmount(const Hand& hand);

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
