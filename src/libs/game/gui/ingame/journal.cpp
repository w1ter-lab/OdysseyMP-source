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

#include "reone/game/gui/ingame/journal.h"

#include "reone/game/game.h"
#include "reone/game/coopsession.h"
#include "reone/resource/parser/gff/gui.h"
#include "reone/resource/provider/gffs.h"
#include <cstdlib>
#include "reone/resource/strings.h"

#include <boost/algorithm/string.hpp>

using namespace reone::audio;

using namespace reone::graphics;
using namespace reone::gui;
using namespace reone::resource;

namespace reone {

namespace game {

void JournalMenu::onGUILoaded() {
    loadBackground(BackgroundType::Menu);
    bindControls();
    tintK2InGameFooter();
    tintK2InGameHeader();

    if (isTSL()) {
        fillK2SectionStrip(_controls.LBL_BAR1, _controls.LBL_BAR2);
        _controls.LB_ITEMS->setTintBorderFill(true);
        _controls.LBL_ITEM_DESCRIPTION->setTintBorderFill(true);
        useK2ShellTitle(_controls.LBL_TITLE);
        enableK2ButtonBodyFill(_controls.BTN_EXIT);
        enableK2ButtonBodyFill(_controls.BTN_MESSAGES);
        _controls.BTN_MESSAGES->setOnClick([this]() {
            _game.openInGameMenu(InGameMenuTab::Messages);
        });
        _controls.BTN_FILTER_PRIORITY->setOnClick([this]() {
            setFilter(Filter::Priority);
        });
        _controls.BTN_FILTER_PLANET->setOnClick([this]() {
            setFilter(Filter::Planet);
        });
        _controls.BTN_FILTER_NAME->setOnClick([this]() {
            setFilter(Filter::Name);
        });
        _controls.BTN_FILTER_TIME->setOnClick([this]() {
            setFilter(Filter::Time);
        });
        updateFilterControls();
    }
    _controls.BTN_EXIT->setOnClick([this]() {
        _game.openInGame();
    });
    // Active / completed quests (both layouts author BTN_SWAPTEXT).
    if (_controls.BTN_SWAPTEXT) {
        _controls.BTN_SWAPTEXT->setDisabled(false);
        _controls.BTN_SWAPTEXT->setOnClick([this]() {
            _showCompleted = !_showCompleted;
            refreshToggleTexts();
            refresh();
        });
    }

    if (!isTSL()) {
        // Quest items: no page yet (design note k1hud_parity_2).
        _controls.BTN_QUESTITEMS->setDisabled(true);
        _filter = Filter::Time;
        if (_controls.BTN_SORT) {
            _controls.BTN_SORT->setDisabled(false);
            _controls.BTN_SORT->setOnClick([this]() {
                _filter = nextK1Sort(_filter);
                refreshToggleTexts();
                refresh();
            });
        }
    }
    refreshToggleTexts();

    _controls.LB_ITEMS->setSelectionMode(ListBox::SelectionMode::OnClick);
    _controls.LB_ITEMS->setOnItemClick([this](const std::string &plotId) {
        _selectedPlot = plotId;
        refreshEntryText(plotId);
        refreshTrackButton();
    });
    if (!isTSL()) return;
    auto gff = _presentationResources.gffs.get(_resRef, resource::ResType::Gui);
    if (!gff) return;
    for (auto copy : resource::generated::parseGUI(*gff).CONTROLS) {
        if (copy.TAG != "BTN_EXIT") continue;
        copy.TAG = "BTN_TRACK_QUEST";
        copy.EXTENT.LEFT += copy.EXTENT.WIDTH + 12;
        copy.EXTENT.WIDTH += copy.EXTENT.WIDTH / 2;
        auto button = _gui->newControl(gui::ControlType::Button, copy.TAG);
        if (!button) return;
        button->load(copy);
        _track.reset(static_cast<Button *>(button.release()));
        _gui->addControlToFront(_track, gui::IGUI::ControlCoordinates::Authored);
        enableK2ButtonBodyFill(_track);
        _track->setVisible(false);
        _track->setOnClick([this]() {
            auto *coop = _game.coop();
            if (coop && coop->isHost() && !_showCompleted) {
                coop->toggleObjective(_selectedPlot);
                refresh();
            }
        });
        break;
    }
}

void JournalMenu::update(float dt) {
    GameGUI::update(dt);
    auto *coop = _game.coop();
    if (isTSL() && coop && coop->hasLobbyRules() && _journalRevision != coop->journalRevision()) refresh();
}

void JournalMenu::refreshTrackButton() {
    if (!_track) return;
    auto *coop = _game.coop();
    const bool show = coop && coop->hasLobbyRules() && !_showCompleted;
    _track->setVisible(show);
    if (!show) return;
    const auto *language = std::getenv("FORCEBOND_GAME_LANGUAGE");
    const bool ru = language && std::string_view(language) == "ru";
    const bool pinned = !_selectedPlot.empty() && coop->partyJournal().pinned == _selectedPlot;
    _track->setDisabled(!coop->isHost() || _selectedPlot.empty());
    _track->setTextMessage(!coop->isHost() ? (ru ? u8"Цель выбирает хост" : "Host selects the objective")
        : pinned ? (ru ? u8"Снять цель группы" : "Untrack party objective")
                 : (ru ? u8"Назначить целью группы" : "Track for party"));
}

JournalMenu::Filter JournalMenu::nextK1Sort(Filter filter) {
    switch (filter) {
    case Filter::Time:
        return Filter::Name;
    case Filter::Name:
        return Filter::Priority;
    case Filter::Priority:
        return Filter::Planet;
    default:
        return Filter::Time;
    }
}

std::vector<JournalMenu::Row> JournalMenu::arrange(std::vector<Row> rows, Filter filter, bool completed) {
    rows.erase(std::remove_if(rows.begin(), rows.end(), [completed](const Row &row) {
                   return row.completed != completed;
               }),
               rows.end());
    std::stable_sort(rows.begin(), rows.end(), [filter](const Row &a, const Row &b) {
        switch (filter) {
        case Filter::Name: {
            auto la = boost::to_lower_copy(a.name);
            auto lb = boost::to_lower_copy(b.name);
            if (la != lb) {
                return la < lb;
            }
            break;
        }
        case Filter::Priority:
            if (a.priority != b.priority) {
                return a.priority < b.priority;
            }
            break;
        case Filter::Planet:
            if (a.planetId != b.planetId) {
                return a.planetId < b.planetId;
            }
            break;
        default:
            break;
        }
        return a.received < b.received;
    });
    return rows;
}

void JournalMenu::refreshToggleTexts() {
    auto &strings = _services.resource.strings;
    if (_controls.BTN_SWAPTEXT && !isTSL()) {
        // K1: the button names the other page (32177 Completed, 32178 Active).
        _controls.BTN_SWAPTEXT->setTextMessage(strings.getText(_showCompleted ? 32178 : 32177));
        // The page title names the page shown.
        if (_controls.LBL_TITLE) {
            _controls.LBL_TITLE->setTextMessage(strings.getText(_showCompleted ? 32177 : 32178));
        }
    }
    if (_controls.BTN_SORT && !isTSL()) {
        int strRef = 32173; // by Order Received
        switch (_filter) {
        case Filter::Name:
            strRef = 32174;
            break;
        case Filter::Priority:
            strRef = 32175;
            break;
        case Filter::Planet:
            strRef = 32176;
            break;
        default:
            break;
        }
        _controls.BTN_SORT->setTextMessage(strings.getText(strRef));
    }
    if (isTSL() && _controls.BTN_SWAPTEXT) {
        updateK2FilterButton(_controls.BTN_SWAPTEXT, _showCompleted);
    }
}

void JournalMenu::refresh() {
    _controls.LB_ITEMS->clearItems();
    _controls.LB_ITEMS->clearSelection();
    _controls.LBL_ITEM_DESCRIPTION->clearItems();

    Journal &journal = _game.journal();
    std::vector<Row> rows;
    int received = 0;
    auto *coop = _game.coop();
    const bool shared = isTSL() && coop && coop->hasLobbyRules();
    _journalRevision = shared ? coop->journalRevision() : 0;
    const auto pinned = shared ? coop->partyJournal().pinned : std::string();
    auto add = [&](const auto &quest, bool completed) {
        Row row;
        row.plotId = quest.plotId;
        row.name = journal.getQuestName(quest.plotId);
        if (row.name.empty()) {
            row.name = quest.plotId;
        }
        if (const auto *category = journal.findCategory(quest.plotId)) {
            row.priority = category->priority;
            row.planetId = category->planetId;
        }
        row.received = received++;
        row.completed = completed;
        rows.push_back(std::move(row));
    };
    if (shared && coop->isClient()) {
        for (const auto &quest : coop->partyJournal().quests) add(quest, quest.completed);
    } else {
        for (const auto &quest : journal.quests()) add(quest, journal.isCompleted(quest.plotId));
    }
    const bool follow = _selectedPlot.empty() || (shared && coop->isClient() &&
        _selectedPlot == _lastPinned && !pinned.empty());
    const auto wanted = shared ? (follow ? pinned : _selectedPlot) : std::string();
    _lastPinned = pinned;
    _selectedPlot.clear();
    int index = 0;
    for (auto &row : arrange(std::move(rows), _filter, _showCompleted)) {
        ListBox::Item item;
        item.tag = row.plotId;
        item.text = row.plotId == pinned ? "[*] " + row.name : std::move(row.name);
        if (row.plotId == wanted) _selectedPlot = wanted;
        _controls.LB_ITEMS->addItem(std::move(item));
        if (row.plotId == wanted) _controls.LB_ITEMS->setSelectedItemIndex(index);
        ++index;
    }
    if (!_selectedPlot.empty()) refreshEntryText(_selectedPlot);
    refreshTrackButton();
}

void JournalMenu::refreshEntryText(const std::string &plotId) {
    _controls.LBL_ITEM_DESCRIPTION->clearItems();

    Journal &journal = _game.journal();
    int state = journal.getEntryState(plotId);
    auto *coop = _game.coop();
    if (isTSL() && coop && coop->isClient() && coop->hasLobbyRules()) {
        const auto &quests = coop->partyJournal().quests;
        auto it = std::find_if(quests.begin(), quests.end(), [&](const auto &q) { return q.plotId == plotId; });
        if (it == quests.end()) return;
        state = it->state;
    }
    std::string text(journal.getEntryText(plotId, state));
    if (!text.empty()) {
        _controls.LBL_ITEM_DESCRIPTION->addTextLinesAsItems(text);
    }
}

void JournalMenu::setFilter(Filter filter) {
    _filter = filter;
    updateFilterControls();
    refresh();
}

void JournalMenu::updateFilterControls() {
    updateK2FilterButton(_controls.BTN_FILTER_PRIORITY, _filter == Filter::Priority);
    updateK2FilterButton(_controls.BTN_FILTER_PLANET, _filter == Filter::Planet);
    updateK2FilterButton(_controls.BTN_FILTER_NAME, _filter == Filter::Name);
    updateK2FilterButton(_controls.BTN_FILTER_TIME, _filter == Filter::Time);
}

} // namespace game

} // namespace reone
