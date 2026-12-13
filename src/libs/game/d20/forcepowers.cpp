/*
 * Copyright (c) 2026 The reone project contributors
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "reone/game/d20/forcepowers.h"

#include "reone/game/d20/spell.h"
#include "reone/game/d20/spells.h"
#include "reone/game/game.h"
#include "reone/game/coopsession.h"
#include "reone/game/floatingtext.h"
#include "reone/game/messagelog.h"
#include "reone/game/object/creature.h"
#include "reone/game/object/area.h"
#include "reone/game/object/module.h"
#include "reone/game/party.h"
#include "reone/script/program.h"
#include "reone/script/format/ncswriter.h"
#include "reone/system/stream/memoryoutput.h"
#include "reone/net/bytes.h"

#include <cstdlib>
#include <string_view>

namespace reone {

namespace game {

std::vector<std::shared_ptr<Creature>> coopForceParty(Game &game, const Creature &caster) {
    auto *coop = game.coop();
    auto module = game.module();
    if (!coop || !coop->isHost() || !module || !module->area() ||
        (!game.party().isMember(caster) && !coop->isPlayerControlled(caster.id()))) return {};
    std::vector<std::shared_ptr<Creature>> members;
    auto add = [&](std::shared_ptr<Creature> member) {
        if (member && std::find(members.begin(), members.end(), member) == members.end())
            members.push_back(std::move(member));
    };
    add(game.getObjectById<Creature>(caster.id()));
    for (int i = 0; i < game.party().getSize(); ++i) add(game.party().getMember(i));
    for (const auto &object : module->area()->getObjectsByType(ObjectType::Creature)) {
        auto creature = std::static_pointer_cast<Creature>(object);
        if (coop->isPlayerControlled(creature->id())) add(std::move(creature));
    }
    return members;
}

std::shared_ptr<script::ScriptProgram> expandForcePartyProgram(
    const std::shared_ptr<script::ScriptProgram> &source, size_t partySize) {
    if (!source || partySize <= 3 || partySize > 64 ||
        (source->name() != "k_sp1_generic" && source->name() != "k2:k_sp1_generic")) return source;
    // These are the 29 party-enumeration loops in the retail K2 script.
    // Verify the entire original bytecode before using offsets: a Workshop
    // script, another game version, or a recompiled mod is never rewritten.
    static constexpr uint32_t bounds[] {4067,15835,16692,18599,21333,25689,26361,
        29460,33863,34761,35451,36427,40302,41186,48070,49107,50144,51057,
        51808,53381,64609,65099,66168,67962,68809,69662,70489,71313,72093};
    static std::weak_ptr<script::ScriptProgram> cachedSource;
    static bool verified = false;
    static std::map<size_t, std::shared_ptr<script::ScriptProgram>> cache;
    if (cachedSource.lock() != source) {
        cachedSource = source;
        cache.clear();
        verified = false;
        if (source->length() == 95077) {
            ByteBuffer bytes;
            script::NcsWriter(*source).save(std::make_shared<MemoryOutputStream>(bytes));
            net::Fnv1a64 hash;
            hash.update(bytes.data(), bytes.size());
            verified = hash.value() == 0x3f45caaa1fddade1ull;
        }
    }
    if (!verified) return source;
    if (auto found = cache.find(partySize); found != cache.end()) return found->second;
    auto result = std::make_shared<script::ScriptProgram>(source->name());
    size_t replaced = 0;
    for (auto instruction : source->instructions()) {
        if (std::find(std::begin(bounds), std::end(bounds), instruction.offset) != std::end(bounds)) {
            if (instruction.type != script::InstructionType::CONSTI || instruction.intValue != 3) return source;
            instruction.intValue = static_cast<int>(partySize);
            ++replaced;
        }
        result->add(std::move(instruction));
    }
    if (replaced != std::size(bounds)) return source;
    result->setLength(source->length());
    cache[partySize] = result;
    return result;
}

bool isHUDForcePower(const Spell &spell) {
    // K2 leaves the talent category at zero for these active powers.
    // Force Camouflage and dialogue-only powers remain passive here.
    const bool activeWithoutCategory =
        spell.label.find("FORCE_BODY") != std::string::npos ||
        spell.label.find("DRAIN_FORCE") != std::string::npos;
    return spell.userType == kForcePowerUserType &&
           (spell.category != 0 || activeWithoutCategory);
}

bool checkForcePowerCost(Game &game, const Creature &caster, const Spell &spell) {
    // Replica Force totals arrive in delayed snapshots. The host validates
    // against the actual character, including recovery since the last snapshot.
    if (auto *coop = game.coop(); coop && coop->isClient()) {
        return true;
    }
    if (caster.canAffordForcePower(spell)) {
        return true;
    }
    const char *language = std::getenv("FORCEBOND_GAME_LANGUAGE");
    const bool russian = language && std::string_view(language) == "ru";
    const std::string text = russian
        ? "Недостаточно Силы (нужно " + std::to_string(caster.forcePowerCost(spell)) +
              ", доступно " + std::to_string(caster.currentForce()) + ")"
        : "Not enough Force points (need " + std::to_string(caster.forcePowerCost(spell)) +
              ", have " + std::to_string(caster.currentForce()) + ")";
    game.floatingText().addMessage(caster, text);
    game.messageLog().add(MessageLog::kFeedbackMessageType, MessageLog::Style::Normal, text);
    return false;
}

std::vector<std::shared_ptr<Spell>> hudForcePowers(const std::set<SpellType> &known, const ISpells &spells, bool hostile) {
    std::vector<std::shared_ptr<Spell>> result;
    // These non-hostile K2 powers still need an opponent as their target.
    // Inspire Followers shares their category but affects the caster's party.
    static const std::set<std::string> kOpponentPowers {
        "FORCE_POWER_MIND_TRICK", "FORCE_POWER_BEAST_TRICK",
        "FORCE_POWER_BEAST_CONFUSION", "FORCE_POWER_CONFUSION",
        "FORCE_POWER_DROID_TRICK", "FORCE_POWER_DROID_CONFUSION"};
    for (SpellType type : known) {
        auto spell = spells.get(type);
        const bool targetsOpponent = spell &&
            (spell->hostile || kOpponentPowers.count(spell->label) != 0);
        if (spell && isHUDForcePower(*spell) && targetsOpponent == hostile) {
            result.push_back(std::move(spell));
        }
    }
    return result;
}

} // namespace game

} // namespace reone
