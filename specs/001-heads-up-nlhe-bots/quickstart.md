# Quick Start

## Prerequisites

- Linux environment (Ubuntu 20.04+ recommended)
- C++17 compiler (g++ 9+ or clang 10+)
- CMake 3.15+
- Boost headers (Boost.Beast, Boost.Asio)
- nlohmann/json (header-only, fetched automatically by CMake if not available)
- Google Test (optional, for running tests)

## Installation

### Ubuntu/Debian

```bash
sudo apt update
sudo apt install -y g++ cmake libboost-all-dev nlohmann-json3-dev googletest
```

### Other Distributions

Install equivalent packages for Boost, CMake, and a C++17 compiler.

## Building the Project

```bash
git clone <repository-url>
cd <repository>
mkdir build && cd build
cmake -DCMAKE_BUILD_TYPE=Release ..
make -j$(nproc)
```

This will produce two executables (relative to the build directory):
- `./src/server/poker_server`
- `./src/client/poker_bot`

If Boost headers live in a non-standard prefix, point CMake at the directory containing `boost/beast.hpp`:

```bash
cmake -DCMAKE_BUILD_TYPE=Release -DBOOST_INCLUDE_DIR=/path/to/boost/include ..
```

## Running the Server

```bash
./src/server/poker_server --port 8080 --ample-time 30 --removal-timeout 60
```

Options:
- `--port`: WebSocket port (default 8080)
- `--ample-time`: grace period for disconnections in seconds (default 30)
- `--removal-timeout`: time after which disconnected players are removed in seconds (default 60)
- `--action-timeout`: per-action timeout in milliseconds (default 30000)
- `--disconnect-grace-time`: alias for setting the grace period directly in milliseconds
- `--help`: print usage and defaults

The server will wait for two clients to connect.

## Running the Client (Bot)

```bash
./src/client/poker_bot localhost 8080 RandomBot
```

Options:
- `host`: server hostname (default: localhost)
- `port`: server port (default: 8080)
- `name`: display name (default: Bot)

Run two instances (in separate terminals) to start a heads‑up game.

## Testing

To run the unit tests:

```bash
cd build
ctest --output-on-failure
```

Contract and integration tests are available in `tests/contract/` and `tests/integration/`.

## Configuration

Server configuration is provided exclusively via command‑line arguments (see “Running the Server” above). No configuration files are used, per spec requirement.

### Bot Behavior

The bot follows the fixed defaults from the specification:

- Random decision delay: 0.5–3 seconds (500–3000 ms) before each action
- Starting stack: 100 BB (400 chips at 2/4 blinds)
- Automatic top-up: between hands, when the stack falls below 5 BB (20 chips), restored to 100 BB

## Development

### Code Style

Format code with clang‑format:

```bash
find src -name '*.cpp' -o -name '*.hpp' | xargs clang-format -i
```

Run clang‑tidy for static analysis:

```bash
cd build
cmake -DCMAKE_EXPORT_COMPILE_COMMANDS=ON ..
run-clang-tidy
```

### Adding New Features

1. Follow TDD: write tests first in `tests/unit/`.
2. Implement in `src/core/` for shared logic, `src/server/` for server‑side, `src/client/` for bot logic.
3. Update the WebSocket message contracts in `specs/001-heads-up-nlhe-bots/contracts/`.
4. Run integration tests to ensure compatibility.

## Troubleshooting

- **Connection refused**: Ensure server is running and listening on the correct port.
- **Boost not found**: Install Boost development packages (`libboost-all-dev`).
- **JSON library missing**: CMake will automatically download nlohmann/json; otherwise install `nlohmann-json3-dev`.
- **Random decisions seem predictable**: The bot uses `std::mt19937` seeded from `std::random_device`; ensure your system provides entropy.

## Next Steps

- Review the full specification in `specs/001-heads-up-nlhe-bots/spec.md`.
- Examine the implementation plan in `specs/001-heads-up-nlhe-bots/plan.md`.
- Explore the data model and API contracts in the same directory.