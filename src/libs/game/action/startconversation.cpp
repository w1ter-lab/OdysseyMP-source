/*
 * Copyright (c) 2020-2023 The reone project contributors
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

#include "reone/game/action/startconversation.h"

#include "commonactions.h"
#include <boost/algorithm/string/predicate.hpp>
#include "reone/game/object/module.h"
#include "reone/game/object/placeable.h"

#include "reone/system/logutil.h"

#include "reone/game/di/services.h"
#include "reone/game/game.h"
#include "reone/game/conversationleader.h"
#include "reone/game/party.h"
#include "reone/game/savedruntime.h"

namespace reone {

namespace game {

static constexpr float kMaxConversationDistance = 4.0f;

void StartConversationAction::admit() {
    if (_admitted) {
        return;
    }
    // A final reply can enqueue the next scene before the current dialog
    // releases its ticket (101PER's Kreia handoff does this). Admission at
    // enqueue time must not permanently discard that future action. If it
    // actually executes while dialog is active, execute() still drops it.
    if (_game.isConversationActive()) return;
    _admitted = true;
    _fadeDialog = _game.globalFade().admitDialog(/*replace=*/false, _playerOrder);
    if (!_fadeDialog) {
        complete();
    }
}

void StartConversationAction::cancel(std::shared_ptr<Action> self, Object &actor) {
    _game.globalFade().finishDialog(_fadeDialog);
    _fadeDialog.reset();
}

