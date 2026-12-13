/* Copyright (c) 2026 The reone project contributors */
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
namespace reone::game {
class Game;
struct SavedGame;
constexpr uint32_t kFirstCharacterCheckpointSlot = 900000;
std::string saveCharacterIdentity(const Game &game);
std::string savedCharacterIdentity(const SavedGame &save);
void prepareSaveCharacterIdentity(Game &game, bool checkpoint);
bool isCheckpointSave(const SavedGame &save);
bool saveMatchesCharacter(const SavedGame &save, const std::string &identity);
const SavedGame *findCharacterCheckpoint(const std::vector<SavedGame> &saves, const std::string &identity);
std::optional<uint32_t> chooseCharacterCheckpointSlot(const std::vector<SavedGame> &saves, const std::string &identity);
}
