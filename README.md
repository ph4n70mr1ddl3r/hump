# Heads-up NLHE Bot Server

A C++ server hosting a single heads-up No Limit Texas Hold'em table for two WebSocket clients.

## Features

- Standard NLHE rules with configurable timeouts
- Random-strategy bots with human-like delays
- Automatic stack top-up when low
- Graceful disconnection handling with reconnection support
- WebSocket API with JSON message format

## Quick Start

See [specs/001-heads-up-nlhe-bots/quickstart.md](specs/001-heads-up-nlhe-bots/quickstart.md) for detailed instructions.

### Prerequisites

- Linux environment (Ubuntu 20.04+ recommended)
- C++17 compiler (g++ 9+ or clang 10+)
- CMake 3.15+
- Boost headers (Boost.Beast, Boost.Asio)
- nlohmann/json (fetched automatically by CMake if not available)
- Google Test (optional, for running tests)

### Building

```bash
git clone <repository-url>
cd <repository>
mkdir build && cd build
cmake -DCMAKE_BUILD_TYPE=Release ..
make -j$(nproc)
```

If Boost headers are installed in a non-standard location, add
`-DBOOST_INCLUDE_DIR=/path/to/boost/include` to the `cmake` command.

This produces two executables under `src/server/` and `src/client/` (paths below are relative to the build directory):

- `./src/server/poker_server`
- `./src/client/poker_bot`

### Running the Server

```bash
./src/server/poker_server --port 8080 --ample-time 30 --removal-timeout 60
```

Options:
- `--port`: WebSocket port (default: 8080)
- `--ample-time`: disconnection grace period in seconds (default: 30)
- `--removal-timeout`: removal timeout for inactive disconnected players in seconds (default: 60)
- `--action-timeout`: per-action timeout in milliseconds (default: 30000)
- `--disconnect-grace-time`: grace period in milliseconds (alternative to `--ample-time`; same setting)

### Running the Client (Bot)

```bash
./src/client/poker_bot localhost 8080 RandomBot
```

Run two instances in separate terminals to start a heads‑up game.

## Testing

To run the unit tests:

```bash
cd build
ctest --output-on-failure
```

Contract and integration tests are available in `tests/contract/` and `tests/integration/`.

## Documentation

- [Specification](specs/001-heads-up-nlhe-bots/spec.md)
- [Implementation Plan](specs/001-heads-up-nlhe-bots/plan.md)
- [Data Model](specs/001-heads-up-nlhe-bots/data-model.md)
- [WebSocket API Contract](specs/001-heads-up-nlhe-bots/contracts/websocket-api.md)
- [Research & Technology Decisions](specs/001-heads-up-nlhe-bots/research.md)

## License

No license file is included in this repository.