void StartConversationAction::execute(std::shared_ptr<Action> self, Object &actor, float dt) {
    // Direct executors and restored queues use the same admission path.
    admit();
    if (!_game.globalFade().isCurrentDialog(_fadeDialog)) {
        complete();
        return;
    }
    // A queued ActionStartConversation that comes up while a dialogue is
    // already running is discarded, not honored and not deferred.
    //
    // Scripts queue a conversation on a creature as a recovery measure, to be
    // taken only once whatever is on screen has finished - K2 103PER reply
    // scripts do this, and reaching one mid-scene must not restart the scene.
    // Honoring the action would replace the running conversation, which also
    // robs it of its EndConversation script and of the globals that script
    // latches, so the replacement can pick the same opening entry and loop
    // forever. Deferring it until the conversation ends is equally wrong: the
    // recovery call would then fire the moment the dialogue it was guarding
    // against completed, and the speaker would immediately re-greet the player.
    //
    // Dropping it matches retail, where the action fails outright while the
    // engine is in dialogue mode.
    if (_game.isConversationActive()) {
        debug("Discarding StartConversation, a conversation is already active",
              LogChannel::Conversation);
        cancel(self, actor);
        complete();
        return;
    }

    auto actorPtr = _game.getObjectById(actor.id());

    // A creature walks up to its conversation partner before talking. If the
    // target object is invalid - a script can pass an object that was never
    // created (e.g. GetObjectByTag on a tag with no instance) or one that has
    // been destroyed - there is nobody to approach, so the action is dropped
    // rather than starting a partnerless dialog. This mirrors retail/KotOR.js,
    // where the creature path requires a valid target (it navigates to and
    // references the target) and the action otherwise fails. It also prevents a
    // null dereference below and stops an NPC told to converse with a missing
    // placeholder from starting a stray dialog.
    if (auto creatureActor = dyn_cast<Creature>(actorPtr)) {
        if (!_objectToConverse) {
            cancel(self, actor);
            complete();
            return;
        }
        const auto &destination = _objectToConverse->position();
        // Grenn addresses the prisoner through the Telos cell barrier.
        // The player cannot walk through it to reach the usual talking range.
        // After Rem dies the script can initiate the conversation from
        // either side while Grenn is still outside the detention room.
        const bool grenn = _game.isTSL() &&
            (_objectToConverse->tag() == "202_gren" || actor.tag() == "202_gren");
        float talkRange = grenn ? (_playerOrder ? 7.0f : 15.0f) : kMaxConversationDistance;
        // tr_vula_talk takes over click-to-talk at the reception desk. Vula
        // cannot reach normal speaking distance from behind the counter.
        // Only her scripted greeting may speak across it.
        if (!_playerOrder && _game.isTSL() && actor.tag() == "vula" &&
            _game.module() && _game.module()->name() == "208tel") {
            talkRange = 6.5f;
        }
        const bool run = !_playerOrder || !isa<Placeable>(*_objectToConverse) ||
            shouldRunToInteraction(*creatureActor, destination, kMaxConversationDistance);
        // a_attspch1..6 address the PC from an off-map radio stand-in.
        // Walking to the PC fails after the trigger has latched its local.
        const bool mineComlink = !_playerOrder && actor.tag() == "atton" &&
            boost::iequals(_dialogResRef, "102atton") && _game.isTSL() &&
            _game.module() && _game.module()->name() == "102per" &&
            _objectToConverse == _game.party().player();
        bool reached =
            _ignoreStartRange || mineComlink ||
            (talkRange > kMaxConversationDistance &&
             glm::distance(creatureActor->position(), destination) <= talkRange) ||
            creatureActor->navigateTo(destination, run, talkRange, dt);

        if (isCancelled()) {
            // A trigger the walk crossed cleared this action (ClearAllActions
            // from its OnEnter): the conversation does not start.
            return;
        }
        if (!reached) {
            if (creatureActor->navigationFailed()) {
                // The speaker cannot be reached: drop the request, as for a
                // missing one.
                cancel(self, actor);
                complete();
            }
            return;
        }
    }

    // Dialog owner selection - i.e. which participant's Conversation/DLG plays:
    //
    //  - Explicit DialogResRef: the named dialog is caller-owned (PR #150).
    //
    //  - Blank DialogResRef: a party member is always the listener, never the
    //    dialog owner, so the OTHER participant owns the conversation:
    //      * the target owns it when the target is not a party member and has
    //        its own Conversation. This covers the player clicking an NPC or a
    //        placeable, and a script pointing the caller at an invisible dialog
    //        anchor whose Conversation is the scene's dialogue (an NPC told to
    //        converse with such a placeable).
    //      * otherwise the caller owns it when the caller has a Conversation.
    //        This is the common NPC-starts-dialogue-with-the-PC shape, where the
    //        target is the party member.
    //      * only cinematic requests can fall back to a party listener's
    //        personal dialogue. A blank computer request (e.g. a_compdlg on
    //        a locked door) must not start a conversation with the solo lead.
    //
    // Keyed only on party membership and Conversation presence, so it is generic
    // (it does not depend on whether the PC/leader happens to have a
    // Conversation field of its own).
    std::shared_ptr<Object> dialogOwner;
    if (!_dialogResRef.empty()) {
        dialogOwner = actorPtr;
        // Cutaways queued on the PC still run scripts as their original speaker.
        if (!_playerOrder && _objectToConverse && _game.module() &&
            ((_dialogResRef == "851dem" && _objectToConverse->tag() == "zuka" && _game.module()->name() == "851nih") ||
             (_dialogResRef == "506kreia" && _objectToConverse->tag() == "kreia" && _game.module()->name() == "506ond") ||
             ((_dialogResRef == "atrend2" || _dialogResRef == "atrruncs") &&
              _objectToConverse->tag() == "atris" && _game.module()->name() == "262tel"))) {
            dialogOwner = _objectToConverse;
        }
    } else {
        bool targetHasConversation =
            _objectToConverse && !_objectToConverse->conversation().empty();
        bool targetIsPartyMember =
            _objectToConverse && _game.party().isMember(*_objectToConverse);
        bool callerHasConversation = actorPtr && !actorPtr->conversation().empty();

        if (targetHasConversation && !targetIsPartyMember) {
            dialogOwner = _objectToConverse;
        } else if (callerHasConversation) {
            dialogOwner = actorPtr;
        } else if (targetHasConversation && _conversationType != resource::ConversationType::Computer) {
            // In the tomb a_mira_talk sends an empty request from the silent
            // fake_mira anchor to the squad leader. Mira cannot have her
            // personal Ebon Hawk conversation with herself. Preserve named
            // scenes and any replacement dialog supplied on the anchor.
            if (targetIsPartyMember && actor.tag() == "fake_mira" &&
                _objectToConverse->tag() == "mira" && _game.module() &&
                _game.module()->name() == "411dxn") {
                cancel(self, actor);
                complete();
                return;
            }
            dialogOwner = _objectToConverse;
        }
    }

    // If no valid owner can be resolved there is no dialogue to start (e.g. an
    // invalid target combined with an empty resref). Complete the action so it
    // does not block the queue, but do not dereference a null owner -
    // Area::startDialog reads owner->conversation() for an empty resref.
    if (!dialogOwner) {
        cancel(self, actor);
        complete();
        return;
    }

    bool handedOver = handConversationToPlayer(_game, actorPtr, dialogOwner == actorPtr ? _objectToConverse : dialogOwner);
    // The listener stops what it was doing when the conversation starts, as
    // in retail: K2 exposes this as ActionStartConversation's
    // bDontClearAllActions (default FALSE: ClearAllActions is called); K1 has
    // no such flag and always clears. Without it a walk the PC queued just
    // before the start carries it on through the conversation - in tar_m04aa
    // into tar04_killsith, whose OnEnter destroys the Sith patrol while
    // tar04_sithpatrol is paused at E0, aborting it. Done before the start, so
    // actions the first entry's script gives the listener survive.
    // Only the listener of a conversation its caller owns (an NPC talking to
    // the PC) is cleared here; when the target owns the dialog (the PC clicked
    // it) its queue is left alone, which is the behaviour this engine had.
    if (!_dontClearAllActions && _objectToConverse && _objectToConverse.get() != &actor &&
        dialogOwner != _objectToConverse) {
        if (!_objectToConverse->actions().empty()) {
            debug("StartConversation: clearing " + std::to_string(_objectToConverse->actions().size()) +
                      " queued action(s) of listener " + _objectToConverse->tag() + " (front type " +
                      std::to_string(static_cast<int>(_objectToConverse->actions().front()->type())) + ")",
                  LogChannel::Conversation);
        }
        _objectToConverse->clearAllActions();
    }
    // Visquis queues the survivor's cutscene as he dies. His body decays
    // mid-dialogue and cannot reliably queue a_start_kreend afterwards.
    // Let the surviving actor own the scene and its delayed continuation.
    if (_game.isTSL() && actor.tag() == "visquis" && _objectToConverse &&
        ((_dialogResRef == "miraend" && _objectToConverse->tag() == "mira") ||
         (_dialogResRef == "hanend" && _objectToConverse->tag() == "hanharr"))) {
        dialogOwner = _objectToConverse;
    }
    _game.startDialog(dialogOwner, _dialogResRef.empty() ? dialogOwner->conversation() : _dialogResRef,
                      _fadeDialog);
    if (handedOver && !_game.isConversationActive()) {
        // The conversation did not start: the companion keeps control.
        switchBackAfterConversation(_game);
    }
    _fadeDialog.reset(); // successful startup is now owned by Conversation
    complete();
}

