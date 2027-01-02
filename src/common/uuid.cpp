#include "uuid.hpp"
#include <random>
#include <sstream>
#include <iomanip>

namespace common {
namespace uuid {

namespace {
    thread_local std::random_device rd;
    thread_local std::mt19937 gen(rd());
    thread_local std::uniform_int_distribution<uint32_t> dis(0, 0xFFFFFFFF);
}

std::string generate() {
    std::stringstream ss;
    ss << std::hex << std::setfill('0');
    ss << std::setw(8) << dis(gen);
    ss << '-';
    ss << std::setw(4) << (dis(gen) & 0xFFFF);
    ss << '-';
    ss << std::setw(4) << (dis(gen) & 0xFFFF);
    ss << '-';
    ss << std::setw(4) << (dis(gen) & 0xFFFF);
    ss << '-';
    // The node group is 12 hex digits (48 bits), but a single draw yields at
    // most 8 hex digits (32 bits): std::setw only pads to the minimum width,
    // so a lone draw here zero-pads the group to "0000xxxxxxxx" and the top
    // 16 bits of every node field are structurally zero. Emit two draws
    // (8 + 4 hex digits, the second masked to 16 bits like the groups above)
    // for the full 48 bits.
    ss << std::setw(8) << dis(gen);
    ss << std::setw(4) << (dis(gen) & 0xFFFF);
    return ss.str();
}

} // namespace uuid
} // namespace common