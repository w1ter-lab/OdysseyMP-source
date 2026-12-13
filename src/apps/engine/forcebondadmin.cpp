#ifdef _MSC_VER
#pragma execution_character_set("utf-8")
#endif

/* Copyright (c) 2026 OdysseyMP contributors. GPL-3.0-or-later. */
#include "engine.h"
#include "imgui.h"
#include "reone/game/coopsession.h"
#include "reone/game/object/creature.h"
#include "reone/game/object/door.h"
#include "reone/game/object/area.h"
#include "reone/game/object/module.h"
#include "reone/resource/container/keybif.h"
#include "reone/resource/provider/gffs.h"
#include "reone/resource/strings.h"
#include "reone/resource/provider/2das.h"
#include "reone/resource/2da.h"
#include <boost/algorithm/string.hpp>

namespace reone {

static int recordedDoorSide(const game::Door &door) {
    if (door.isClosing()) return 0;
    if (door.isOpening()) return door.openSide();
    return door.state() == game::DoorState::Closed ? 0 : door.openSide();
}

void Engine::updateForceBondTake(float dt) {
    auto actor = _takeActor.lock();
    if (!actor || !_game || _game->module() != _takeModule.lock() ||
        !actor->isRuntimeLive() || actor->isDead() || _game->party().getLeader() != actor) {
        _takeState = TakeState::Idle;
        _takeFrames.clear();
        return;
    }
    if (_takeState == TakeState::Idle) return;

    const bool playing = _takeState == TakeState::Playing;
    const auto expectedCamera = playing ? game::CameraType::FirstPerson : game::CameraType::ThirdPerson;
    if (!forceBondAdminAvailable() || _game->cameraType() != expectedCamera) {
        if (playing) actor->setMovementType(game::Creature::MovementType::None);
        _takeState = TakeState::Idle;
        return;
    }
    _takeTime += dt;
    if (!playing) {
        for (const auto &object : _game->module()->area()->getObjectsByType(game::ObjectType::Door)) {
            auto entry = _takeDoors.find(object->id());
            if (entry == _takeDoors.end()) continue;
            const int side = recordedDoorSide(static_cast<const game::Door &>(*object));
            if (side != entry->second.last) {
                entry->second.last = side;
                _takeDoorCues.push_back({_takeTime, object->id(), side});
            }
        }
        if (_takeTime - _takeFrames.back().time >= 1.0f / 30.0f) {
            _takeFrames.push_back({_takeTime, actor->position(), actor->getFacing(), static_cast<int>(actor->movementType())});
        }
        if (_takeTime >= 60.0f) _takeState = TakeState::Idle;
        return;
    }
    while (_takeDoorCue < _takeDoorCues.size() && _takeDoorCues[_takeDoorCue].time <= _takeTime) {
        const auto &cue = _takeDoorCues[_takeDoorCue++];
        if (auto door = _game->getObjectById<game::Door>(cue.id); door && door->isRuntimeLive()) {
            door->applyReplayPose(cue.side, true);
        }
    }
    while (_takeFrame + 1 < _takeFrames.size() && _takeFrames[_takeFrame + 1].time <= _takeTime) {
        ++_takeFrame;
    }
    const auto &frame = _takeFrames[_takeFrame];
    if (_takeFrame + 1 == _takeFrames.size()) {
        actor->setPosition(frame.position);
        actor->setFacing(frame.facing);
        actor->setMovementType(game::Creature::MovementType::None);
        if (_takeDoorCue == _takeDoorCues.size()) _takeState = TakeState::Idle;
        return;
    }
    const auto &next = _takeFrames[_takeFrame + 1];
    const float blend = std::clamp((_takeTime - frame.time) / (next.time - frame.time), 0.0f, 1.0f);
    actor->setPosition(glm::mix(frame.position, next.position, blend));
    actor->setFacing(frame.facing + std::remainder(next.facing - frame.facing, glm::two_pi<float>()) * blend);
    actor->setMovementType(static_cast<game::Creature::MovementType>(frame.movement));
}

bool Engine::forceBondAdminAvailable() const {
    return _options.forceBondDebugMenu && _game && _game->coop() &&
           _game->coop()->isHost() && _game->module() &&
           _game->currentScreen() == game::Game::Screen::InGame &&
           (_game->cameraType() == game::CameraType::ThirdPerson ||
            _game->cameraType() == game::CameraType::FirstPerson) &&
           !_game->isMoviePlaying() && !_game->chatInput().isOpen();
}

void Engine::renderForceBondAdmin() {
    const auto *language = std::getenv("FORCEBOND_GAME_LANGUAGE");
    const bool russian = language && std::string_view(language) == "ru";
    auto tr = [russian](const char *english, const char *russianText) {
        return russian ? russianText : english;
    };
    if (!_forceBondAdminOpen) return;
    if (!forceBondAdminAvailable()) {
        _forceBondAdminOpen = false;
        return;
    }
    const auto display = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowSize(ImVec2(std::min(820.0f, display.x - 40), std::min(680.0f, display.y - 40)), ImGuiCond_Always);
    ImGui::SetNextWindowPos(ImVec2((display.x - std::min(820.0f, display.x - 40)) * .5f, 20), ImGuiCond_Appearing);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(.025f, .065f, .07f, .98f));
    ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(.06f, .28f, .27f, 1));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(.06f, .25f, .24f, 1));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(.08f, .43f, .39f, 1));
    ImGui::PushStyleColor(ImGuiCol_TitleBgActive, ImVec4(.035f, .17f, .17f, 1));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(.035f, .12f, .13f, 1));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20, 18));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10, 7));
    if (ImGui::Begin(tr("FORCE BOND / HOST DEBUG", "FORCE BOND / ИНСТРУМЕНТЫ ХОСТА"), &_forceBondAdminOpen, ImGuiWindowFlags_NoCollapse)) {
        ImGui::TextUnformatted(tr("F7 or Escape to close. World simulation continues.", "F7 или Esc — закрыть меню. Игра продолжается."));
        if (ImGui::BeginTabBar("Tools")) {
            if (ImGui::BeginTabItem(tr("Recording", "Съёмка"))) {
                const bool freecam = _game->cameraType() == game::CameraType::FirstPerson;
                if (ImGui::Button(freecam ? tr("Exit Freecam", "Выйти из свободной камеры") : tr("Enter Freecam", "Включить свободную камеру"))) {
                    _game->toggleRecordingCamera();
                    _forceBondAdminOpen = false;
                }
                ImGui::TextUnformatted(tr("Freecam: WASD / QZ, mouse to look. F7 to return.", "WASD / QZ — движение, мышь — обзор. F7 — меню."));
                auto actor = _game->party().getLeader();
                if (_takeState != TakeState::Idle) {
                    if (ImGui::Button(_takeState == TakeState::Recording ? tr("Stop recording", "Остановить запись") : tr("Stop replay", "Остановить повтор"))) {
                        if (_takeState == TakeState::Playing && actor) actor->setMovementType(game::Creature::MovementType::None);
                        _takeState = TakeState::Idle;
                    }
                } else {
                    ImGui::BeginDisabled(freecam || !actor || actor->isDead());
                    if (ImGui::Button(tr("Record movement", "Записать движение"))) {
                        _takeActor = actor;
                        _takeModule = _game->module();
                        _takeDoors.clear();
                        _takeDoorCues.clear();
                        for (const auto &object : _game->module()->area()->getObjectsByType(game::ObjectType::Door)) {
                            const int side = recordedDoorSide(static_cast<const game::Door &>(*object));
                            _takeDoors.emplace(object->id(), RecordedDoor {side, side});
                        }
                        _takeFrames = {{0.0f, actor->position(), actor->getFacing(), static_cast<int>(actor->movementType())}};
                        _takeTime = 0.0f;
                        _takeState = TakeState::Recording;
                        _forceBondAdminOpen = false;
                    }
                    ImGui::EndDisabled();
                    ImGui::BeginDisabled(_takeFrames.size() < 2);
                    if (ImGui::Button(tr("Replay in Freecam", "Повтор со свободной камерой"))) {
                        if (!freecam) _game->toggleRecordingCamera();
                        _takeTime = 0.0f;
                        _takeFrame = 0;
                        _takeDoorCue = 0;
                        for (const auto &[id, pose] : _takeDoors) {
                            if (std::none_of(_takeDoorCues.begin(), _takeDoorCues.end(),
                                             [id](const DoorCue &cue) { return cue.id == id; })) continue;
                            if (auto door = _game->getObjectById<game::Door>(id); door && door->isRuntimeLive()) {
                                door->applyReplayPose(pose.initial, false);
                            }
                        }
                        _takeState = TakeState::Playing;
                        _forceBondAdminOpen = false;
                    }
                    ImGui::EndDisabled();
                }
                if (!_takeFrames.empty()) ImGui::Text(tr("Take: %.1f s", "Дубль: %.1f с"), _takeFrames.back().time);
                ImGui::TextWrapped(tr("Record walking, running and turns for up to 60 seconds. Replay moves your character along the recorded route. Use a clear route outside combat.", "Запись ходьбы, бега и поворотов до 60 секунд. Для повтора выбирайте свободный маршрут вне боя."));
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(tr("Party and items", "Группа и предметы"))) {
                auto &party = _game->party();
                std::shared_ptr<game::Creature> target;
                std::vector<std::shared_ptr<game::Creature>> actors;
                for (int i = 0; i < party.getSize(); ++i) if (auto member = party.getMember(i)) actors.push_back(member);
                for (const auto &presence : _game->coop()->presences()) {
                    auto member = std::dynamic_pointer_cast<game::Creature>(presence.object);
                    if (member && std::none_of(actors.begin(), actors.end(), [&](const auto &p) { return p->id() == member->id(); })) actors.push_back(member);
                }
                for (const auto &member : actors) {
                    if (!_forceBondAdminTarget) _forceBondAdminTarget = member->id();
                    bool selected = _forceBondAdminTarget == member->id();
                    ImGui::PushID(static_cast<int>(member->id()));
                    if (ImGui::Selectable(member->name().c_str(), selected)) {
                        _forceBondAdminTarget = member->id();
                        selected = true;
                    }
                    ImGui::PopID();
                    if (selected) target = member;
                }
                if (!target) _forceBondAdminTarget = 0; // never keep an object pointer across loads
                ImGui::Separator();
                if (target && !target->isDead()) {
                    bool immortal = target->immortal();
                    if (ImGui::Checkbox(tr("God Mode for selected character", "Бессмертие выбранного персонажа"), &immortal)) {
                        target->setImmortal(immortal);
                    }
                }
                ImGui::InputInt(tr("Amount", "Количество"), &_forceBondAdminAmount);
                _forceBondAdminAmount = std::clamp(_forceBondAdminAmount, 1, 100000);
                try {
                    if (ImGui::Button(tr("Restore health and Force", "Восстановить здоровье и Силу")) && target) {
                        if (target->isDead()) {
                            _forceBondAdminMessage = tr("Fallen characters recover through the party recovery system.", "Павшие персонажи встают после боя.");
                        } else {
                            target->setCurrentHitPoints(target->maxHitPoints());
                            target->setCurrentForcePoints(target->maxForcePoints());
                            _forceBondAdminMessage = tr("Character restored.", "Персонаж восстановлен.");
                        }
                    }
                    if (ImGui::Button(tr("Give XP to selected character", "Выдать опыт")) && target) {
                        target->giveXP(_forceBondAdminAmount);
                        _forceBondAdminMessage = tr("XP granted.", "Опыт выдан.");
                    }
                    ImGui::Separator();
                    ImGui::TextUnformatted(tr("ITEM CATALOG", "КАТАЛОГ ПРЕДМЕТОВ"));
                    struct ItemEntry { std::string resource, name, category; };
                    static std::vector<ItemEntry> catalog;
                    static bool loaded = false;
                    static char search[128] {};
                    static int selectedItem = -1;
                    if (!loaded) {
                        resource::KeyBifResourceContainer key(_options.game.path / "chitin.key");
                        key.init();
                        for (const auto &id : key.resourceIds()) {
                            if (id.type != resource::ResType::Uti) continue;
                            try {
                                auto gff = _services->resource.gffs.get(id.resRef.value(), resource::ResType::Uti);
                                if (!gff) continue;
                                resource::LocString name;
                                gff->readLocString(name, "LocalizedName", _services->resource.strings);
                                if (name.str().find('<') != std::string::npos) continue;
                                std::string category;
                                if (auto table = _services->resource.twoDas.get("baseitems"))
                                    category = table->getString(gff->getInt("BaseItem"), "label");
                                catalog.push_back({id.resRef.value(), name.str().empty() ? id.resRef.value() : name.str(), category});
                            } catch (const std::exception &) { /* skip invalid templates, never fabricate an item */ }
                        }
                        std::sort(catalog.begin(), catalog.end(), [](const auto &a, const auto &b) { return a.name < b.name; });
                        loaded = true;
                    }
                    ImGui::SetNextItemWidth(-1);
                    ImGui::InputTextWithHint("##item-search", tr("Search item name, category or template...", "Поиск по названию, категории или шаблону…"), search, sizeof(search));
                    if (ImGui::BeginChild("item-list", ImVec2(0, 205), true)) {
                        for (size_t i = 0; i < catalog.size(); ++i) {
                            const auto &item = catalog[i];
                            if (*search && !boost::icontains(item.name + " " + item.resource + " " + item.category, search)) continue;
                            ImGui::PushID(static_cast<int>(i));
                            if (ImGui::Selectable(item.name.c_str(), selectedItem == static_cast<int>(i))) selectedItem = static_cast<int>(i);
                            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s | %s", item.category.c_str(), item.resource.c_str());
                            ImGui::PopID();
                        }
                    }
                    ImGui::EndChild();
                    if (selectedItem >= 0 && selectedItem < static_cast<int>(catalog.size())) {
                        ImGui::TextWrapped(tr("Selected: %s", "Выбрано: %s"), catalog[selectedItem].name.c_str());
                        if (ImGui::Button(tr("Give selected item", "Выдать предмет")) && target) {
                            party.sharedInventoryReceiver(target)->addItem(catalog[selectedItem].resource, 1);
                            _forceBondAdminMessage = std::string(tr("Item granted: ", "Предмет выдан: ")) + catalog[selectedItem].name;
                        }
                    } else ImGui::TextDisabled(tr("Select an item from the catalog.", "Выберите предмет из каталога."));
                    if (ImGui::Button(tr("Give credits to party", "Выдать кредиты группе"))) {
                        party.giveGold(_forceBondAdminAmount);
                        _forceBondAdminMessage = tr("Party credits granted.", "Кредиты выданы.");
                    }
                } catch (const std::exception &e) {
                    _forceBondAdminMessage = e.what();
                }
                ImGui::TextWrapped("%s", _forceBondAdminMessage.c_str());
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(6);
}
} // namespace reone