std::optional<SavedActionRecord> StartConversationAction::saveFacingState() const {
    bool ignoredNamesAreEmpty = std::all_of(
        _namesToIgnore.begin(), _namesToIgnore.end(),
        [](const std::string &name) { return name.empty(); });
    if (!_objectToConverse || _dialogResRef.size() > 16 ||
        _conversationType != resource::ConversationType::Cinematic ||
        _ignoreStartRange || !ignoredNamesAreEmpty || _useLeader ||
        _barkX != -1 || _barkY != -1 || _dontClearAllActions) {
        return std::nullopt;
    }

    SavedActionRecord result =
        originalSavedAction().value_or(SavedActionRecord {});
    result.actionId = 24;
    result.declaredParameterCount = 3;
    result.parameters = {
        SavedActionParameter {
            static_cast<uint32_t>(SavedActionParameterType::Object),
            SavedObjectReference::fromRuntimeId(_objectToConverse->id())},
        SavedActionParameter {
            static_cast<uint32_t>(SavedActionParameterType::String),
            _dialogResRef},
        SavedActionParameter {
            static_cast<uint32_t>(SavedActionParameterType::Integer),
            static_cast<int32_t>(_privateConversation ? 1 : 0)},
    };
    return result;
}

} // namespace game

} // namespace reone
