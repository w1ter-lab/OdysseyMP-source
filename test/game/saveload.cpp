/* Copyright (c) 2026 The reone project contributors */

#include <gtest/gtest.h>

#include "../fixtures/engine.h"
#include "../fixtures/game.h"

#include "reone/game/game.h"
#include "reone/game/charactersaves.h"
#include "reone/game/gui/saveload.h"

using namespace reone;
using namespace reone::game;
using namespace reone::resource;

namespace {

SavedGame browserSave(
    uint32_t slot,
    uint32_t displayNumber = 0,
    std::optional<uint64_t> timestamp = std::nullopt) {
    SavedGame result;
    result.slot = slot;
    result.displayNumber = displayNumber ? displayNumber : slot;
    result.metadata.timestamp = timestamp;
    return result;
}

std::vector<uint32_t> browserSlots(const std::vector<SavedGame> &saves) {
    std::vector<uint32_t> result;
    std::transform(saves.begin(), saves.end(), std::back_inserter(result),
                   [](const auto &save) { return save.slot; });
    return result;
}

} // namespace

void TestGameModule::setSaveLoadPendingRequest(
    SaveLoad &saveLoad, uint64_t requestId) {
    saveLoad._pendingRequestId = requestId;
}

bool TestGameModule::consumeSaveLoadResult(
    SaveLoad &saveLoad, const std::optional<SaveResult> &result) {
    return saveLoad.consumeTerminalResult(result);
}

void TestGameModule::dismissSaveLoad(SaveLoad &saveLoad) {
    saveLoad.dismissTransientState();
}

bool TestGameModule::hasSaveLoadPendingRequest(const SaveLoad &saveLoad) {
    return saveLoad._pendingRequestId.has_value();
}

bool TestGameModule::hasSaveLoadTransientState(const SaveLoad &saveLoad) {
    return saveLoad._selectedSaveSlot.has_value() || saveLoad._saveNameVisible;
}

TEST(SaveLoadFailureRecovery,
     terminal_failure_dismiss_update_reopen_does_not_reuse_stale_result) {
    auto &engine = testEngine();
    StubConsole console;
    Game game(GameID::TSL, "", engine.options(), engine.services(), console);
    SaveLoad saveLoad(game, engine.services());

    TestGameModule::setSaveLoadPendingRequest(saveLoad, 41);
    SaveResult failure;
    failure.status = SaveStatus::SerializationFailure;
    failure.requestId = 41;
    failure.slot = 1001;
    failure.displayName = "FINAL_K2_SAVE";

    EXPECT_TRUE(TestGameModule::consumeSaveLoadResult(saveLoad, failure));
    EXPECT_FALSE(TestGameModule::hasSaveLoadPendingRequest(saveLoad));
    TestGameModule::dismissSaveLoad(saveLoad);
    EXPECT_FALSE(TestGameModule::hasSaveLoadTransientState(saveLoad));

    // A later frame and a reopened persistent controller must not consume the
    // previous terminal result as the result of the next request.
    EXPECT_FALSE(TestGameModule::consumeSaveLoadResult(saveLoad, failure));
    TestGameModule::dismissSaveLoad(saveLoad);
    TestGameModule::setSaveLoadPendingRequest(saveLoad, 42);
    EXPECT_FALSE(TestGameModule::consumeSaveLoadResult(saveLoad, failure));
    EXPECT_TRUE(TestGameModule::hasSaveLoadPendingRequest(saveLoad));

    SaveResult accepted;
    accepted.status = SaveStatus::Accepted;
    accepted.requestId = 42;
    EXPECT_FALSE(TestGameModule::consumeSaveLoadResult(saveLoad, accepted));
    EXPECT_TRUE(TestGameModule::hasSaveLoadPendingRequest(saveLoad));

    SaveResult success;
    success.status = SaveStatus::DurableSuccess;
    success.requestId = 42;
    success.durable = true;
    EXPECT_TRUE(TestGameModule::consumeSaveLoadResult(saveLoad, success));
    EXPECT_FALSE(TestGameModule::hasSaveLoadPendingRequest(saveLoad));
}

