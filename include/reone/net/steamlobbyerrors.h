#pragma once
#include <string>
namespace reone::net {
// Valve EChatRoomEnterResponse values. Keep machine-readable reasons separate
// from UI text so an asynchronous rejection is not reduced to a generic error.
inline std::string steamLobbyEntryError(unsigned response) {
    switch (response) {
    case 1: return {};
    case 2: return "steam:lobby_closed";
    case 3: return "steam:join_denied";
    case 4: return "steam:lobby_full";
    case 6: return "steam:banned";
    case 7: return "steam:limited_account";
    default: return "steam:lobby_error:" + std::to_string(response);
    }
}
}
