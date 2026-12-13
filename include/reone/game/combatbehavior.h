#pragma once
#include "object/creature.h"
#include "d20/class.h"
namespace reone::game::behavior {
enum Mode { Aggressive, Defensive, Ranged, Stationary, JediSupport, Grenadier, Count };
inline bool isJedi(const Creature &creature) {
    for (const auto &[clazz, level] : creature.attributes().classLevels())
        if (clazz && level > 0 && clazz->isSpellCaster()) return true;
    return false;
}
inline bool available(const Creature &creature, int mode) {
    return mode >= 0 && mode < Count &&
        (mode != JediSupport || isJedi(creature)) && (mode != Grenadier || !isJedi(creature));
}
inline int nameStrRef(int mode) {
    static constexpr int names[] = {123703, 123704, 123705, 123706, 126013, 126053};
    return names[mode >= 0 && mode < Count ? mode : 0];
}
inline const char *icon(int mode) {
    static constexpr const char *icons[] = {"ib_aggressive", "ib_defensive", "ib_ranged", "ib_stationary", "ib_jedisupport", "ib_grenadier"};
    return icons[mode >= 0 && mode < Count ? mode : 0];
}
}
