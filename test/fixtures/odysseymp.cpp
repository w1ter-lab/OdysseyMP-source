// Copyright (c) 2026 The reone project contributors.
// SPDX-License-Identifier: GPL-3.0-or-later
// Shared fixture implementations for the focused OdysseyMP executable only.
// Full tests obtain these helpers from their original test translation units.
#include "game.h"
#include "reone/game/game.h"
#include "reone/game/object/module.h"
#include "reone/game/object/area.h"
#include "reone/game/object/creature.h"
#include "reone/resource/gff.h"
#include "reone/resource/parser/gff/ifo.h"
using namespace reone;
using namespace reone::game;
using namespace reone::resource;

// From game/object.cpp
void TestGameModule::setPerceptionRanges(Creature &creature, float sight, float hearing) {
    creature._perception.sightRange = sight;
    creature._perception.hearingRange = hearing;
}

void TestGameModule::setOnNotice(Creature &creature, std::string script) {
    creature._onNotice = std::move(script);
}

void TestGameModule::updatePerception(Area &area) {
    area.doUpdatePerception();
}

// From game/object.cpp
std::pair<std::string, std::string> reone::game::TestGameModule::scheduledTransition(const Game &game) {
    return {game._nextModule, game._nextEntry};
}

// From game/object.cpp
void reone::game::TestGameModule::setActiveModuleArea(Game &game, std::shared_ptr<Area> area) {
    game._module = game.newModule();
    game._module->_area = std::move(area);
}

// From game/object.cpp
void reone::game::TestGameModule::replaceActiveModule(Game &game, std::shared_ptr<Area> area) {
    game._module.reset();
    game._module = game.newModule();
    game._module->_area = std::move(area);
}

// From game/object.cpp
const void *reone::game::TestGameModule::activeModuleAddress(const Game &game) {
    return game._module.get();
}

// From game/pazaakintegration.cpp
void reone::game::TestGameModule::setCurrentScreen(Game &game, int screen) {
    game.changeScreen(static_cast<Game::Screen>(screen));
}

// From game/pazaakintegration.cpp
void reone::game::TestGameModule::setConversation(Game &game, Conversation *conversation) {
    game._conversation = conversation;
}

// From game/runtimesession.cpp
uint32_t reone::game::TestGameModule::nextObjectId(const Game &game) {
    return game._nextObjectId;
}

// From game/runtimesession.cpp
void reone::game::TestGameModule::registerSavedModuleReferenceTarget(
    Game &game,
    const std::shared_ptr<Module> &module,
    const SerializedIdentityContext &identityContext) {
    game.registerSavedModuleReferenceTarget(module, identityContext);
}

// From game/worldtime.cpp
void reone::game::TestGameModule::advanceWorldTime(Game &game, float dt) {
    game.advanceWorldTime(dt);
}

// From game/modulename.cpp
void reone::game::TestGameModule::loadModuleInfo(
    Module &module,
    std::string name,
    const resource::Gff &ifo) {

    module._name = std::move(name);
    module.loadInfo(resource::generated::parseIFO(ifo));
}
