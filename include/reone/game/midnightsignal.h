#pragma once

#include <chrono>
#include <string_view>

namespace reone::game {

inline constexpr char kMidnightModule[] = "fb_midnight";
inline constexpr char kMidnightModeSuffix[] = "/midnight-signal";
inline constexpr char kMidnightProgressFolder[] = "midnight-signal";

constexpr bool midnightFinaleOpen(std::chrono::system_clock::time_point now) {
    using namespace std::chrono;
    // Vilnius is on EET at both ends of this window.
    return now >= system_clock::time_point(seconds(1798732800)) &&
           now < system_clock::time_point(seconds(1799100000));
}

} // namespace reone::game
