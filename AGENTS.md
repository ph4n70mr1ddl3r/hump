# hump Development Guidelines

Last updated: 2027-01-02

## Active Technologies
- C++17 + Boost.Beast (WebSocket/HTTP), Boost.Asio, nlohmann/json (fetched by CMake via FetchContent)
- Google Test (fetched by CMake via FetchContent when BUILD_TESTS=ON, the default)

## Build

```bash
cmake -DCMAKE_BUILD_TYPE=Release -S . -B build
cmake --build build -j$(nproc)          # builds poker_server, poker_bot, and tests
```

Build just the two executables (skips tests):

```bash
cmake --build build --target poker_server poker_bot
```

Executables land at `build/src/server/poker_server` and `build/src/client/poker_bot`.

## Test

```bash
ctest --test-dir build --output-on-failure
```

Test binaries live under `build/tests/unit/...` (core, server, client, common,
edge_cases) and are registered with CTest via `gtest_discover_tests`.
`BUILD_SERVER`/`BUILD_CLIENT`/`BUILD_TESTS` CMake options (all default ON)
control what gets built; the server targets need Boost.Asio/Boost.Beast
headers (see README for the Boost install/layout notes).

## Run

```bash
./build/src/server/poker_server --port 8080 --ample-time 30 --removal-timeout 60
./build/src/client/poker_bot localhost 8080 RandomBot
```

See README.md and specs/001-heads-up-nlhe-bots/quickstart.md for all options
and the WebSocket contract.

## Code Style

C++17: Follow standard conventions.

## Project Structure

```text
src/
  core/     # rules engine: cards, deck, hand ranking, pot math (no Boost needed)
  server/   # WebSocket server: table manager, game session, player state
  client/   # bot client: WebSocket client + random strategy
  common/   # shared utilities: logging, JSON serialization, uuid, time, constants
tests/
  unit/         # gtest unit tests per module
  integration/  # end-to-end hand/server tests
specs/          # feature specs, data model, WebSocket API contract
```

<!-- MANUAL ADDITIONS START -->
<!-- MANUAL ADDITIONS END -->
