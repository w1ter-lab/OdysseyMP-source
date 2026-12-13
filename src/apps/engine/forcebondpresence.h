#pragma once

#include "reone/game/midnightsignal.h"
#include <cstdint>
#include <string>
#include <string_view>

namespace reone {
struct ForceBondPresence {
    std::string details;
    std::string state;
    int players;
    int capacity;
    uint64_t lobby;
};

inline ForceBondPresence forceBondPresence(bool active, std::string_view module,
                                           std::string location, bool storyPlus,
                                           int players, uint64_t lobby) {
    const int capacity = storyPlus ? 8 : 3;
    if (!active) {
        location = "Main menu";
        players = 0;
        lobby = 0;
    } else if (module == game::kMidnightModule) {
        location = "Midnight Signal | New Year event";
    } else if (location.empty()) {
        location = "Exploring the galaxy";
    }
    if (players > 0) location += " | " + std::to_string(players) + "/" + std::to_string(capacity) + " players";
    return {storyPlus ? "KOTOR II: Force Bond | Story+" : "KOTOR II: Force Bond | Story",
            location, players, capacity, lobby};
}
} // namespace reone
