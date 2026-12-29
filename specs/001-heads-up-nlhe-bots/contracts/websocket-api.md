# WebSocket API Contract

## Connection Establishment

1. Client opens a WebSocket connection to `ws://server:port/table`.
2. Server sends a `welcome` message with assigned player ID and current table state.
3. Client must send a `join` message to take a seat (if empty).

## Message Format

All messages are JSON objects with a `type` string field and a `payload`
object field.

```json
{
  "type": "message_type",
  "payload": { ... }
}
```

## Server → Client Messages

### `welcome`
Sent immediately after connection. `current_hand` is the active `hand_id`
string when a hand is in progress, otherwise `null`. Each seat is either a
seat object or `null` when the seat is empty. `connected` is `false` while a
seated player is in their disconnection grace period. `pot`,
`community_cards`, and `dealer_button_position` reflect live table state.

```json
{
  "type": "welcome",
  "payload": {
    "player_id": "uuid",
    "table": {
      "seat_1": { "player_id": "uuid", "stack": 400, "connected": true },
      "seat_2": null,
      "current_hand": null,
      "pot": 0,
      "community_cards": [],
      "dealer_button_position": 0
    }
  }
}
```

### `join_ack`
Sent to a joining or reconnecting client after a valid `join`.

```json
{
  "type": "join_ack",
  "payload": {
    "player_id": "uuid",
    "seat": 0
  }
}
```

### `hand_started`
Indicates a new hand has begun. `players` is ordered by seat (`seat_1`, then
`seat_2`), and each `stack` is the stack after blinds have been posted.
`hole_cards` is populated only for the recipient; the opponent's array is
empty. `dealer_position` is the dealer button seat (`0` = seat_1, `1` =
seat_2); in heads-up the button posts the small blind and acts first
preflop. `min_raise` is the minimum total bet a raise must reach (one big
blind above the current highest bet, so `8` preflop). Amounts in
`action_request` are additional chips beyond the player's current bet.

```json
{
  "type": "hand_started",
  "payload": {
    "hand_id": "uuid",
    "players": [
      { "player_id": "uuid", "stack": 398, "hole_cards": ["Ah", "Kd"] },
      { "player_id": "uuid", "stack": 396, "hole_cards": [] }
    ],
    "small_blind": 2,
    "big_blind": 4,
    "dealer_position": 0,
    "current_player_to_act": "uuid",
    "min_raise": 8
  }
}
```

### `action_request`
Sent to the player whose turn it is. `possible_actions` is a subset of
`["fold", "call", "raise"]`:

- `call` covers both calling and checking (`call_amount` is `0` when nothing
  is owed).
- `call_amount` is the number of additional chips a call puts in, capped at
  the player's stack (a short all-in call).
- `min_raise` and `max_raise` are additional chips on top of the player's
  current bet. `max_raise` is the player's whole remaining stack.
  `min_raise` is capped at `max_raise` when only a short all-in raise is
  legal. Every integer in `[min_raise, max_raise]` is an accepted raise.
- `raise` is omitted when it is not legal, including when a short all-in
  raise did not reopen the betting for a player who already acted.
- If the player does not act within `timeout_ms`, the server folds them.

```json
{
  "type": "action_request",
  "payload": {
    "hand_id": "uuid",
    "possible_actions": ["fold", "call", "raise"],
    "call_amount": 2,
    "min_raise": 6,
    "max_raise": 398,
    "timeout_ms": 30000
  }
}
```

### `action_applied`
Broadcast to all players after a player acts, including folds applied by an
action timeout or disconnection grace expiry (`amount` is `0` for folds).
`new_stack` is the acting player's stack after the action. `pot` is the total
chips committed so far. `next_player_to_act` is the player to act next, or
the empty string `""` when the hand has ended or reached showdown.

```json
{
  "type": "action_applied",
  "payload": {
    "hand_id": "uuid",
    "player_id": "uuid",
    "action": "raise",
    "amount": 20,
    "new_stack": 380,
    "pot": 44,
    "next_player_to_act": "uuid"
  }
}
```

### `community_cards_dealt`
Broadcast when new community cards are revealed. `round` is `"flop"`,
`"turn"`, or `"river"`. `cards` is the board visible after that street
(3, 4, or 5 cards respectively). A multi-street all-in runout emits one
message per street. `next_player_to_act` is `""` when no player is to act
(for example during an all-in runout).

```json
{
  "type": "community_cards_dealt",
  "payload": {
    "hand_id": "uuid",
    "round": "flop",
    "cards": ["2h", "5d", "9c"],
    "pot": 100,
    "next_player_to_act": "uuid"
  }
}
```

### `hand_completed`
Sent when hand ends (showdown or fold).

```json
{
  "type": "hand_completed",
  "payload": {
    "hand_id": "uuid",
    "winners": [
      { "player_id": "uuid", "amount_won": 200, "hand_rank": "two_pair" }
    ],
    "pot_distribution": [
      { "pot_index": 0, "winner_id": "uuid", "amount": 200 }
    ],
    "side_pots": [
      { "pot_index": 1, "amount": 50, "eligible_seats": [0, 1] }
    ],
    "updated_stacks": {
      "uuid": 600,
      "uuid": 200
    }
  }
}
```

