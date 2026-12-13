#include "engine.h"
#include "reone/game/game.h"
#include "reone/game/object/creature.h"

using namespace reone;
using namespace reone::game;
using namespace reone::game::pazaak;
void reone::game::TestGameModule::configurePazaak(
    Game &game,
    bool guiLoadSucceeds,
    PazaakSession::HandSelector playerSelector,
    PazaakSession::HandSelector opponentSelector,
    PazaakSession::MainDeckFactory mainDeckFactory,
    std::function<void(const std::string &, uint32_t)> continuation) {

    game._pazaakGuiLoadOverride = [guiLoadSucceeds]() { return guiLoadSucceeds; };
    game._pazaakPlayerHandSelector = std::move(playerSelector);
    game._pazaakOpponentHandSelector = std::move(opponentSelector);
    game._pazaakMainDeckFactory = std::move(mainDeckFactory);
    game._pazaakFirstParticipantSelector = [](size_t) { return Participant::One; };
    game._pazaakPaceAutomaticDraws = false;
    game._pazaakContinuationOverride = std::move(continuation);
    game._pazaakOpponentDeckOverride = PazaakSession::temporaryK1OpponentSideDeck();
    // Own two of every card type the running title stores; entries beyond the
    // title's table stay zero so a save round trip is byte-for-byte stable.
    size_t cardCount = game.isTSL() ? Party::kK2PazaakCardCount : Party::kK1PazaakCardCount;
    Party::PazaakCardCounts counts {};
    for (size_t i = 0; i < cardCount; ++i) {
        counts[i] = 2;
    }
    Party::PazaakSideDeck sideDeck;
    sideDeck.fill(-1);
    game._party.setPazaakData(std::move(counts), std::move(sideDeck), cardCount);
}

size_t reone::game::TestGameModule::delayedActionCount(const Object &object) {
    return object._delayed.size();
}

uint64_t reone::game::TestGameModule::savedGraphGeneration(const Game &game) {
    return game._savedGraphGeneration;
}

void reone::game::TestGameModule::setAreaRuntimePath(
    Creature &creature, Pathfinder &pathfinder) {
    pathfinder.paths.emplace_back();
    pathfinder.paths.back().active = true;
    creature._path = Path {static_cast<int32_t>(pathfinder.paths.size() - 1)};
}

bool reone::game::TestGameModule::hasAreaRuntimePath(const Creature &creature) {
    return creature._path.has_value();
}

