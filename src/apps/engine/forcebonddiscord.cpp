/* Copyright (c) 2026 OdysseyMP contributors. GPL-3.0-or-later. */
#include "forcebonddiscord.h"
#include "reone/system/logutil.h"
#include "reone/system/threadutil.h"
#include <chrono>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "discordrpc.h"
#endif

namespace reone {
ForceBondDiscord::ForceBondDiscord() { _worker = std::thread([this] { run(); }); }
ForceBondDiscord::~ForceBondDiscord() {
    { std::lock_guard<std::mutex> lock(_mutex); _stop = true; }
    _wake.notify_one();
#ifdef _WIN32
    CancelSynchronousIo(_worker.native_handle());
#endif
    if (_worker.joinable()) _worker.join();
}
void ForceBondDiscord::post(bool enabled, std::string details, std::string state, int players, int capacity, uint64_t lobby) {
    { std::lock_guard<std::mutex> lock(_mutex);
      _enabled = enabled; _details = std::move(details); _state = std::move(state);
      _players = players; _capacity = capacity; _lobby = lobby; _dirty = true;
      if (!enabled) _invite = 0; }
    _wake.notify_one();
}
std::string ForceBondDiscord::status() { std::lock_guard<std::mutex> lock(_mutex); return _status; }
uint64_t ForceBondDiscord::takeInvite() {
    std::lock_guard<std::mutex> lock(_mutex);
    auto lobby = _enabled ? _invite : 0; _invite = 0; return lobby;
}
void ForceBondDiscord::run() {
    setThreadName("discord");
#ifdef _WIN32
    auto wide = [](const std::string &text) {
        int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0);
        std::wstring result(length > 0 ? length : 0, L'\0');
        if (length > 0) MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), result.data(), length);
        return result;
    };
    std::string lastError;
    for (;;) {
        bool enabled, dirty; std::string details, state; int players, capacity; uint64_t lobby;
        { std::unique_lock<std::mutex> lock(_mutex);
          _wake.wait_for(lock, std::chrono::milliseconds(100), [this] { return _stop || _dirty; });
          if (_stop) break;
          enabled = _enabled; details = _details; state = _state; players = _players; capacity = _capacity;
          lobby = _lobby; dirty = _dirty; _dirty = false; }
        if (!enabled) { discordrpc::Clear(); std::lock_guard<std::mutex> lock(_mutex); _status = "disabled"; continue; }
        discordrpc::Poll();
        if (auto invite = discordrpc::TakeInvite()) {
            std::lock_guard<std::mutex> lock(_mutex);
            if (_enabled) _invite = invite;
        }
        if (!dirty) continue;
        auto d = wide(details), s = wide(state);
        if (discordrpc::Publish(d.c_str(), s.c_str(), players, capacity, lobby)) {
            if (lastError != "ready") info("DISCORD_ACTIVITY_UPDATED (OdysseyMP)");
            lastError = "ready";
            { std::lock_guard<std::mutex> lock(_mutex); _status = discordrpc::InvitesReady() ? "connected; invites ready" : "connected; invites unavailable"; }
        } else {
            std::wstring error(discordrpc::LastError());
            std::string text(error.begin(), error.end());
            if (lastError != text) warn("Discord: " + text);
            lastError = text;
            { std::lock_guard<std::mutex> lock(_mutex); _status = "unavailable: " + text; }
        }
    }
    discordrpc::Clear();
#endif
}
}
