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

#pragma once

#include "../types.h"

namespace reone {

namespace script { class ScriptProgram; }

namespace game {

class ISpells;
class Spell;
class Creature;
class Game;

/** spells.2da usertype of a Force power. */
constexpr int kForcePowerUserType = 1;

/**
 * Whether a known spell is a Force power the HUD offers (design note k1hud_parity_2):
 * a usertype 1 row with a talent category. The conversation-only powers
 * (Affect Mind, Dominate) have no category and are never offered.
 */
bool isHUDForcePower(const Spell &spell);

/** Check the cost and explain a refusal locally before a HUD command is queued. */
bool checkForcePowerCost(Game &game, const Creature &caster, const Spell &spell);

/** Spell-only allied group; never changes campaign companion slots. */
std::vector<std::shared_ptr<Creature>> coopForceParty(Game &game, const Creature &caster);

/** Expand only verified retail K2 party-loop bounds, leaving the source immutable. */
std::shared_ptr<script::ScriptProgram> expandForcePartyProgram(
    const std::shared_ptr<script::ScriptProgram> &source, size_t partySize);

/**
 * The Force powers a creature knows that the HUD offers, in spells.2da row
 * order. hostile selects the target menu, including non-hostile mind tricks;
 * otherwise the quick bar's personal powers are returned.
 */
std::vector<std::shared_ptr<Spell>> hudForcePowers(const std::set<SpellType> &known, const ISpells &spells, bool hostile);

} // namespace game

} // namespace reone