TEST(SaveBrowserOrdering, k1_load_keeps_special_and_manual_slots_in_durable_order) {
    auto saves = detail::prepareSaveBrowserEntries(
        {browserSave(19, 0, 100), browserSave(1, 0, 500), browserSave(7, 0, 200),
         browserSave(0, 0, 400), browserSave(3, 0, 300)},
        false, SaveLoadMode::LoadFromMainMenu);

    EXPECT_EQ(browserSlots(saves), (std::vector<uint32_t> {0, 1, 3, 7, 19}));
}

TEST(SaveBrowserOrdering, k1_save_omits_reserved_slots_and_keeps_manuals_oldest_first) {
    auto saves = detail::prepareSaveBrowserEntries(
        {browserSave(19), browserSave(1), browserSave(7), browserSave(0), browserSave(3)},
        false, SaveLoadMode::Save);

    EXPECT_EQ(browserSlots(saves), (std::vector<uint32_t> {3, 7, 19}));
}

TEST(SaveBrowserOrdering, save_omits_the_area_checkpoint_but_load_lists_it) {
    // The checkpoint is rewritten by the engine; offering it as an overwrite
    // target (as "Game 999998") let players save over it.
    auto saves = detail::prepareSaveBrowserEntries(
        {browserSave(5), browserSave(kAreaCheckpointSlot), browserSave(1)},
        false, SaveLoadMode::Save);
    EXPECT_EQ(browserSlots(saves), (std::vector<uint32_t> {5}));
    auto load = detail::prepareSaveBrowserEntries(
        {browserSave(5), browserSave(kAreaCheckpointSlot)},
        false, SaveLoadMode::LoadFromInGame);
    EXPECT_EQ(browserSlots(load), (std::vector<uint32_t> {5, kAreaCheckpointSlot}));
}

TEST(SaveBrowserOrdering, k2_load_orders_all_rows_by_persisted_timestamp_newest_first) {
    auto saves = detail::prepareSaveBrowserEntries(
        {browserSave(19, 0, 500), browserSave(1, 0, 450), browserSave(7, 0, 300),
         browserSave(0, 0, 350), browserSave(3, 0, 100)},
        true, SaveLoadMode::LoadFromInGame);

    EXPECT_EQ(browserSlots(saves), (std::vector<uint32_t> {19, 1, 0, 7, 3}));
}

TEST(SaveBrowserOrdering, k2_save_omits_reserved_slots_and_places_newest_manual_first) {
    auto saves = detail::prepareSaveBrowserEntries(
        {browserSave(19, 0, 500), browserSave(1, 0, 450), browserSave(7, 0, 300),
         browserSave(0, 0, 350), browserSave(3, 0, 100)},
        true, SaveLoadMode::Save);

    EXPECT_EQ(browserSlots(saves), (std::vector<uint32_t> {19, 7, 3}));
}

TEST(SaveBrowserOrdering, presentation_order_does_not_change_durable_or_display_identity) {
    auto older = browserSave(164, 91, 100);
    auto newer = browserSave(998, 12, 200);
    auto saves = detail::prepareSaveBrowserEntries(
        {older, newer}, true, SaveLoadMode::LoadFromMainMenu);

    ASSERT_EQ(saves.size(), 2);
    EXPECT_EQ(saves[0].slot, 998u);
    EXPECT_EQ(saves[0].displayNumber, 12u);
    EXPECT_EQ(saves[1].slot, 164u);
    EXPECT_EQ(saves[1].displayNumber, 91u);
}

TEST(SaveBrowserActivation, single_selection_has_no_controller_action_until_activated) {
    EXPECT_EQ(detail::evaluateSaveBrowserActivation(
                  SaveLoadMode::LoadFromMainMenu, false, false, false),
              detail::SaveBrowserActivation::None);
    EXPECT_EQ(detail::evaluateSaveBrowserActivation(
                  SaveLoadMode::LoadFromMainMenu, false, true, true),
              detail::SaveBrowserActivation::LoadExisting);
}

TEST(SaveBrowserActivation, save_activation_uses_name_and_overwrite_paths) {
    EXPECT_EQ(detail::evaluateSaveBrowserActivation(
                  SaveLoadMode::Save, false, false, false),
              detail::SaveBrowserActivation::SaveNew);
    EXPECT_EQ(detail::evaluateSaveBrowserActivation(
                  SaveLoadMode::Save, false, true, true),
              detail::SaveBrowserActivation::SaveExisting);
    EXPECT_EQ(detail::evaluateSaveBrowserActivation(
                  SaveLoadMode::Save, false, true, false),
              detail::SaveBrowserActivation::None);
}