- `winners` has one entry per winner and aggregates that winner's total
  across the main pot and any side pots. `hand_rank` is the lowercase rank
  name (`high_card`, `one_pair`, `two_pair`, `three_of_a_kind`, `straight`,
  `flush`, `full_house`, `four_of_a_kind`, `straight_flush`, `royal_flush`),
  or `"unknown"` for a fold-to-win or when fewer than 5 cards are available.
- `pot_distribution` has one entry per pot recipient. `pot_index` `0` is the
  main pot; each side pot uses its 1-based `pot_index` from `side_pots`.
  Tied winners receive equal shares, with odd chips awarded in button order
  (dealer seat first).
- `side_pots` is empty when no side pot exists.
- `updated_stacks` reports the post-distribution, post-top-up stacks.

### `top_up_ack`
Sent in response to a `top_up` request allowed between hands. `new_stack`
is the resulting stack: restored to the starting stack (400) when the
player is below the top-up threshold (5 BB = 20 chips), otherwise unchanged.

```json
{
  "type": "top_up_ack",
  "payload": {
    "player_id": "uuid",
    "new_stack": 400
  }
}
```

### `player_disconnected`
Broadcast when a player loses connection.

```json
{
  "type": "player_disconnected",
  "payload": {
    "player_id": "uuid",
    "remaining_grace_time_ms": 30000
  }
}
```

### `player_reconnected`
Broadcast when a player re‑joins within grace period.

```json
{
  "type": "player_reconnected",
  "payload": {
    "player_id": "uuid"
  }
}
```

### `player_removed`
Broadcast when a player is removed after timeout.

```json
{
  "type": "player_removed",
  "payload": {
    "player_id": "uuid",
    "seat": 0
  }
}
```

### `error`
Sent for invalid messages or conditions.

```json
{
  "type": "error",
  "payload": {
    "code": "invalid_amount",
    "message": "Amount cannot be negative"
  }
}
```

## Client → Server Messages

### `join`
Client requests to take a seat (if empty). The optional `player_id` is used
to reconnect to a disconnected seat during the grace period. `name` is
always required. On reconnect, the server reissues `action_request` if it
is the reconnected player's turn and otherwise starts the next hand once
both players can act.

```json
{
  "type": "join",
  "payload": {
    "name": "BotAlice",
    "player_id": "optional-previous-player-id"
  }
}
```

### `action`
Client response to `action_request`. `amount` must be a non-negative
integer: `0` for fold, the exact call (or check) amount for call, or a raise
amount within the advertised `[min_raise, max_raise]` range.

```json
{
  "type": "action",
  "payload": {
    "hand_id": "uuid",
    "action": "raise",
    "amount": 20
  }
}
```

### `top_up`
Requests a top-up to the starting stack when below the top-up threshold.
Only valid between hands; during an active hand the server responds with
error code `top_up_during_hand`.

```json
{
  "type": "top_up",
  "payload": {}
}
```

### `ping`
Keep‑alive (optional). Server responds with `pong`.

```json
{
  "type": "ping",
  "payload": {}
}
```

## Error Handling

- If a client sends an invalid message, the server replies with an `error` message and may close the connection on repeated abuse.
- Error codes:
  - `invalid_json`: the message is not valid JSON.
  - `invalid_message`: envelope/schema problem (not an object, missing or wrong-typed `type`/`payload`, or wrong-typed fields).
  - `invalid_message_type`: unknown `type` value.
  - `invalid_input`: missing or invalid required payload fields (for example missing/empty/too-long `name`, or missing `hand_id`/`action`/`amount`).
  - `invalid_amount`: `amount` is not an integer, is negative, or is out of integer range.
  - `invalid_action`: invalid action name, or the action is not allowed by the current state (amount not matching the rules, insufficient stack, out of turn, or player cannot act).
  - `invalid_hand`: no active hand or `hand_id` mismatch.
  - `unauthorized`: the session is not associated with a player.
  - `player_not_found`: the player is not seated at the table.
  - `table_full` / `seat_unavailable`: no seat could be assigned.
  - `player_already_connected`: reconnect attempt for a player with another active session.
  - `top_up_during_hand`: `top_up` sent while a hand is in progress.
  - `internal_error`: unexpected server-side failure.
- An `action` sent out of turn is rejected with `invalid_action`.
- If a client disconnects, the server starts the grace timer; if the client re‑connects with the same player ID during the grace period it resumes its seat. After grace expiry the player is folded and sat out; after the removal timeout the player is removed and the seat is freed.

## Timeouts

- **Action timeout**: 30 seconds per player (configurable). If no action, player is folded.
- **Disconnection grace time**: 30 seconds (configurable) before being marked folded and sat out.
- **Removal timeout**: 1 minute (configurable) before being removed from the table.

## Example Flow

1. Client connects → receives `welcome`.
2. Client sends `join` → server assigns seat.
3. When two players are joined, server starts hand → `hand_started`.
4. Server sends `action_request` to first player.
5. Client responds with `action` → server broadcasts `action_applied`.
6. Repeat until hand ends → `hand_completed`.
7. Begin next hand.
