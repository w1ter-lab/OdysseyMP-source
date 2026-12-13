/* Copyright (c) 2026 OdysseyMP contributors. GPL-3.0-or-later. */
#pragma once
#include "transport.h"
#include <filesystem>

namespace reone::net {
bool initializeSteam(const std::filesystem::path &runtime, std::string &error);
void shutdownSteam();
void pumpSteam();
uint64_t takeSteamInvite();
uint64_t steamLobby();
uint64_t steamIdentity();
int steamPlayerCount();
bool steamHostClosed();
std::string steamLastError();
std::string steamSessionMode();
struct SteamVoiceFrame { uint64_t peer {}; std::string name; std::vector<uint8_t> pcm; uint32_t rate {}; };
void setSteamVoiceRecording(bool enabled);
std::vector<SteamVoiceFrame> pollSteamVoice();
void setSteamVoiceLabels(std::vector<std::string> labels);
std::vector<std::string> steamVoiceLabels();
std::string steamPersonaName();
std::string steamDiagnostic();
bool openSteamInvite();
/** Open Steam Friends without creating or leaving a session. */
bool openSteamFriends();
std::unique_ptr<ITransport> createSteamHostTransport(int maxClients, const std::string &mode, std::string &error);
std::unique_ptr<ITransport> createSteamClientTransport(uint64_t lobby, std::string &error);
}