TEST(SaveBrowserActivation, pending_request_suppresses_repeated_double_click_activation) {
    EXPECT_EQ(detail::evaluateSaveBrowserActivation(
                  SaveLoadMode::Save, true, false, false),
              detail::SaveBrowserActivation::None);
    EXPECT_EQ(detail::evaluateSaveBrowserActivation(
                  SaveLoadMode::Save, true, true, true),
              detail::SaveBrowserActivation::None);
    EXPECT_EQ(detail::evaluateSaveBrowserActivation(
                  SaveLoadMode::LoadFromInGame, true, true, true),
              detail::SaveBrowserActivation::None);
}

TEST(SaveBrowserActivation, load_activation_matches_in_k1_and_k2_controller_modes) {
    EXPECT_EQ(detail::evaluateSaveBrowserActivation(
                  SaveLoadMode::LoadFromMainMenu, false, true, true),
              detail::SaveBrowserActivation::LoadExisting);
    EXPECT_EQ(detail::evaluateSaveBrowserActivation(
                  SaveLoadMode::LoadFromInGame, false, true, true),
              detail::SaveBrowserActivation::LoadExisting);
}

TEST(SaveBrowserCharacters, cycles_distinct_character_names_and_returns_to_all) {
    auto a = browserSave(2); a.metadata.pcName = "A";
    auto b = browserSave(3); b.metadata.pcName = "B";
    auto a2 = browserSave(4); a2.metadata.pcName = "A";
    const std::vector<SavedGame> saves {b, a, a2};
    EXPECT_EQ((std::vector<std::string>{"A", "B"}), detail::saveBrowserCharacters(saves));
    auto current = detail::nextSaveBrowserCharacter(saves, std::nullopt);
    ASSERT_TRUE(current); EXPECT_EQ("A", *current);
    current = detail::nextSaveBrowserCharacter(saves, current);
    ASSERT_TRUE(current); EXPECT_EQ("B", *current);
    EXPECT_FALSE(detail::nextSaveBrowserCharacter(saves, current));
    EXPECT_EQ(5u, nextManualSaveSlot(saves));
    EXPECT_EQ((std::vector<uint32_t>{3, 2, 4}), browserSlots(saves));
}

TEST(SaveBrowserCharacters, empty_unknown_and_deleted_filters_do_not_hide_every_save) {
    EXPECT_FALSE(detail::nextSaveBrowserCharacter({}, std::nullopt));
    auto unnamed = browserSave(2);
    auto named = browserSave(3); named.metadata.pcName = "Other";
    const std::vector<SavedGame> saves {unnamed, named};
    auto first = detail::nextSaveBrowserCharacter(saves, std::nullopt);
    ASSERT_TRUE(first); EXPECT_TRUE(first->empty());
    EXPECT_EQ(std::optional<std::string>("Other"), detail::nextSaveBrowserCharacter(saves, first));
    EXPECT_FALSE(detail::nextSaveBrowserCharacter(saves, std::optional<std::string>("deleted")));
}

TEST(SaveBrowserCharacters, identical_names_still_have_distinct_character_groups) {
    auto a = browserSave(2); a.metadata.pcName = "Same"; a.metadata.characterId = "a";
    auto a2 = browserSave(999999); a2.metadata = a.metadata; a2.metadata.characterCheckpoint = true;
    auto b = browserSave(3); b.metadata.pcName = "Same"; b.metadata.characterId = "b";
    EXPECT_EQ((std::vector<std::string>{"id:a", "id:b"}), detail::saveBrowserCharacters({a, a2, b}));
}

