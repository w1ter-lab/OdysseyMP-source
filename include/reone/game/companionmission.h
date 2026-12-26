#pragma once

#include <string_view>

namespace reone::game {

// K2 modules where a playable squad replaces the Exile, unlike a solo interlude.
inline bool isCompanionSquadModule(std::string_view module) {
    return module == "351nar" || module == "410dxn" || module == "411dxn";
}

}
