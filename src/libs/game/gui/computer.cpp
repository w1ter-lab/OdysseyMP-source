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

#include "reone/game/gui/computer.h"

#include <cstdlib>

#include "reone/resource/provider/fonts.h"

#include "reone/game/game.h"
#include "reone/game/coopsession.h"
#include "reone/graphics/context.h"

#include <boost/algorithm/string.hpp>

#include "reone/game/di/services.h"
#include "reone/game/object/creature.h"
#include "reone/game/object/item.h"
#include "reone/game/party.h"

using namespace reone::audio;

using namespace reone::graphics;
using namespace reone::gui;
using namespace reone::resource;

namespace reone {

namespace game {

static void setVisible(const std::shared_ptr<Label> &control, bool visible) {
    if (control) {
        control->setVisible(visible);
    }
}

void ComputerGUI::init() {
    Conversation::init();
    _cameraGUI.init();
}

bool ComputerGUI::handle(const input::Event &event) {
    if (auto *coop = _game.coop(); coop && coop->isHost() && coop->pcSpeaker()) return true;
    if (_presentation == Presentation::Camera) {
        return _cameraGUI.handle(event);
    }
    return Conversation::handle(event);
}

void ComputerGUI::update(float dt) {
    Conversation::update(dt);
    // Scripts on the running entry spend spikes and parts; show it at once.
    refreshCounts();
    if (_presentation == Presentation::Camera) {
        _cameraGUI.update(dt);
    }
}

void ComputerGUI::render() {
    if (_presentation == Presentation::Camera) {
        _cameraGUI.render();
    } else {
        _services.graphics.context.withDepthTestMode(graphics::DepthTestMode::None, [&]() {
            _services.graphics.context.withDepthMask(false, [&]() { Conversation::render(); });
        });
    }
}

void ComputerGUI::onStart() {
    _presentation = Presentation::Normal;
    const auto *language = std::getenv("FORCEBOND_GAME_LANGUAGE");
    if (!language || std::string_view(language) != "ru") {
        return;
    }
    auto font = _services.resource.fonts.get("fb_cyrillic");
    if (!font) {
        return;
    }
    const auto caption = [&font](const auto &label, const char *text) {
        if (label) {
            label->setTextFont(font);
            label->setTextMessage(text);
        }
    };
    caption(_controls.LBL_COMP_SKILL, u8"\u041a\u043e\u043c\u043f\u044c\u044e\u0442\u0435\u0440\u044b");
    caption(_controls.LBL_REP_SKILL, u8"\u0420\u0435\u043c\u043e\u043d\u0442");
    caption(_controls.LBL_COMP_SPIKES, u8"\u0412\u0437\u043b\u043e\u043c\u0449\u0438\u043a\u0438");
    caption(_controls.LBL_REP_UNITS, u8"\u0414\u0435\u0442\u0430\u043b\u0438");
}

void ComputerGUI::onFinish() {
    _presentation = Presentation::Normal;
}

static void setText(const std::shared_ptr<Label> &control, const std::string &text) {
    if (control) {
        control->setTextMessage(text);
    }
}

void ComputerGUI::refreshCounts() {
    auto &party = _game.party();
    auto *coop = _game.coop();
    auto operatorCreature = _game.computerOperator();
    if (!operatorCreature) operatorCreature = party.player();

    // Retail terminal scripts check the speaker's training and look up
    // consumables through GetFirstPC and GetItemPossessedBy.
    int spikes = 0;
    int parts = 0;
    auto inventoryActor = coop && coop->isClient() && !coop->freeMode()
        ? party.actualPlayer()
        : operatorCreature;
    if (auto owner = party.sharedInventoryReceiver(inventoryActor)) {
        if (_game.isTSL()) {
            auto usableStackSize = [&](const char *tag) {
                auto item = owner->getItemByTag(tag);
                if (!item && inventoryActor != owner) {
                    item = inventoryActor->getItemByTag(tag);
                }
                return item ? item->stackSize() : 0;
            };
            spikes = usableStackSize("k_computer_spike");
            parts = usableStackSize("k_repair_part");
        } else {
            for (const auto &item : owner->items()) {
                if (boost::iequals(item->tag(), "k_computer_spike")) {
                    spikes += item->stackSize();
                } else if (boost::iequals(item->tag(), "k_repair_part")) {
                    parts += item->stackSize();
                }
            }
        }
    }
    setText(_controls.LBL_COMP_SPIKES_VAL, std::to_string(spikes));
    setText(_controls.LBL_REP_UNITS_VAL, std::to_string(parts));

    auto skillText = [&](SkillType skill) -> std::string {
        if (!operatorCreature) {
            return {};
        }
        return std::to_string(operatorCreature->getSkillValue(skill));
    };
    setText(_controls.LBL_COMP_SKILL_VAL, skillText(SkillType::ComputerUse));
    setText(_controls.LBL_REP_SKILL_VAL, skillText(SkillType::Repair));
}

void ComputerGUI::onLoadEntry() {
    refreshCounts();
    int cameraId = 0;
    _presentation = getCamera(cameraId) == CameraType::Static ? Presentation::Camera : Presentation::Normal;
    if (_presentation == Presentation::Camera) {
        _cameraGUI.clearSelection();
    }
}

void ComputerGUI::onEntryEnded() {
    _presentation = Presentation::Normal;
}

void ComputerGUI::returnFromCamera() {
    if (_presentation == Presentation::Camera) {
        endCurrentEntry();
    }
}

void ComputerGUI::preload(IGUI &gui) {
    GameGUI::preload(gui);
}

void ComputerGUI::onGUILoaded() {
    bindControls();
    configureMessage();
    configureReplies();
    hideK1StaticBands();
}

void ComputerGUI::configureMessage() {
    _controls.LB_MESSAGE->setProtoMatchContent(true);
    _controls.LB_MESSAGE->protoItem().setHilightColor(_hilightColor);
    _controls.LB_MESSAGE->protoItem().setTextColor(_baseColor);
}

void ComputerGUI::configureReplies() {
    _controls.LB_REPLIES->setProtoMatchContent(true);
    _controls.LB_REPLIES->protoItem().setHilightColor(_hilightColor);
    _controls.LB_REPLIES->protoItem().setTextColor(_baseColor);
    _controls.LB_REPLIES->setOnItemClick([this](auto &item) {
        int replyIdx = stoi(item);
        pickReply(replyIdx);
    });
}

void ComputerGUI::hideK1StaticBands() {
    if (_game.isTSL()) {
        return;
    }

    // K1 computer.gui ships static band overlays that duplicate the terminal background in reone.
    setVisible(_controls.LBL_STATIC1, false);
    setVisible(_controls.LBL_STATIC2, false);
    setVisible(_controls.LBL_STATIC3, false);
    setVisible(_controls.LBL_STATIC4, false);
}

void ComputerGUI::setMessage(std::string message) {
    ListBox::Item item;
    item.text = std::move(message);

    _controls.LB_MESSAGE->clearItems();
    _controls.LB_MESSAGE->addItem(std::move(item));
}

void ComputerGUI::setReplyLines(std::vector<std::string> lines) {
    _controls.LB_REPLIES->clearItems();

    for (size_t i = 0; i < lines.size(); ++i) {
        ListBox::Item item;
        item.tag = std::to_string(i);
        item.text = lines[i];
        _controls.LB_REPLIES->addItem(std::move(item));
    }
}

} // namespace game

} // namespace reone
