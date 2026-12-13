/* Copyright (c) 2026 OdysseyMP contributors. GPL-3.0-or-later. */
#include "engine.h"
#include "reone/game/coopsession.h"
#include "reone/game/object/module.h"
#include "reone/net/steamtransport.h"
#include "reone/system/logutil.h"

namespace reone {
void Engine::updateSteamSession() {
    if (!_options.steam) return;
    net::pumpSteam();
    if (_forceBondDiscord) {
        if (auto invite = _forceBondDiscord->takeInvite(); invite && invite != net::steamLobby()) {
            _pendingSteamLobby = invite;
            info("Discord invite accepted; joining through Steam");
        }
    }
    if (auto invite = net::takeSteamInvite()) _pendingSteamLobby = invite;
    if (net::steamHostClosed() && _game->coop() && _game->coop()->isClient()) {
        _game->endCoopSession(); _steamWorldHosted = false;
        _steamJoinPending = false;
        _game->showMessageBox("The host closed this session. Ask for a new invitation.");
    }
    if (_steamJoinPending && _game->coop() && _game->coop()->isClient()) {
        auto progress = _game->coop()->joinProgress();
        if (progress == game::CoopSession::JoinProgress::Failed) {
            auto message = _game->coop()->failureMessage();
            _game->endCoopSession(); _steamWorldHosted = false; _steamJoinPending = false;
            _game->showMessageBox(message);
            return;
        }
        if (progress == game::CoopSession::JoinProgress::Joined) _steamJoinPending = false;
    }
    if (_game->currentScreen() == game::Game::Screen::MainMenu && !_game->coop()) {
        _inviteWhenReady = false;
        _steamJoinPending = false;
    }
    if (_inviteWhenReady && net::steamLobby() && net::openSteamInvite()) _inviteWhenReady = false;
    bool world = _game->currentScreen() == game::Game::Screen::InGame && _game->module() && _game->module()->area() && _game->module()->name() != "001ebo";
    if (_game->currentScreen() == game::Game::Screen::MainMenu && _steamWorldHosted) {
        _game->endCoopSession();
        _steamWorldHosted = false;
    }
    // Joining from the menu uses the engine's guest creation/load flow. Only
    // hosting requires the local campaign world to have finished its prologue.
    if (_pendingSteamLobby) {
        _game->endCoopSession();
        game::CoopLaunch launch;
        launch.steam = true; launch.steamLobby = _pendingSteamLobby;
        launch.role = game::CoopRole::Client; launch.mode.clear();
        launch.gamePath = _options.game.path; launch.k2Path = _options.game.k2Path;
        launch.executablePath = _options.executablePath;
        launch.playerName = net::steamPersonaName();
        std::string error;
        _steamJoinPending = static_cast<bool>(game::startCoopSession(*_game, launch, error));
        if (!_steamJoinPending) { warn("Steam join: " + error); _game->showMessageBox("Could not join the Steam session: " + error); }
        _pendingSteamLobby = 0;
        _steamWorldHosted = world;
        return;
    }
    if (!world) return;
    if (_game->coop()) _steamWorldHosted = true;
    if (!_game->coop() && !_steamWorldHosted) {
        game::CoopLaunch launch;
        launch.steam = true; launch.role = game::CoopRole::Host;
        launch.mode = _options.coop.mode; launch.playerName = net::steamPersonaName();
        launch.gamePath = _options.game.path; launch.k2Path = _options.game.k2Path;
        launch.executablePath = _options.executablePath;
        launch.hostOnlyScenes = true; launch.hostOnlyTransitions = true;
        std::string error;
        if (!game::startCoopSession(*_game, launch, error)) warn("Steam host: " + error);
        _steamWorldHosted = true;
    }
}
}
