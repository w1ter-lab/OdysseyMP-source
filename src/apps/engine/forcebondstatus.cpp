/* Copyright (c) 2026 OdysseyMP contributors. GPL-3.0-or-later. */
#include "engine.h"
#include "forcebondpresence.h"
#include "reone/game/coopsession.h"
#include "reone/game/object/module.h"
#include "reone/game/keymap.h"
#include "reone/net/steamtransport.h"
#include <chrono>
#include <fstream>
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace reone {
void Engine::updateForceBondStatus() {
    if (!_options.steam) return;
    using Clock = std::chrono::steady_clock;
    static auto last = Clock::time_point {};
    static bool wasInWorld = false;
    const bool activeWorld = _game->module() && _game->module()->area() &&
                             _game->currentScreen() != game::Game::Screen::MainMenu;
    auto now = Clock::now();
    // Never defer removal of a game's join secret until the next heartbeat.
    if (!(wasInWorld && !activeWorld) && now - last < std::chrono::seconds(1)) return;
    wasInWorld = activeWorld;
    last = now;
    if (!_options.forceBondSettings.empty()) {
        std::ifstream file(_options.forceBondSettings);
        std::string line;
        for (int n = 0; n < 200 && std::getline(file, line); ++n) {
            auto eq = line.find('=');
            if (eq == std::string::npos) continue;
            auto key = line.substr(0, eq);
            int value = 0;
            try { value = std::stoi(line.substr(eq + 1)); } catch (...) { continue; }
            if (key == "DebugMenuEnabled") _options.forceBondDebugMenu = value == 1;
            if (key == "DiscordEnabled") _forceBondDiscordEnabled = value == 1;
            if (key == "VoiceVolume") _forceBondVoiceVolume = std::clamp(value, 0, 100);
            if (key == "VoiceKey" && (value == 86 || value == 66 || value == 78 || value == 67 || value == 118)) _forceBondVoiceKey = value;
            if (key == "ChatKey" && (value == 84 || value == 89 || value == 85 || value == 117 || value == 121) && value != _forceBondChatKey) {
                std::string name = value >= 112 ? "F" + std::to_string(value - 111) : std::string(1, static_cast<char>(value));
                _game->keymap().bind(game::KeyAction::CoopChat, game::parseKeyName(name));
                _forceBondChatKey = value;
            }
        }
    }
    static auto lastDiscord = Clock::time_point {};
    static bool previousEnabled = false;
    static std::string previousActivity;
    const auto *party = activeWorld ? _game->coop() : nullptr;
    const auto presence = forceBondPresence(activeWorld,
        activeWorld ? _game->module()->name() : std::string(),
        activeWorld ? _game->module()->localizedName() : std::string(),
        party ? party->freeMode() : _options.coop.mode == "free",
        party ? net::steamPlayerCount() : 0, party ? net::steamLobby() : 0);
    std::string currentActivity = presence.details + ":" + presence.state + ":" + std::to_string(presence.lobby);
    if (!_forceBondDiscord) _forceBondDiscord = std::make_unique<ForceBondDiscord>();
    if (now - lastDiscord >= std::chrono::seconds(15) || previousEnabled != _forceBondDiscordEnabled || previousActivity != currentActivity) {
        lastDiscord = now; previousEnabled = _forceBondDiscordEnabled; previousActivity = currentActivity;
        _forceBondDiscord->post(_forceBondDiscordEnabled, presence.details, presence.state,
                                presence.players, presence.capacity, presence.lobby);
    }
    if (_options.forceBondDebugMenu && _forceBondVoiceKey == 118) _forceBondVoiceKey = 86;
#ifdef _WIN32
    wchar_t local[32768] {};
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", local, 32768)) return;
    auto root = std::filesystem::path(local) / "Forcebond-coop";
    if (!std::filesystem::exists(root)) root = std::filesystem::path(local) / "KOTOR2_Coop";
    std::error_code ec;
    std::filesystem::create_directories(root, ec);
    if (ec) return;
    auto path = root / ("session-" + std::to_string(GetCurrentProcessId()) + ".ini");
    _forceBondStatusPath = path;
    auto temporary = path; temporary += ".new";
    FILETIME created {}, exited {}, kernel {}, user {}, heartbeat {};
    if (!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) return;
    GetSystemTimeAsFileTime(&heartbeat);
    auto ticks = [](FILETIME f) { return (static_cast<uint64_t>(f.dwHighDateTime) << 32) | f.dwLowDateTime; };
    const bool world = activeWorld;
    auto *session = _game->coop();
    auto presences = session ? session->presences() : std::vector<game::CoopSession::Presence> {};
    bool linked = presences.size() > 1;
    std::ofstream output(temporary, std::ios::trunc);
    if (!output) return;
    output << "TelemetryVersion=1\nRuntimeEngine=OdysseyMP\nPID=" << GetCurrentProcessId()
           << "\nProcessStart=" << ticks(created) << "\nHeartbeat=" << ticks(heartbeat)
           << "\nSteamError=" << net::steamLastError()
           << "\nSteamReady=1\nOverlayReady=1\nWorldLoaded=" << world
           << "\nPrologue=" << (world && _game->module()->name() == "001ebo")
           << "\nMode=" << (session && session->freeMode() ? "free" : session ? "story" : _options.coop.mode)
           << "\nPlayerCount=" << net::steamPlayerCount() << "\nSessionReady=" << (net::steamLobby() != 0)
           << "\nPlayersInWorld=" << linked << "\nSteamLobby=" << net::steamLobby()
           << "\nModule=" << (world ? _game->module()->name() : "")
           << "\nDiscordState=" << (_forceBondDiscord ? _forceBondDiscord->status() : "idle")
           << "\nRuntimeBuild=0.4.3 OdysseyMP " << __DATE__ << " " << __TIME__
           << "\nChatKey=" << _forceBondChatKey << "\nVoiceKey=" << _forceBondVoiceKey
           << "\nVoiceVolume=" << _forceBondVoiceVolume << "\nDiscordEnabled=" << _forceBondDiscordEnabled << "\n";
    output.close();
    if (output) MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
#endif
}
}