TEST(CharacterCheckpoint, reuses_only_its_character_checkpoint_and_preserves_legacy_and_other_heroes) {
    auto legacy = browserSave(kAreaCheckpointSlot);
    auto a = browserSave(kAreaCheckpointSlot - 1); a.metadata.characterCheckpoint = true; a.metadata.characterId = "a";
    a.metadata.pcName = "Same";
    auto b = browserSave(2); b.metadata.pcName = "Same"; b.metadata.characterId = "b";
    const std::vector<SavedGame> saves {legacy, a, b};
    EXPECT_EQ(std::optional<uint32_t>(a.slot), chooseCharacterCheckpointSlot(saves, "a"));
    EXPECT_EQ(std::optional<uint32_t>(kAreaCheckpointSlot - 2), chooseCharacterCheckpointSlot(saves, "b"));
    EXPECT_FALSE(chooseCharacterCheckpointSlot(saves, ""));
    EXPECT_EQ(nullptr, findCharacterCheckpoint(saves, "b"));
    EXPECT_EQ(3u, nextManualSaveSlot(saves));
    auto visible = detail::prepareSaveBrowserEntries(saves, true, SaveLoadMode::Save);
    EXPECT_EQ((std::vector<uint32_t>{2}), browserSlots(visible));
    EXPECT_EQ("Checkpoint", saveGameNumberLabel(a));
}

TEST(CharacterCheckpoint, identity_is_stable_in_save_metadata_but_new_games_get_new_identities) {
    auto &engine = testEngine();
    StubConsole console;
    Game first(GameID::TSL, "", engine.options(), engine.services(), console);
    prepareSaveCharacterIdentity(first, true);
    auto id = saveCharacterIdentity(first);
    ASSERT_EQ(32u, id.size());
    auto checkpoint = first.saveResourceShadows().find({SaveResourceKind::Nfo, {}})->cloneForMerge();
    EXPECT_TRUE(resource::parseNFO(*checkpoint).characterCheckpoint);
    EXPECT_EQ(id, resource::parseNFO(*checkpoint).characterId);
    prepareSaveCharacterIdentity(first, false);
    EXPECT_EQ(id, saveCharacterIdentity(first));
    EXPECT_FALSE(resource::parseNFO(first.saveResourceShadows().find({SaveResourceKind::Nfo, {}})->record()).characterCheckpoint);
    Game loaded(GameID::TSL, "", engine.options(), engine.services(), console);
    loaded.captureSaveResourceShadow({SaveResourceKind::Nfo, {}}, *checkpoint);
    prepareSaveCharacterIdentity(loaded, true);
    EXPECT_EQ(id, saveCharacterIdentity(loaded));
    Game fresh(GameID::TSL, "", engine.options(), engine.services(), console);
    prepareSaveCharacterIdentity(fresh, true);
    EXPECT_NE(id, saveCharacterIdentity(fresh));
}

TEST(CharacterCheckpoint, loading_the_same_legacy_slot_reuses_its_import_identity_without_writing_it) {
    auto &engine = testEngine();
    StubConsole console;
    auto record = Gff::Builder().field(Gff::Field::newCExoString("PCNAME", "Same")).build();
    std::optional<SaveSlotDescriptor> slot = SaveSlotDescriptor {"legacy/saves/000002 - Game1", "legacy/saves/000002 - Game1/SAVEGAME.sav"};
    EXPECT_CALL(engine.resourceModule().director(), saveSlotDescriptor())
        .WillRepeatedly(testing::Invoke([&]() { return slot; }));
    Game first(GameID::TSL, "", engine.options(), engine.services(), console);
    first.captureSaveResourceShadow({SaveResourceKind::Nfo, {}}, *record);
    prepareSaveCharacterIdentity(first, true);
    Game reopened(GameID::TSL, "", engine.options(), engine.services(), console);
    reopened.captureSaveResourceShadow({SaveResourceKind::Nfo, {}}, *record);
    prepareSaveCharacterIdentity(reopened, true);
    EXPECT_EQ(saveCharacterIdentity(first), saveCharacterIdentity(reopened));
    EXPECT_FALSE(record->has("FB_CHARACTER_ID"));
    slot = SaveSlotDescriptor {"legacy/saves/000003 - Game2", "legacy/saves/000003 - Game2/SAVEGAME.sav"};
    Game other(GameID::TSL, "", engine.options(), engine.services(), console);
    other.captureSaveResourceShadow({SaveResourceKind::Nfo, {}}, *record);
    prepareSaveCharacterIdentity(other, true);
    EXPECT_NE(saveCharacterIdentity(first), saveCharacterIdentity(other));
}
