/* Copyright (c) 2026 The reone project contributors */
#pragma once

#include "game.h"
#include "object/creature.h"
#include "party.h"
#include "reone/scene/node.h"

namespace reone::game {

// Scripted K2 control parks the canonical hero without retiring its runtime.
// A stunt participant may still be explicitly shown by the authored scene.
inline bool isParkedCanonicalHero(const Object &object) {
    auto &game = object.game();
    return game.isTSL() && !object.isStuntMode() &&
           game.party().controlledNpc() != kNpcPlayer &&
           game.party().actualPlayer().get() == &object;
}

} // namespace reone::game
