/* Copyright (c) 2026 The reone project contributors */

#include "reone/game/gui/coopmenu.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include "coopstyle.h"
#include "reone/resource/di/services.h"
#include "reone/resource/provider/fonts.h"

#include "reone/game/coopprompts.h"
#include "reone/game/coopsession.h"
#include "reone/game/game.h"
#include "reone/game/object/creature.h"
#include "reone/game/savegame.h"
#include "reone/gui/control/button.h"
#include "reone/gui/control/label.h"
#include "reone/gui/control/listbox.h"
#include "reone/gui/gui.h"
#include "reone/gui/guis.h"
#include "reone/net/joincode.h"
#include "reone/net/steamtransport.h"
#include "reone/resource/exception/notfound.h"
#include "reone/system/clipboard.h"
#include "reone/system/logutil.h"

using namespace reone::gui;

namespace reone {

namespace game {

using namespace coopstyle;

namespace {

bool russianCoop() {
    const auto *language = std::getenv("FORCEBOND_GAME_LANGUAGE");
    return language && std::string_view(language) == "ru";
}

void setCoopCaption(Control &control, resource::ResourceServices &resources, const std::string &text) {
    static const std::pair<std::string_view, const char *> captions[] = {
        {"Join by IP:port", u8"Подключиться по IP"},
        {"Join a game", u8"Подключиться к игре"},
        {"Type or paste the join code:", u8"Введите код подключения"},
        {"Type or paste the host's IP:port:", u8"Введите IP-адрес и порт хоста"},
        {"Co-op", u8"\u041a\u043e\u043e\u043f\u0435\u0440\u0430\u0442\u0438\u0432"},
        {"Join Co-op", u8"\u0412\u043e\u0439\u0442\u0438 \u0432 \u043a\u043e\u043e\u043f"},
        {"Manage Lobby", u8"\u041b\u043e\u0431\u0431\u0438"},
        {"Co-op Session", u8"\u041a\u043e\u043e\u043f-\u0441\u0435\u0441\u0441\u0438\u044f"},
        {"Invite Friends", u8"\u041f\u0440\u0438\u0433\u043b\u0430\u0441\u0438\u0442\u044c \u0434\u0440\u0443\u0437\u0435\u0439"},
        {"Connect", u8"\u041f\u043e\u0434\u043a\u043b\u044e\u0447\u0438\u0442\u044c\u0441\u044f"},
        {"Back", u8"\u041d\u0430\u0437\u0430\u0434"},
        {"Close", u8"\u0417\u0430\u043a\u0440\u044b\u0442\u044c"},
        {"Cancel", u8"\u041e\u0442\u043c\u0435\u043d\u0430"},
        {"Join a friend", u8"\u041f\u0440\u0438\u0441\u043e\u0435\u0434\u0438\u043d\u0438\u0442\u044c\u0441\u044f \u043a \u0434\u0440\u0443\u0433\u0443"},
        {"Invite Steam friends", u8"\u041f\u0440\u0438\u0433\u043b\u0430\u0441\u0438\u0442\u044c \u0434\u0440\u0443\u0437\u0435\u0439 \u0438\u0437 Steam"},
        {"Save Checkpoint", u8"\u0421\u043e\u0445\u0440\u0430\u043d\u0438\u0442\u044c \u043a\u043e\u043d\u0442\u0440\u043e\u043b\u044c\u043d\u0443\u044e \u0442\u043e\u0447\u043a\u0443"},
        {"End session", u8"\u0417\u0430\u0432\u0435\u0440\u0448\u0438\u0442\u044c \u0441\u0435\u0441\u0441\u0438\u044e"},
        {"Exit Midnight Signal", u8"\u0412\u044b\u0439\u0442\u0438 \u0438\u0437 \u043c\u0438\u0441\u0441\u0438\u0438"},
        {"Leave session", u8"\u041f\u043e\u043a\u0438\u043d\u0443\u0442\u044c \u0441\u0435\u0441\u0441\u0438\u044e"},
        {"Host this game", u8"\u041e\u0442\u043a\u0440\u044b\u0442\u044c \u0438\u0433\u0440\u0443 \u0434\u043b\u044f \u0434\u0440\u0443\u0437\u0435\u0439"},
        {"New Game", u8"\u041d\u043e\u0432\u0430\u044f \u0438\u0433\u0440\u0430"},
        {"Load Game", u8"\u0417\u0430\u0433\u0440\u0443\u0437\u0438\u0442\u044c \u0438\u0433\u0440\u0443"},
        {"Copy code", u8"\u041a\u043e\u043f\u0438\u0440\u043e\u0432\u0430\u0442\u044c \u043a\u043e\u0434"},
        {"New code", u8"\u041d\u043e\u0432\u044b\u0439 \u043a\u043e\u0434"},
        {"Stop hosting", u8"\u0417\u0430\u043a\u0440\u044b\u0442\u044c \u0441\u0435\u0441\u0441\u0438\u044e"},
        {"Leave the game", u8"\u041f\u043e\u043a\u0438\u043d\u0443\u0442\u044c \u0438\u0433\u0440\u0443"},
        {"Name tags: On", u8"\u0418\u043c\u0435\u043d\u0430 \u0438\u0433\u0440\u043e\u043a\u043e\u0432: \u0432\u043a\u043b."},
        {"Name tags: Off", u8"\u0418\u043c\u0435\u043d\u0430 \u0438\u0433\u0440\u043e\u043a\u043e\u0432: \u0432\u044b\u043a\u043b."},
    };
    if (russianCoop()) {
        for (const auto &[original, translated] : captions) {
            if (original == text) {
                if (auto font = resources.fonts.get("fb_cyrillic")) {
                    control.setTextFont(std::move(font));
                    control.setTextMessage(translated);
                    return;
                }
                break;
            }
        }
    }
    control.setTextMessage(text);
}

// Typed or pasted: a code (letters, digits, one dash) or ip:port.
constexpr size_t kMaxEntry = 24;

std::string sanitizeEntry(std::string_view text) {
    std::string out;
    for (char c : text) {
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == ':' || c == '.') {
            out.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
        }
        if (out.size() >= kMaxEntry) {
            break;
        }
    }
    return out;
}

} // namespace

CoopMenu::CoopMenu(Game &game, ServicesView &services, Place place) :
    GameGUI(game, services),
    _place(place) {
    _resRef = guiResRef("optionsmain");
}

void CoopMenu::init() {
    // A private copy: the Options screen shares the cached optionsmain, and
    // this screen relabels and rewires its buttons.
    _gui = _presentation.guis.getPrivateCopy(_resRef, [this](IGUI &gui) { preload(gui); });
    if (!_gui) {
        throw resource::ResourceNotFoundException("GUI not found: " + _resRef);
    }
    _gui->setEventListener(*this);
    onGUILoaded();
}

void CoopMenu::preload(IGUI &gui) {
    GameGUI::preload(gui);
}

void CoopMenu::onGUILoaded() {
    loadBackground(BackgroundType::Menu);
    _gui->setTextScale(_gui->textScale() * 1.35f);
    centerRootInCanvas(isTSL() ? 800 : 640, isTSL() ? 600 : 480);

    // The five option buttons, top to bottom, become this screen's buttons.
    std::vector<std::shared_ptr<Button>> stack;
    for (const char *tag : {"BTN_GAMEPLAY", "BTN_FEEDBACK", "BTN_AUTOPAUSE", "BTN_GRAPHICS", "BTN_SOUND"}) {
        if (auto button = findControl<Button>(tag)) {
            stack.push_back(button);
        }
    }
    std::sort(stack.begin(), stack.end(), [](const auto &a, const auto &b) {
        return a->authoredExtent().top < b->authoredExtent().top;
    });
    for (size_t i = 0; i < stack.size() && i < 5; ++i) {
        _controls.buttons[i] = stack[i];
    }
    _controls.BTN_BACK = findControl<Button>("BTN_BACK");
    _controls.LBL_TITLE = findControl<Label>("LBL_TITLE");
    _controls.LB_DESC = findControl<ListBox>("LB_DESC");
    if (_controls.LB_DESC && !stack.empty()) {
        const auto originalList = _controls.LB_DESC->authoredExtent();
        auto list = originalList;
        const auto firstButton = stack.front()->authoredExtent();
        if (firstButton.left < list.left) {
            // Resize rebuilds screen geometry from authored extents.
            const int right = list.left + list.width;
            const int gap = std::max(12, list.left - firstButton.left - firstButton.width);
            list.left = firstButton.left;
            list.width = (right - list.left - gap) * 3 / 5;
            _controls.LB_DESC->setAuthoredExtent(list);
            if (auto *row = _controls.LB_DESC->protoItemOrNull()) {
                row->setAuthoredExtent(ListBox::rebasedProtoExtent(originalList, row->authoredExtent(), list));
            }
            for (const auto &button : stack) {
                auto extent = button->authoredExtent();
                extent.left = list.left + list.width + gap;
                extent.width = right - extent.left;
                button->setAuthoredExtent(extent);
            }
            _gui->refreshLayout();
        }
    }
    if (_controls.LBL_TITLE) {
        setCoopCaption(*_controls.LBL_TITLE, _services.resource, "Co-op");
    }
    if (_controls.LB_DESC) {
        _controls.LB_DESC->setProtoMatchContent(true);
        _controls.LB_DESC->setPadding(8);
        // The text starts inside the frame, not on its edge.
        if (auto proto = _controls.LB_DESC->protoItemOrNull()) {
            proto->setTextPaddingLeft(8);
            if (russianCoop()) {
                if (auto font = _services.resource.fonts.get("fb_cyrillic")) {
                    proto->setTextFont(std::move(font));
                }
            }
        }
        _controls.LB_DESC->setOnItemClick([this](const std::string &tag) {
            if (tag == "invite") {
                inviteFriends();
            }
        });
    }

    // The code box: the game's own name-entry popup, a private copy too.
    _entryGUI = _presentation.guis.getPrivateCopy(guiResRef("savename"), [this](IGUI &gui) {
        gui.setResolution(isTSL() ? 800 : 640, isTSL() ? 600 : 480);
        gui.setScaling(IGUI::ScalingMode::Center);
    });
    if (_entryGUI) {
        _entryText = std::static_pointer_cast<Label>(_entryGUI->findControl("EDITBOX"));
        _entryOk = std::static_pointer_cast<Button>(_entryGUI->findControl("BTN_OK"));
        _entryCancel = std::static_pointer_cast<Button>(_entryGUI->findControl("BTN_CANCEL"));
        _entryTitle = std::static_pointer_cast<Label>(_entryGUI->findControl("LBL_TITLE"));
        if (_entryTitle) {
            setCoopCaption(*_entryTitle, _services.resource, prompts().entryTitle());
        }
        if (_entryOk) {
            setCoopCaption(*_entryOk, _services.resource, "Connect");
            _entryOk->setOnClick([this]() { connect(); });
        }
        if (_entryCancel) {
            _entryCancel->setOnClick([this]() { closeEntry(); });
        }
    }
}

void CoopMenu::open() {
    _open = true;
    _shownLayout.clear();
    _shownText.clear();
    refresh();
}

void CoopMenu::close() {
    if (!_open) {
        return;
    }
    closeEntry();
    _open = false;
    if (_onClosed) {
        _onClosed();
    }
}

CoopMenu::View CoopMenu::currentView() {
    auto *coop = _game.coop();
    if (!coop) {
        return View::Idle;
    }
    if (coop->isHost()) {
        return View::Hosting;
    }
    auto progress = coop->joinProgress();
    if (progress == CoopSession::JoinProgress::Joined && _place == Place::InGame) {
        return View::Playing;
    }
    return View::Connecting;
}

void CoopMenu::layout(const std::string &key, std::vector<std::pair<std::string, std::function<void()>>> buttons,
                      const std::string &back) {
    if (key == _shownLayout) {
        return;
    }
    _shownLayout = key;
    const bool hosting = _view == View::Hosting;
    if (_controls.LB_DESC) {
        _controls.LB_DESC->setItemsInteractive(!hosting);
    }
    if (_controls.LBL_TITLE) {
        const char *title = _view == View::Hosting ? "Manage Lobby" :
                            _view == View::Playing ? "Co-op Session" : "Join Co-op";
        setCoopCaption(*_controls.LBL_TITLE, _services.resource, title);
    }
    for (size_t i = 0; i < 5; ++i) {
        auto &button = _controls.buttons[i];
        if (!button) {
            continue;
        }
        if (i < buttons.size()) {
            const auto &caption = buttons[i].first;
            const bool destructive = caption == "End session" || caption == "Stop hosting" || caption == "Exit Midnight Signal";
            if (_controls.LB_DESC) {
                const auto list = _controls.LB_DESC->authoredExtent();
                auto rect = button->authoredExtent();
                rect.height = list.height / 11;
                rect.top = list.top + list.height / 6 + int(i) * list.height / 8;
                if (destructive) rect.top = list.top + list.height - rect.height - list.height / 14;
                button->setAuthoredExtent(rect);
            }
            setCoopCaption(*button, _services.resource, caption);
            button->setTextFitWidth(0.9f);
            if (destructive) {
                button->setBorderColorOverride({0.52f, 0.37f, 0.19f});
                button->setTextColor({0.94f, 0.77f, 0.49f});
            } else if (i == 0) {
                button->setBorderColorOverride({0.18f, 0.72f, 0.64f});
                button->setTextColor({0.52f, 0.91f, 0.84f});
            } else {
                button->setBorderColorOverride({0.16f, 0.39f, 0.36f});
                button->setTextColor({0.73f, 0.85f, 0.82f});
            }
            button->setOnClick(buttons[i].second);
            button->setVisible(true);
            button->setDisabled(false);
        } else {
            button->setVisible(false);
            button->setOnClick(nullptr);
        }
    }
    if (_controls.BTN_BACK) {
        setCoopCaption(*_controls.BTN_BACK, _services.resource, back);
        _controls.BTN_BACK->setOnClick([this]() {
            if (currentView() == View::Connecting) {
                leave(); // Cancel: stop trying
            } else {
                close();
            }
        });
    }
    _gui->refreshLayout();
}

void CoopMenu::showText(const std::string &text) {
    if (text == _shownText || !_controls.LB_DESC) {
        return;
    }
    _shownText = text;
    _lobbyPortraits.clear();
    _controls.LB_DESC->clearItems();
    _controls.LB_DESC->setRenderItemIconsForButtonProto(false);
    _controls.LB_DESC->addTextLinesAsItems(text);
}

void CoopMenu::inviteFriends() {
    if (auto *session = _game.coop(); session && session->isHost() && _game.coopDefaults().steam) {
        net::openSteamInvite();
    }
}

void CoopMenu::showLobby(const CoopSession &session, bool steam, const std::string &connectionText) {
    if (!_controls.LB_DESC) {
        return;
    }
    const bool ru = russianCoop();
    const auto players = session.players();
    const int available = std::max(0, (session.freeMode() ? 8 : 3) - 1 - static_cast<int>(players.size()));
    std::vector<ListBox::Item> rows;
    std::vector<std::shared_ptr<graphics::Texture>> portraits;
    std::string text;
    auto addRow = [&](ListBox::Item item) {
        if (!text.empty()) {
            text += '\n';
        }
        text += item.text;
        portraits.push_back(item.iconTexture);
        rows.push_back(std::move(item));
    };

    ListBox::Item title;
    const int capacity = session.freeMode() ? 8 : 3;
    title.text = std::string(session.freeMode() ? "Story+" : "Story") + (steam ? "  /  Steam" : "")
        + "  /  " + std::to_string(capacity - available) + " / " + std::to_string(capacity);
    title.textColor = glm::vec3(0.52f, 0.91f, 0.84f);
    addRow(std::move(title));

    auto addPlayer = [&](std::string name, const std::shared_ptr<Creature> &character, const char *status, bool pending) {
        ListBox::Item row;
        row.text = std::move(name);
        if (character) {
            if (!character->name().empty() && row.text != character->name()) {
                row.text += " / " + character->name();
            }
            row.iconTexture = character->portrait();
        }
        row.text += "\n" + std::string(status);
        if (pending) {
            row.textColor = glm::vec3(0.93f, 0.77f, 0.46f);
        } else {
            row.textColor = glm::vec3(0.82f, 0.94f, 0.90f);
        }
        addRow(std::move(row));
    };

    const auto &host = _game.coopDefaults().playerName;
    addPlayer(host.empty() ? (ru ? u8"\u0412\u044b" : "You") : host, _game.party().actualPlayer(),
              ru ? u8"\u0425\u043e\u0441\u0442" : "Host", false);
    for (const auto &player : players) {
        auto character = player.characterId ? _game.getObjectById<Creature>(player.characterId) : nullptr;
        const char *status = player.waiting ? (ru ? u8"\u0416\u0434\u0451\u0442 \u043f\u043e\u0434\u0442\u0432\u0435\u0440\u0436\u0434\u0435\u043d\u0438\u044f" : "Awaiting approval") :
            character ? (ru ? u8"\u0412 \u0438\u0433\u0440\u0435" : "In game") :
            player.characterSelected ? (ru ? u8"\u041e\u0436\u0438\u0434\u0430\u0435\u0442 \u0432\u0445\u043e\u0434\u0430 \u0432 \u0438\u0433\u0440\u0443" : "Waiting to enter the game") :
            (ru ? u8"\u0412\u044b\u0431\u0438\u0440\u0430\u0435\u0442 \u043f\u0435\u0440\u0441\u043e\u043d\u0430\u0436\u0430" : "Choosing a character");
        addPlayer(player.name, character, status, !character || player.waiting);
    }

    ListBox::Item seats;
    if (available > 0) {
        if (steam) {
            seats.tag = "invite";
            seats.text = ru ? u8"\u041f\u0440\u0438\u0433\u043b\u0430\u0441\u0438\u0442\u044c \u0434\u0440\u0443\u0437\u0435\u0439 / " : "Invite Friends / ";
        }
        seats.text += (ru ? u8"\u0421\u0432\u043e\u0431\u043e\u0434\u043d\u044b\u0445 \u043c\u0435\u0441\u0442: " : "Open slots: ") + std::to_string(available);
        seats.textColor = glm::vec3(0.52f, 0.91f, 0.84f);
    } else {
        seats.text = ru ? u8"\u041b\u043e\u0431\u0431\u0438 \u0437\u0430\u043f\u043e\u043b\u043d\u0435\u043d\u043e" : "Lobby full";
        seats.textColor = glm::vec3(0.93f, 0.77f, 0.46f);
    }
    addRow(std::move(seats));

    const auto details = connectionText + checkpointText();
    text += details;
    if (text == _shownText && portraits == _lobbyPortraits) {
        return;
    }
    _shownText = std::move(text);
    _lobbyPortraits = std::move(portraits);
    _controls.LB_DESC->clearItems();
    _controls.LB_DESC->setRenderItemIconsForButtonProto(true);
    for (auto &row : rows) {
        _controls.LB_DESC->addItem(std::move(row));
    }
    _controls.LB_DESC->addTextLinesAsItems(details);
}

std::string CoopMenu::hostText() {
    auto *coop = _game.coop();
    auto online = coop->onlineStatus();
    const bool ru = russianCoop();
    std::string text;
    if (!online.online) {
        text = prompts().hostWithoutService(ru);
    } else if (online.state == "hosted" && !online.code.empty()) {
        text = "Join code:   " + net::displayJoinCode(online.code) +
               "\n\nGive this code to your friends. It works while you host; New code cancels it.";
    } else if (online.state == "expired") {
        text = "The join code expired. Choose New code for another.";
    } else if (online.state == "offline") {
        text = "Cannot reach the co-op service" + (online.detail.empty() ? std::string() : " (" + online.detail + ")") +
               ". Retrying; your code will change when it is back.";
        if (online.error == "rate_limited") {
            text = "Too many new codes. Wait a minute, then choose New code.";
        }
    } else {
        text = "Getting a join code from the co-op service...";
    }
    if (_place == Place::MainMenu) {
        text += ru ? "\n\nНачните новую игру или загрузите сохранение, чтобы друзья могли подключиться."
                   : "\n\nStart a new game or load a save: your friends join you there.";
    }
    return text;
}

std::string CoopMenu::connectingText() {
    auto *coop = _game.coop();
    switch (coop->joinProgress()) {
    case CoopSession::JoinProgress::Waiting:
        return "Connected. Waiting for the host to accept you and for a free companion...";
    case CoopSession::JoinProgress::Reconnecting:
        return "Connection to the host lost. Reconnecting...";
    case CoopSession::JoinProgress::Joined:
        return "Joined. Loading the host's game...";
    default: {
        auto online = coop->onlineStatus();
        if (online.online && online.state == "resolving") {
            return "Connecting... (looking up the code)";
        }
        return "Connecting...";
    }
    }
}

void CoopMenu::saveCheckpoint() {
    auto *session = _game.coop();
    if (_place != Place::InGame || !session || !session->isHost()) {
        _checkpointMessage = "Only the host can save a checkpoint in the game world.";
        return;
    }
    auto result = _game.requestSave({SaveKind::Checkpoint, kAreaCheckpointSlot, "Area checkpoint", false});
    if (result.status == SaveStatus::Accepted) {
        _checkpointRequest = result.requestId;
        _checkpointMessage.clear();
    } else {
        _checkpointMessage = "Checkpoint was not saved: " + result.message;
    }
}

std::string CoopMenu::checkpointText() const {
    if (!_checkpointMessage.empty()) return "\n\n" + _checkpointMessage;
    if (!_checkpointRequest) return {};
    const auto &result = _game.lastSaveResult();
    if (!result || result->requestId != _checkpointRequest) return "\n\nCheck the save list for the checkpoint result.";
    if (result->status == SaveStatus::Accepted) return "\n\nSaving checkpoint...";
    if (result->durable) return "\n\nCheckpoint saved. Retry will restore this point."
        + std::string(result->status == SaveStatus::DurableSuccessCleanupPending ? " Cleanup warning: " + result->message : "");
    return "\n\nCheckpoint was not saved: " + result->message;
}

void CoopMenu::refresh() {
    auto view = currentView();
    _view = view;
    auto prompts = this->prompts();
    if (_game.coopDefaults().steam) {
        auto joinFriend = [this]() {
            if (!net::openSteamFriends()) _game.showMessageBox("Steam Friends could not be opened. Check that Steam is running and the Steam Overlay is enabled for KOTOR II.");
        };
        auto *session = _game.coop();
        if (!session) {
            layout("steam-idle-join", {{"Join a friend", joinFriend}}, "Back");
            const auto help = russianCoop()
                ? u8"Откройте список друзей Steam и выберите «Присоединиться к игре» у друга, запустившего Force Bond. Также можно принять приглашение Steam."
                : "Open Steam Friends and select Join Game on a friend playing Force Bond, or accept a Steam invitation.";
            showText((_message.empty() ? std::string() : _message + "\n\n") + help);
        } else if (session->isHost()) {
            std::vector<std::pair<std::string, std::function<void()>>> buttons {
                {"Invite Friends", [this] { inviteFriends(); }}, {"Join a friend", joinFriend} };
            if (_place == Place::InGame) buttons.push_back({"Save Checkpoint", [this] { saveCheckpoint(); }});
            buttons.push_back({_game.hostingMidnightSignal() ? "Exit Midnight Signal" : "End session", [this] { leave(); }});
            layout(_place == Place::InGame ? "steam-host-checkpoint" : "steam-host-menu", std::move(buttons), "Close");
            showLobby(*session, true);
        } else {
            layout("steam-client-join", {{"Join a friend", joinFriend}, {"Leave session", [this] { leave(); }}}, "Close");
            showText(session->joinProgress() == CoopSession::JoinProgress::Joined ? (russianCoop() ? u8"\u041f\u043e\u0434\u043a\u043b\u044e\u0447\u0435\u043d\u043e \u043a \u0445\u043e\u0441\u0442\u0443 \u0447\u0435\u0440\u0435\u0437 Steam." : "Connected to the host through Steam.") : connectingText());
        }
        return;
    }
    switch (view) {
    case View::Idle: {
        std::string text;
        if (!_message.empty()) {
            text = _message + "\n\n";
        }
        if (_place == Place::MainMenu) {
            layout("idle-main-join", {{prompts.joinButton(), [this]() { openEntry(); }}}, "Back");
            if (russianCoop()) {
                text += prompts.service ? u8"Введите код подключения, который дал хост." :
                    u8"Введите IP-адрес и порт, которые дал хост.";
            } else {
                text += prompts.service ? "Enter the join code from your host." :
                    "Enter the IP address and port from your host.";
            }
        } else {
            layout("idle-game", {{"Host this game", [this]() { host(); }}}, "Close");
            text += prompts.idleHelp(false);
        }
        showText(text);
        break;
    }
    case View::Hosting: {
        bool online = _game.coop()->onlineStatus().online;
        std::vector<std::pair<std::string, std::function<void()>>> buttons;
        if (_place == Place::MainMenu) {
            buttons.push_back({"New Game", [this]() {
                                   auto action = _newGame;
                                   close();
                                   if (action) {
                                       action();
                                   }
                               }});
            buttons.push_back({"Load Game", [this]() {
                                   auto action = _loadGame;
                                   close();
                                   if (action) {
                                       action();
                                   }
                               }});
        }
        if (online) {
            buttons.push_back({"Copy code", [this]() { copyCode(); }});
            buttons.push_back({"New code", [this]() {
                                   if (auto *coop = _game.coop()) {
                                       coop->reissueCode();
                                   }
                               }});
        }
        if (_place == Place::InGame) {
            buttons.push_back(nameTagsButton());
            buttons.push_back({"Save Checkpoint", [this] { saveCheckpoint(); }});
        }
        buttons.push_back({_game.hostingMidnightSignal() ? "Exit Midnight Signal" : "Stop hosting", [this]() { leave(); }});
        layout(std::string("host-") + (_place == Place::MainMenu ? "main" : "game") + (online ? "-code" : "") + (_game.coopNameTags() ? "-t" : "-n"), std::move(buttons),
               _place == Place::MainMenu ? "Back" : "Close");
        showLobby(*_game.coop(), false, "\n\n" + (_message.empty() ? std::string() : _message + "\n\n") + hostText());
        break;
    }
    case View::Connecting:
        layout("connecting", {{"Cancel", [this]() { leave(); }}}, "Cancel");
        showText(connectingText());
        break;
    case View::Playing:
        layout("client-game-" + std::string(_game.coopNameTags() ? "tags" : "notags"), {nameTagsButton(), {"Leave the game", [this]() { leave(); }}}, "Close");
        showText("You are playing in the host's game. Leave the game to go back to the main menu.");
        break;
    }
}

std::pair<std::string, std::function<void()>> CoopMenu::nameTagsButton() {
    // Name tags above the players and the guest portraits on the HUD.
    return {std::string("Name tags: ") + (_game.coopNameTags() ? "On" : "Off"), [this]() {
                _game.userSettings().setBool(kCoopNameTagsSetting, !_game.coopNameTags());
                _game.userSettings().save();
                _shownLayout.clear();
                refresh();
            }};
}

void CoopMenu::host(const std::string &mode) {
    std::string error;
    _message.clear();
    if (!_game.startCoopHost(error, mode)) {
        _message = "Cannot host: " + error;
    }
    refresh();
}

void CoopMenu::openEntry() {
    if (!_entryGUI) {
        _message = "The code box did not load.";
        refresh();
        return;
    }
    _entryOpen = true;
    if (_entryTitle) {
        setCoopCaption(*_entryTitle, _services.resource, prompts().entryTitle());
    }
    _entryInput.clear();
    refreshEntry();
}

void CoopMenu::closeEntry() {
    _entryOpen = false;
}

void CoopMenu::refreshEntry() {
    if (!_entryText) {
        return;
    }
    std::string text = sanitizeEntry(_entryBuffer.empty() ? std::string_view() : _entryBuffer.str());
    auto code = net::normalizeJoinCode(text);
    _entryText->setTextMessage((code.empty() ? text : net::displayJoinCode(code)) + "_");
}

void CoopMenu::connect() {
    std::string text = sanitizeEntry(_entryBuffer.empty() ? std::string_view() : _entryBuffer.str());
    if (text.empty()) {
        return;
    }
    closeEntry();
    _message.clear();
    std::string error;
    if (!_game.startCoopJoin(prompts().joinTarget(text), error)) {
        _message = error;
    }
    refresh();
}

CoopPrompts CoopMenu::prompts() const {
    const auto &defaults = _game.coopDefaults();
    return CoopPrompts::forServer(defaults.service, defaults.port);
}

void CoopMenu::copyCode() {
    auto *coop = _game.coop();
    if (!coop) {
        return;
    }
    auto online = coop->onlineStatus();
    if (online.code.empty()) {
        return;
    }
    bool copied = setClipboardText(net::displayJoinCode(online.code));
    _message = copied ? "Code copied to the clipboard." : "Could not copy the code.";
    refresh();
}

void CoopMenu::leave() {
    _message.clear();
    _endRequested = true;
}

bool CoopMenu::handle(const input::Event &event) {
    if (!_open) {
        return false;
    }
    if (_entryOpen && _entryGUI) {
        if (event.type == input::EventType::KeyDown) {
            const auto &key = event.key;
            if (key.code == input::KeyCode::Return) {
                connect();
                return true;
            }
            if (key.code == input::KeyCode::Escape) {
                closeEntry();
                return true;
            }
            if ((key.mod & input::KeyModifiers::control) && key.code == input::KeyCode::V) {
                // Paste, any format: the box keeps what a code or ip:port can hold.
                if (!key.repeat) {
                    std::string pasted = std::string(_entryBuffer.empty() ? std::string_view() : _entryBuffer.str()) + clipboardText();
                    _entryInput.setText(sanitizeEntry(pasted));
                    refreshEntry();
                }
                return true;
            }
            if (_entryInput.handle(event)) {
                auto text = sanitizeEntry(_entryBuffer.empty() ? std::string_view() : _entryBuffer.str());
                if (text != std::string(_entryBuffer.empty() ? std::string_view() : _entryBuffer.str())) {
                    _entryInput.setText(text);
                }
                refreshEntry();
                return true;
            }
        }
        return _entryGUI->handle(event);
    }
    if (event.type == input::EventType::KeyDown && event.key.code == input::KeyCode::Escape) {
        if (currentView() == View::Connecting) {
            leave();
        } else {
            close();
        }
        return true;
    }
    GameGUI::handle(event);
    return true; // the screen is modal while open
}

void CoopMenu::update(float dt) {
    if (!_open) {
        return;
    }
    if (_endRequested) {
        _endRequested = false;
        closeEntry();
        _game.endCoopSession();
        if (_place == Place::InGame && !_game.coop()) {
            // A client leaving goes back to the main menu with the world; a
            // host keeps playing alone.
            _shownLayout.clear();
        }
    }
    if (auto *coop = _game.coop(); coop && coop->isClient() && coop->joinProgress() == CoopSession::JoinProgress::Failed) {
        _message = coop->failureMessage();
        warn("Co-op: join failed: " + _message);
        _game.endCoopSession();
    }
    if (!_open) {
        return;
    }
    refresh();
    GameGUI::update(dt);
    if (_entryOpen && _entryGUI) {
        _entryGUI->update(dt);
    }
}

void CoopMenu::render() {
    if (!_open) {
        return;
    }
    GameGUI::render();
    const auto *session = _game.coop();
    if (_view == View::Hosting && session && session->isHost() &&
        _controls.LB_DESC && _controls.LBL_TITLE && _controls.BTN_BACK && _controls.buttons[0]) {
        auto font = _services.resource.fonts.get("fb_cyrillic");
        if (!font) font = _controls.LBL_TITLE->text().font;
        if (font) {
            const auto roster = _controls.LB_DESC->extent();
            const auto title = _controls.LBL_TITLE->extent();
            const auto back = _controls.BTN_BACK->extent();
            const auto &first = _controls.buttons[0]->extent();
            const int pad = std::max(8, roster.height / 25);
            const int section = roster.height / 10;
            const int footer = roster.height / 8;
            const ControlRect actions {first.left - pad / 2, roster.top, first.width + pad, roster.height};
            const bool ru = russianCoop();
            const bool steam = _game.coopDefaults().steam;
            const auto players = session->players();
            const int capacity = session->freeMode() ? 8 : 3;
            const int occupied = static_cast<int>(players.size()) + 1;
            const int available = std::max(0, capacity - occupied);
            const int visibleSlots = session->freeMode() ? std::min(1, available) : available;
            const int rowCount = occupied + visibleSlots;
            const int rowGap = rowCount > 5 ? pad / 3 : pad / 2;
            const int rowHeight = std::min(roster.height / 6,
                (roster.height - section - footer - 2 * pad - (rowCount - 1) * rowGap) / rowCount);
            LobbyPainter painter(_game, _services, *font, roster.height / 420.0f);

            painter.frame(title, kLobbyPanel);
            painter.text(_controls.LBL_TITLE->text().text, {title.left + pad, title.top, title.width / 2, title.height}, 1.65f);
            const char *transport = "Steam";
            if (!steam) {
                transport = session->onlineStatus().online ? (ru ? "Онлайн" : "Online") : (ru ? "По IP" : "Direct IP");
            }
            const std::string population = std::to_string(occupied) + " / " + std::to_string(capacity) +
                (ru ? u8" игроков" : " players");
            const int badgeWidth = title.width / 9;
            int badgeX = title.left + title.width - pad - (3 * badgeWidth + pad);
            for (std::string_view value : {std::string_view(session->freeMode() ? "Story+" : "Story"),
                                          std::string_view(transport), std::string_view(population)}) {
                const ControlRect badge {badgeX, title.top + title.height / 6, badgeWidth, title.height * 2 / 3};
                painter.frame(badge, kLobbyCard);
                painter.text(value, inset(badge, 4), 0.9f, kLobbyGold, true);
                badgeX += badgeWidth + pad / 2;
            }

            for (const auto &panel : {roster, actions}) {
                painter.frame(panel, kLobbyPanel);
                painter.rect({panel.left + pad, panel.top + section, panel.width - 2 * pad, 1}, kLobbyLine);
            }
            painter.text(ru ? u8"Игроки" : "Players", {roster.left + pad, roster.top, roster.width - 2 * pad, section}, 1.4f);
            painter.text(ru ? u8"Управление лобби" : "Lobby Actions",
                         {actions.left + pad, actions.top, actions.width - 2 * pad, section}, 1.4f);
            ControlRect card {roster.left + pad, roster.top + section + pad, roster.width - 2 * pad, rowHeight};
            auto playerCard = [&](std::string_view account, const std::shared_ptr<Creature> &character,
                                  std::string_view status, bool host, bool empty) {
                painter.frame(card, empty ? kLobbyPanel : kLobbyCard, kLobbyLine);
                const int portraitSize = std::max(1, card.height - 8);
                painter.portrait(character ? character->portrait() : nullptr,
                                 {card.left + 6, card.top + 4, portraitSize, portraitSize}, host);
                const int textLeft = card.left + portraitSize + 6 + pad / 2;
                const int statusWidth = status.empty() ? 0 : card.width / 4;
                const int textWidth = card.left + card.width - pad - statusWidth - textLeft;
                const std::string_view name = character && !character->name().empty() ? std::string_view(character->name()) : account;
                const bool showAccount = name != account && !account.empty();
                painter.text(name, {textLeft, card.top, textWidth, showAccount ? card.height * 3 / 5 : card.height},
                             rowCount > 5 ? 1.0f : 1.35f);
                if (showAccount) {
                    painter.text(account, {textLeft, card.top + card.height / 2, textWidth, card.height / 2}, 0.9f, kLobbySecondary);
                }
                if (!status.empty()) {
                    const ControlRect badge {card.left + card.width - statusWidth - pad / 2,
                                             card.top + card.height / 4, statusWidth, card.height / 2};
                    painter.frame(badge, kLobbyPanel, host ? glm::vec4(0.67f, 0.51f, 0.27f, 1.0f) : kLobbyLine);
                    painter.text(status, inset(badge, 4), 0.85f, host ? kLobbyGold : kLobbySecondary, true);
                }
                card.top += rowHeight + rowGap;
            };
            const auto &hostName = _game.coopDefaults().playerName;
            playerCard(hostName.empty() ? (ru ? u8"Вы" : "You") : hostName, _game.party().actualPlayer(),
                       ru ? u8"Хост" : "Host", true, false);
            for (const auto &player : players) {
                auto character = player.characterId ? _game.getObjectById<Creature>(player.characterId) : nullptr;
                const auto status = player.waiting ? (ru ? u8"На проверке" : "Awaiting approval") :
                    character ? (ru ? u8"В игре" : "In game") :
                    player.characterSelected ? (ru ? u8"Подключается" : "Joining") : (ru ? u8"Выбирает героя" : "Choosing character");
                playerCard(player.name, character, status, false, false);
            }
            for (int i = 0; i < visibleSlots; ++i) {
                playerCard(ru ? u8"Свободное место" : "Open slot", nullptr, {}, false, true);
            }

            const int footTop = roster.top + roster.height - footer;
            const int footWidth = roster.width - 2 * pad;
            painter.rect({roster.left + pad, footTop, footWidth, 1}, kLobbyLine);
            std::string slotText = available == 0 ? (ru ? u8"Лобби заполнено" : "Lobby full") :
                (ru ? u8"Свободных мест: " : "Open slots: ") + std::to_string(available);
            painter.text(slotText, {roster.left + pad, footTop, footWidth, footer / 2}, 1.05f);
            auto details = checkpointText();
            if (details.empty() && !steam) details = hostText();
            const auto start = details.find_first_not_of("\r\n");
            if (start != std::string::npos) {
                const auto end = details.find('\n', start);
                painter.text(std::string_view(details).substr(start, end - start),
                             {roster.left + pad, footTop + footer / 2, footWidth, footer / 2}, 0.88f, kLobbySecondary);
            }

            for (size_t i = 0; i < std::size(_controls.buttons); ++i) {
                const auto &button = _controls.buttons[i];
                if (!button || !button->isVisible()) continue;
                const bool danger = button->authoredExtent().top > _controls.LB_DESC->authoredExtent().top +
                    _controls.LB_DESC->authoredExtent().height * 3 / 4;
                painter.button(*button, i == 0, danger);
            }
            painter.frame(back, _controls.BTN_BACK->isSelected() ? kLobbyCard : kLobbyPanel);
            painter.text(_controls.BTN_BACK->text().text, inset(back, 6), 1.1f, kLobbyGold, true);
        }
    } else if (_controls.LB_DESC && _controls.LBL_TITLE && _controls.BTN_BACK && _controls.buttons[0]) {
        auto font = _services.resource.fonts.get("fb_cyrillic");
        if (!font) font = _controls.LBL_TITLE->text().font;
        if (font) {
            const auto body = _controls.LB_DESC->extent();
            const auto header = _controls.LBL_TITLE->extent();
            const auto &first = _controls.buttons[0]->extent();
            const int pad = std::max(8, body.height / 25);
            const int section = body.height / 10;
            const ControlRect actions {first.left - pad / 2, body.top, first.width + pad, body.height};
            const bool ru = russianCoop();
            LobbyPainter painter(_game, _services, *font, body.height / 420.0f);
            painter.frame(header, kLobbyPanel);
            painter.text(_controls.LBL_TITLE->text().text, inset(header, pad / 2), 1.65f);
            for (const auto &panel : {body, actions}) {
                painter.frame(panel, kLobbyPanel);
                painter.rect({panel.left + pad, panel.top + section, panel.width - 2 * pad, 1}, kLobbyLine);
            }
            const char *status = _view == View::Connecting ? (ru ? u8"Подключение" : "Connection") :
                (ru ? u8"Совместная игра" : "Co-op");
            painter.text(status, {body.left + pad, body.top, body.width - 2 * pad, section}, 1.4f);
            painter.text(ru ? u8"Действия" : "Actions", {actions.left + pad, actions.top, actions.width - 2 * pad, section}, 1.4f);
            painter.paragraph(_shownText, {body.left + pad, body.top + section + pad, body.width - 2 * pad,
                                           body.height - section - 2 * pad}, 1.06f);
            for (size_t i = 0; i < std::size(_controls.buttons); ++i) {
                const auto &button = _controls.buttons[i];
                if (button && button->isVisible()) painter.button(*button, i == 0);
            }
            painter.button(*_controls.BTN_BACK);
        }
    }
    if (_entryOpen && _entryGUI) {
        _entryGUI->render();
        if (_entryTitle && _entryText && _entryOk && _entryCancel) {
            auto font = _services.resource.fonts.get("fb_cyrillic");
            if (!font) font = _entryTitle->text().font;
            if (font) {
                LobbyPainter painter(_game, _services, *font, _entryGUI->scale());
                const auto root = screenRect(*_entryGUI, _entryGUI->rootControl());
                const auto title = screenRect(*_entryGUI, *_entryTitle);
                const auto field = screenRect(*_entryGUI, *_entryText);
                painter.frame(root, kLobbyPanel);
                painter.text(_entryTitle->text().text, inset(title, 4), 1.28f, kLobbyGold, true);
                painter.frame(field, kLobbyCard);
                painter.text(_entryText->text().text, inset(field, 7), 1.10f, kLobbyGold, true);
                painter.button(*_entryOk, screenRect(*_entryGUI, *_entryOk), true);
                painter.button(*_entryCancel, screenRect(*_entryGUI, *_entryCancel));
            }
        }
    }
}

} // namespace game

} // namespace reone
