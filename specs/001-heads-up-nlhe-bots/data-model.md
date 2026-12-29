# Data Model

## Entities

### Table
Represents a single heads‑up poker table.

**Fields**:
- `id`: unique identifier (UUID or integer)
- `seat_1`: reference to Player in seat 1
- `seat_2`: reference to Player in seat 2 (the button/dealer seat is tracked by `dealer_button_position` and rotates between hands)
- `current_hand`: reference to Hand currently being played (nullable)
- `pot`: total chips in the main pot (integer)
- `side_pots`: list of side pots (if any)
- `community_cards`: array of 0–5 cards (string representation, e.g., "Ah" for Ace of hearts)
- `dealer_button_position`: which seat holds the dealer button (0 = seat_1, 1 = seat_2; rotates after each hand)
- `state`: enum { WAITING_FOR_PLAYERS, HAND_IN_PROGRESS, HAND_COMPLETE } (`HAND_COMPLETE` is retained in the enum but the server transitions directly from `HAND_IN_PROGRESS` back to `WAITING_FOR_PLAYERS` once a hand is settled)

**Validation**:
- Exactly two seats.
- Blinds are fixed at 2/4 (small blind = 2, big blind = 4).
- Bets must be integers.

### Player
Represents a connected client.

**Fields**:
- `id`: unique identifier (UUID or integer)
- `name`: optional display name
- `stack`: current chip count (integer)
- `seat`: which seat at the table (0 or 1)
- `hole_cards`: array of exactly 2 cards (string representation) when in a hand
- `connection_status`: enum { CONNECTED, DISCONNECTED, RECONNECTING } (the server currently uses `CONNECTED` and `DISCONNECTED`; `RECONNECTING` is reserved)
- `last_action_timestamp`: last time an `action_request` was sent to the player (UNIX epoch milliseconds)
- `disconnected_at`: timestamp when connection lost (nullable, UNIX epoch milliseconds)
- `is_sitting_out`: boolean (true after the disconnect grace period expires; the player is folded and sat out while remaining `DISCONNECTED` until removal)

**Validation**:
- Stack cannot be negative.
- Hole cards are private and only visible to the player.
- Stack top‑up occurs between hands when stack < 5BB (20 chips).

### Hand
Represents a single poker hand from deal to showdown.

**Fields**:
- `id`: unique identifier (UUID or integer)
- `table`: reference to the Table (`table_id` in the logical model)
- `players`: list of Player references participating in the hand
- `deck`: shuffled copy of the Deck used for the hand
- `community_cards`: array of 0–5 cards (copied to Table for convenience)
- `pot`: total chips in the main pot (copied from Table)
- `side_pots`: list of side pots (copied from Table)
- `player_bets`: chips contributed by each player (aligned with `players`); tracks the current betting round in a live server hand and resets when a round completes, while side-pot calculation reads it as each player's contribution
- `folded`: whether each player has folded (aligned with `players`)
- `has_acted`: whether each player has acted at the current bet level (aligned with `players`); reset when a round advances or a full raise reopens action, but not by a short all-in raise
- `current_betting_round`: enum { PREFLOP, FLOP, TURN, RIVER, SHOWDOWN }
- `last_advanced_round`: betting round most recently left by a round advance, or `SHOWDOWN` when the hand ended directly (fold-to-win / all-in runout) or no round has advanced yet
- `current_player_to_act`: reference to Player whose turn it is (`nullptr` when no one is to act)
- `min_raise`: minimum total bet a raise must reach (initial preflop value is 2×BB = 8; resets to BB = 4 on each postflop street; after a full raise becomes `new_total + (new_total - previous_max)`; a short all-in raise leaves it unchanged)
- `history`: list of actions (player, action, amount, timestamp in UNIX epoch milliseconds)
- `winners`: list of Player references who won (populated at showdown/hand end)
- `completed_at`: timestamp when hand finished (UNIX epoch milliseconds)

**Validation**:
- Betting rounds follow standard NLHE order.
- Minimum raise-to is at least the big blind (4); preflop it is one big blind above the posted big blind (8).
- All‑in situations create side pots; uncalled excess is returned.

### Deck
Standard 52‑card deck.

**Fields**:
- `cards`: array of 52 card strings (e.g., ["Ah", "Kh", ...])
- `next_card_index`: integer pointing to the next card to deal

**Validation**:
- Cards are unique.
- Deck is shuffled before each hand.

## Relationships

- A **Table** has exactly two **Player** seats (one‑to‑two).
- A **Table** has zero or one active **Hand** (one‑to‑zero/one).
- A **Hand** belongs to one **Table** (many‑to‑one).
- A **Hand** involves two **Player**s (many‑to‑many).
- A **Hand** uses one **Deck** (one‑to‑one).
- A **Player** can be seated at one **Table** (one‑to‑one).

## State Transitions

### Table State Machine
1. `WAITING_FOR_PLAYERS` → `HAND_IN_PROGRESS` when two players are connected and seated.
2. `HAND_IN_PROGRESS` → `WAITING_FOR_PLAYERS` after pot distribution and stack top‑up (the `HAND_COMPLETE` enum value is not observed as a stable state).

### Player Connection State
1. `CONNECTED` → `DISCONNECTED` on network loss (grace timer starts).
2. `DISCONNECTED` → `CONNECTED` on successful re‑join with the same player ID before removal (timers cancelled; `is_sitting_out` cleared).
3. `DISCONNECTED` → sitting out after grace time expires: `is_sitting_out = true`, the player is folded and sat out (the removal timer starts).
4. Sitting out → removed after the removal timeout; the player is removed from the table and the seat becomes empty.

### Hand Betting Rounds
1. `PREFLOP` → `FLOP` after all players have acted and no more betting possible.
2. `FLOP` → `TURN` (same condition).
3. `TURN` → `RIVER` (same condition).
4. `RIVER` → `SHOWDOWN` (same condition).
5. Any round can transition to `SHOWDOWN` if all but one player folds.

## Validation Rules (from Requirements)

- **FR‑002**: Standard NLHE rules enforced by the Hand state machine.
- **FR‑003**: Bets must be integers, minimum bet = big blind (4), maximum bet = player's stack.
- **FR‑004**: Disconnection handling: ample time (configurable, default 30 seconds) before marking player folded.
- **FR‑005**: Removal timeout (configurable, default 1 minute) before removing inactive client.
- **FR‑006**: Player stack starts at 100BB (400 chips at 2/4 blinds).
- **FR‑008**: Stack top‑up when stack < 5BB (20 chips) between hands, not during a hand.
- **FR‑009**: Random delay of 0.5–3 seconds before each bot action.
- **FR‑010**: Server must handle malformed messages gracefully (return error, disconnect abusive clients).

## Data Representation

- Cards: two‑character string: rank (A, K, Q, J, T, 9–2) + suit (h, d, c, s). Example: "Ah" = Ace of hearts.
- Chip amounts: integers (no fractional chips).
- Timestamps: UNIX epoch milliseconds.
- Enums: represented as strings in JSON (e.g., "PREFLOP").

## Persistence

No persistent storage required; all state is held in memory. If server restarts, the game resets.