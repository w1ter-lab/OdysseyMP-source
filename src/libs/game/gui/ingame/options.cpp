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

#include "reone/game/gui/ingame/options.h"

#include <cstdlib>

#include "reone/game/game.h"
#include "reone/game/coopsession.h"
#include "reone/resource/di/services.h"
#include "reone/resource/provider/fonts.h"
#include "reone/gui/control/button.h"
#include "reone/resource/parser/gff/gui.h"
#include "reone/resource/provider/gffs.h"
#include "reone/system/logutil.h"

using namespace reone::audio;
using namespace reone::graphics;
using namespace reone::gui;
using namespace reone::resource;

namespace reone {

namespace game {

static constexpr int kAuthoredPanelWidth = 640;

void OptionsMenu::onGUILoaded() {
    loadBackground(BackgroundType::Menu);
    bindControls();

    if (isTSL()) {
        fillK2SectionStrip(_controls.LBL_BAR1, _controls.LBL_BAR2);
        _controls.LB_DESC->setTintBorderFill(true);
        useK2ShellTitle(_controls.LBL_TITLE);
        for (auto &button : {
                 _controls.BTN_SAVEGAME,
                 _controls.BTN_LOADGAME,
                 _controls.BTN_GAMEPLAY,
                 _controls.BTN_FEEDBACK,
                 _controls.BTN_AUTOPAUSE,
                 _controls.BTN_GRAPHICS,
                 _controls.BTN_SOUND,
                 _controls.BTN_QUIT,
                 _controls.BTN_EXIT}) {
            enableK2ButtonBodyFill(button);
        }
    }
    _controls.BTN_LOADGAME->setOnClick([this]() {
        _game.openSaveLoad(SaveLoadMode::LoadFromInGame);
    });
    _controls.BTN_SAVEGAME->setOnClick([this]() {
        _game.openSaveLoad(SaveLoadMode::Save);
    });
    _controls.BTN_EXIT->setOnClick([this]() {
        _game.openInGame();
    });
    _controls.BTN_QUIT->setTextMessage("Return to Main Menu");
    _controls.BTN_QUIT->setOnClick([this]() {
        // Guests and event hosts already retire their world on disconnect.
        // Ordinary hosts and solo players still have a world to retire.
        _game.endCoopSession();
        if (_game.currentScreen() != Game::Screen::MainMenu) _game.openMainMenu();
    });
    addCoopButton();
    const auto *language = std::getenv("FORCEBOND_GAME_LANGUAGE");
    if (isTSL() && language && std::string_view(language) == "ru") {
        if (auto font = _services.resource.fonts.get("fb_cyrillic")) {
            for (const auto &[control, caption] : {
                std::pair {_controls.BTN_SAVEGAME, u8"\u0421\u043e\u0445\u0440\u0430\u043d\u0438\u0442\u044c \u0438\u0433\u0440\u0443"},
                std::pair {_controls.BTN_LOADGAME, u8"\u0417\u0430\u0433\u0440\u0443\u0437\u0438\u0442\u044c \u0438\u0433\u0440\u0443"},
                std::pair {_controls.BTN_GAMEPLAY, u8"\u0418\u0433\u0440\u043e\u0432\u043e\u0439 \u043f\u0440\u043e\u0446\u0435\u0441\u0441"},
                std::pair {_controls.BTN_FEEDBACK, u8"\u0421\u043e\u043e\u0431\u0449\u0435\u043d\u0438\u044f"},
                std::pair {_controls.BTN_AUTOPAUSE, u8"\u0410\u0432\u0442\u043e\u043f\u0430\u0443\u0437\u0430"},
                std::pair {_controls.BTN_GRAPHICS, u8"\u0413\u0440\u0430\u0444\u0438\u043a\u0430"},
                std::pair {_controls.BTN_SOUND, u8"\u0417\u0432\u0443\u043a"},
                std::pair {_controls.BTN_QUIT, u8"\u0412 \u0433\u043b\u0430\u0432\u043d\u043e\u0435 \u043c\u0435\u043d\u044e"},
                std::pair {_controls.BTN_EXIT, u8"\u0417\u0430\u043a\u0440\u044b\u0442\u044c"},
                std::pair {_coopButton, u8"\u041a\u043e\u043e\u043f\u0435\u0440\u0430\u0442\u0438\u0432"}}) {
                if (control) {
                    control->setTextFont(font);
                    control->setTextMessage(caption);
                }
            }
            if (_controls.LBL_TITLE) {
                _controls.LBL_TITLE->setTextFont(font);
                _controls.LBL_TITLE->setTextMessage(u8"\u041d\u0430\u0441\u0442\u0440\u043e\u0439\u043a\u0438");
            }
        }
    }

    // The option pages open over this one; their Close comes back here.
    struct Page {
        std::shared_ptr<gui::Button> button;
        std::string panel;
    };
    const Page pages[] {
        {_controls.BTN_GAMEPLAY, guiResRef("optgameplay")},
        {_controls.BTN_FEEDBACK, guiResRef("optfeedback")},
        {_controls.BTN_AUTOPAUSE, guiResRef("optautopause")},
        {_controls.BTN_GRAPHICS, guiResRef("optgraphics")},
        {_controls.BTN_SOUND, guiResRef("optsound")}};
    for (const auto &page : pages) {
        if (!page.button) {
            continue;
        }
        std::string panel = page.panel;
        page.button->setOnClick([this, panel]() {
            _panels.open(panel);
        });
    }
}

void OptionsMenu::addCoopButton() {
    // Co-op (co-op design notes, "Menus"): one more button in the column, a copy
    // of the last authored one a row further down (K1 and K2 layouts both
    // leave that row empty).
    if (auto existing = findControl<Button>("BTN_COOP")) {
        _coopButton = existing;
    } else {
        auto gff = _presentationResources.gffs.get(_resRef, resource::ResType::Gui);
        if (!gff) {
            return;
        }
        auto parsed = resource::generated::parseGUI(*gff);
        auto byTag = [&](const char *tag) {
            return std::find_if(parsed.CONTROLS.begin(), parsed.CONTROLS.end(), [tag](const auto &c) { return c.TAG == tag; });
        };
        auto last = byTag("BTN_QUIT");
        auto above = byTag("BTN_SOUND");
        if (last == parsed.CONTROLS.end() || above == parsed.CONTROLS.end()) {
            return;
        }
        auto copy = *last;
        copy.TAG = "BTN_COOP";
        copy.EXTENT.TOP = last->EXTENT.TOP + (last->EXTENT.TOP - above->EXTENT.TOP);
        auto close = byTag("BTN_EXIT");
        if (!isTSL() && close != parsed.CONTROLS.end()) {
            // K1's bottom bar holds one slot per side of the curve: mirror
            // Close across the panel's centre line, same size and row.
            copy = *close;
            copy.TAG = "BTN_COOP";
            copy.EXTENT.LEFT = kAuthoredPanelWidth - (close->EXTENT.LEFT + close->EXTENT.WIDTH);
        }
        auto control = _gui->newControl(gui::ControlType::Button, copy.TAG);
        if (!control) {
            return;
        }
        control->load(copy);
        _coopButton = std::shared_ptr<Button>(static_cast<Button *>(control.release()));
        _gui->addControlToFront(_coopButton, gui::IGUI::ControlCoordinates::Authored);
        if (isTSL()) {
            enableK2ButtonBodyFill(_coopButton);
        }
        if (!isTSL() && _controls.BTN_EXIT) {
            // Same frame, fill and hover art as the Close button beside it.
            // Close's dark slot is painted into the panel art; the slot at
            // Co-op's place has none, so give the button its own fill in
            // near-black.
            _coopButton->setTintBorderFill(false);
            auto border = _controls.BTN_EXIT->borderOrNull() ? _controls.BTN_EXIT->border() : Control::Border();
            _coopButton->setBorder(std::move(border));
            _coopButton->setBorderFill("blackfill");
            if (_controls.BTN_EXIT->hilightOrNull()) {
                _coopButton->setHilight(_controls.BTN_EXIT->hilight());
            }
        }
    }
    _coopButton->setTextMessage("Join Co-op");
    _coopButton->setBorderColorOverride({0.18f, 0.72f, 0.64f});
    _coopButton->setTextColor({0.52f, 0.91f, 0.84f});
    _coopButton->setOnClick([this]() {
        openCoop();
    });
}

void OptionsMenu::openCoop() {
    if (!_coop) {
        auto menu = std::make_unique<CoopMenu>(_game, _services, CoopMenu::Place::InGame);
        try {
            menu->init();
        } catch (const std::exception &e) {
            warn(std::string("Co-op page did not load: ") + e.what());
            return;
        }
        _coop = std::move(menu);
    }
    _coop->open();
}

void OptionsMenu::closeCoop() {
    if (_coop) {
        _coop->close();
    }
}

bool OptionsMenu::handle(const input::Event &event) {
    if (_coop && _coop->isOpen()) {
        return _coop->handle(event);
    }
    if (_panels.isOpen()) {
        _panels.handle(event);
        return true;
    }
    if (isTSL() && _badges.handle(_game, event, this)) return true;
    return GameGUI::handle(event);
}

void OptionsMenu::update(float dt) {
    if (_coop && _coop->isOpen()) {
        _coop->update(dt);
        return;
    }
    if (_panels.isOpen()) {
        _panels.update(dt);
        return;
    }
    if (_coopButton) {
        const auto *session = _game.coop();
        const auto *language = std::getenv("FORCEBOND_GAME_LANGUAGE");
        const bool russian = isTSL() && language && std::string_view(language) == "ru";
        std::string caption = russian ? u8"Войти в кооп" : "Join Co-op";
        if (session && session->isHost()) {
            caption = russian ? u8"Лобби" : "Manage Lobby";
            caption += " " + std::to_string(1 + session->players().size()) +
                       ("/"+std::to_string(session->lobbyCapacity()));
        } else if (session && session->isClient()) {
            caption = russian ? u8"Кооп-сессия" : "Co-op Session";
        }
        if (_coopButton->text().text != caption) {
            _coopButton->setTextMessage(caption);
        }
    }
    GameGUI::update(dt);
}

void OptionsMenu::render() {
    if (_coop && _coop->isOpen()) {
        _coop->render();
        return;
    }
    if (_panels.isOpen()) {
        _panels.render();
        return;
    }
    GameGUI::render();
    if (isTSL()) _badges.render(_game, _services, this);
}

} // namespace game

} // namespace reone
