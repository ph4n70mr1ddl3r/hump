#pragma once

#include <chrono>
#include <cstdint>

namespace common {

// Current wall-clock time as milliseconds since the UNIX epoch.
inline uint64_t nowMs() {
    using namespace std::chrono;
    return static_cast<uint64_t>(
        duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count());
}

} // namespace common
