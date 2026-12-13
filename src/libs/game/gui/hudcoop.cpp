/* Copyright (c) 2026 The reone project contributors */

// Co-op name tags above each player's character, and presentation-only HUD
// on-demand portraits for Story and Story+ partners. Text and flat
// quads in the engine's HUD font plus the creature's own portrait texture, so
// the K1 and K2 layouts share it and it adds nothing to the party table.

#include "reone/game/gui/hud.h"

#include "reone/game/coopsession.h"
#include "reone/game/game.h"
#include "reone/game/hudfont.h"
#include "reone/game/object/area.h"
#include "reone/game/object/camera.h"
#include "reone/game/object/creature.h"
#include "reone/game/object/module.h"
#include "reone/game/party.h"
#include "reone/net/steamtransport.h"
#include "reone/graphics/camera.h"
#include "reone/graphics/context.h"
#include "reone/graphics/font.h"
#include "reone/graphics/mesh.h"
#include "reone/graphics/meshregistry.h"
#include "reone/graphics/shaderregistry.h"
#include "reone/graphics/texture.h"
#include "reone/graphics/uniforms.h"
#include "reone/resource/provider/fonts.h"
#include "reone/scene/node/camera.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include <glm/gtc/matrix_transform.hpp>

using namespace reone::graphics;

namespace reone {

namespace game {

namespace {

void fillRect(ServicesView &services, glm::vec2 position, glm::vec2 size, glm::vec4 color) {
    glm::mat4 transform(1.0f);
    transform = glm::translate(transform, glm::vec3(position.x, position.y, 0.0f));
    transform = glm::scale(transform, glm::vec3(size.x, size.y, 1.0f));
    services.graphics.uniforms.setLocals([transform, color](auto &locals) {
        locals.reset();
        locals.model = transform;
        locals.color = color;
    });
    services.graphics.context.useProgram(services.graphics.shaderRegistry.get(ShaderProgramId::mvpColor));
    services.graphics.meshRegistry.get(MeshName::quad).draw(services.graphics.statistic);
}

glm::vec3 tint(uint8_t index) {
    auto c = chatColour(index);
    return glm::vec3(c.r, c.g, c.b);
}

} // namespace

bool HUD::coopOverlaysShown() const {
    auto *coop = _game.coop();
    if (!coop) {
        return false;
    }
    // Hidden in conversations, cutscenes (a scripted camera), movies and minigames.
    if (_game.currentScreen() != Game::Screen::InGame || _game.isMoviePlaying() || _game.miniGame()) {
        return false;
    }
    auto camera = _game.cameraType();
    return camera == CameraType::ThirdPerson || camera == CameraType::FirstPerson;
}

input::KeyCode HUD::rosterKey() const {
    using input::KeyCode;
    for (auto key : {KeyCode::F3, KeyCode::F2, KeyCode::F11}) {
        if (!_game.keymap().actionFor(key)) return key;
    }
    return KeyCode::Unknown;
}

void HUD::cancelRosterPress() {
    _rosterHeld = input::KeyCode::Unknown;
    _rosterDown = _rosterTap = {};
    if (!_rosterPinned) _coopPortraits.clear();
}

bool HUD::handleRosterKey(const input::Event &event) {
    using namespace std::chrono;
    constexpr auto window = milliseconds(350);
    const auto now = steady_clock::now();
    const auto key = event.key.code;
    if (key == input::KeyCode::Unknown) return false;
    if (event.type == input::EventType::KeyUp) {
        if (_rosterHeld != key) return false;
        const bool tap = !_rosterPinned && coopOverlaysShown() && now - _rosterDown <= window;
        cancelRosterPress();
        if (tap) _rosterTap = now;
        return true;
    }
    if (event.type != input::EventType::KeyDown || key != rosterKey() || !coopOverlaysShown()) return false;
    if (event.key.repeat || _rosterHeld == key) return true;
    if (_rosterPinned) {
        _rosterPinned = false;
        cancelRosterPress();
        return true;
    }
    _rosterHeld = key;
    _rosterDown = now;
    _rosterPinned = _rosterTap != steady_clock::time_point{} && now - _rosterTap <= window;
    _rosterTap = {};
    return true;
}

void HUD::renderCoopNameTags() {
    _coopPortraits.clear();
    if (!coopOverlaysShown()) {
        return;
    }
    auto *coop = _game.coop();
    auto presences = coop->presences();
    if (presences.empty() && !coop->isClient()) {
        return;
    }
    const auto &options = _game.options().graphics;
    std::string fontResRef(hudFontResRef(_game.isTSL(), options.width));
    if (!_guestListFont) {
        _guestListFont = _services.resource.fonts.get("fb_cyrillic");
        if (!_guestListFont) _guestListFont = _services.resource.fonts.get(fontResRef);
    }
    if (!_guestListFont) {
        return;
    }
    auto &font = *_guestListFont;
    float scale = std::min(options.width / 800.0f, options.height / 600.0f) * options.guiScale * options.guiTextScale;
    _services.graphics.uniforms.setGlobals([&options](auto &globals) {
        globals.reset();
        globals.projection = glm::ortho(0.0f, static_cast<float>(options.width), static_cast<float>(options.height), 0.0f, 0.0f, 100.0f);
        globals.projectionInv = glm::inverse(globals.projection);
    });


    std::shared_ptr<graphics::Camera> graphicsCamera;
    if (auto camera = _game.getActiveCamera()) {
        if (auto node = camera->cameraSceneNode()) {
            graphicsCamera = node->camera();
        }
    }
    _services.graphics.context.withBlendMode(BlendMode::Normal, [&]() {
        if (!graphicsCamera || !_game.coopNameTags()) {
            return;
        }
        glm::vec4 viewport(0.0f, 0.0f, 1.0f, 1.0f);
        float pad = 4.0f * scale;
        float lineHeight = font.height() * scale * 1.2f;
        const auto voiceLabels = net::steamVoiceLabels();
        for (const auto &presence : presences) {
            const auto &creature = *presence.object;
            if (!creature.visible() || creature.isDead()) {
                continue;
            }
            glm::vec3 position = creature.position() + glm::vec3(0.0f, 0.0f, 1.9f);
            if (glm::dot(graphicsCamera->forward(), position - graphicsCamera->position()) <= 0.0f ||
                glm::distance(graphicsCamera->position(), position) > 40.0f) {
                continue;
            }
            glm::vec3 p = glm::project(position, graphicsCamera->view(), graphicsCamera->projection(), viewport);
            float x = p.x * options.width;
            float y = (1.0f - p.y) * options.height;
            bool speaking = std::any_of(voiceLabels.begin(), voiceLabels.end(), [&](const std::string &label) {
                if (presence.own) return label.find("MIC ACTIVE") != std::string::npos || label.find("MIC LOCKED") != std::string::npos;
                const std::string suffix = " · speaking";
                if (label.size() <= suffix.size() || label.compare(label.size() - suffix.size(), suffix.size(), suffix) != 0) return false;
                auto speaker = label.substr(0, label.size() - suffix.size());
                auto tail = " (" + speaker + ")";
                return presence.name == speaker || (presence.name.size() >= tail.size() && presence.name.compare(presence.name.size() - tail.size(), tail.size(), tail) == 0);
            });
            if (speaking) {
                const glm::vec4 micColor(0.2f, 0.95f, 0.75f, 1.0f);
                const float micY = y - lineHeight * 0.5f - 17.0f * scale;
                fillRect(_services, {x - 2.0f * scale, micY}, {4.0f * scale, 8.0f * scale}, micColor);
                fillRect(_services, {x - 5.0f * scale, micY + 5.0f * scale}, {scale, 6.0f * scale}, micColor);
                fillRect(_services, {x + 4.0f * scale, micY + 5.0f * scale}, {scale, 6.0f * scale}, micColor);
                fillRect(_services, {x - 5.0f * scale, micY + 10.0f * scale}, {10.0f * scale, scale}, micColor);
                fillRect(_services, {x - scale, micY + 11.0f * scale}, {2.0f * scale, 3.0f * scale}, micColor);
                fillRect(_services, {x - 3.0f * scale, micY + 14.0f * scale}, {6.0f * scale, scale}, micColor);
            }
            float width = font.measure(presence.name, scale);
            fillRect(_services, {x - width * 0.5f - pad, y - lineHeight * 0.5f}, {width + 2.0f * pad, lineHeight}, glm::vec4(0.025f, 0.075f, 0.08f, 0.88f));
            fillRect(_services, {x - width * 0.5f - pad, y + lineHeight * 0.5f - scale}, {width + 2.0f * pad, scale}, glm::vec4(tint(presence.colour), 0.85f));
            font.render(presence.name, glm::vec3(x, y, 0.0f), glm::vec4(tint(presence.colour), 1.0f), TextGravity::CenterCenter, scale);
        }
    });

    std::vector<PortraitSource> sources;
    for (const auto &presence : presences) {
        if (!presence.own) {
            if (auto creature = std::dynamic_pointer_cast<Creature>(presence.object)) {
                sources.push_back({std::move(creature), presence.name, presence.colour});
            }
        }
    }
    renderCoopPortraits(sources, scale);
}

void HUD::renderCoopPortraits(const std::vector<PortraitSource> &sources, float scale) {
    if (sources.empty()) {
        _rosterPinned = false;
        cancelRosterPress();
        return;
    }
    const auto key = rosterKey();
    if (key == input::KeyCode::Unknown) return;
    scale = std::max(scale, 0.75f); // keep player names legible at small window sizes
    const auto &options = _game.options().graphics;
    auto &font = *_guestListFont;
    float right = static_cast<float>(options.width) - 12.0f * scale;
    float top = 12.0f * scale;
    if (_controls.LBL_MAPVIEW) {
        const auto &extent = _controls.LBL_MAPVIEW->extent();
        right = static_cast<float>(_gui->controlOffset().x + extent.left + extent.width);
        top = static_cast<float>(_gui->controlOffset().y + extent.top + extent.height) + 8.0f * scale;
    }
    // Reserve the bottom action bar even at seven guests and large UI scales.
    const float available = options.height * 0.86f - top;
    if (available <= 0.0f) return;
    scale = std::min(scale, available / (66.0f * sources.size() + font.height() + 18.0f));
    const float size = 48.0f * scale;
    const float cardWidth = 192.0f * scale;
    const float pad = 6.0f * scale;
    const float gap = 6.0f * scale;
    float x = std::max(pad, right - cardWidth + pad);
    const auto *language = std::getenv("FORCEBOND_GAME_LANGUAGE");
    const bool ru = language && std::string_view(language) == "ru";
    const auto button = keyName(key);
    const bool show = _rosterPinned || _rosterHeld == key;
    const auto hint = _rosterPinned ? button + (ru ? u8" — скрыть" : " — hide")
        : show ? (ru ? u8"Дважды " : "Double-tap ") + button + (ru ? u8" — закрепить" : " to pin")
               : (ru ? u8"Зажмите " : "Hold ") + button + (ru ? u8" — ОЗ группы" : " for party HP");
    const float hintScale = std::min(scale, (cardWidth - 2 * pad) / std::max(1.0f, float(font.measure(hint, 1.0f))));
    const float hintHeight = font.height() * hintScale + pad * 2;
    const float hintWidth = font.measure(hint, hintScale) + pad * 2;
    _services.graphics.context.withBlendMode(BlendMode::Normal, [&]() {
        fillRect(_services, {x - pad, top}, {hintWidth, hintHeight}, glm::vec4(0.02f, 0.07f, 0.08f, 0.82f));
        font.render(hint, {x, top + pad, 0.0f}, glm::vec4(0.65f, 0.95f, 0.88f, 1.0f), TextGravity::RightBottom, hintScale);
    });
    if (!show) return;
    top += hintHeight + gap;
    float y = top + pad;
    for (const auto &presence : sources) {
        const auto &creature = presence.creature;
        _coopPortraits.push_back({creature, glm::vec4(x - pad, y - pad, cardWidth, size + 2.0f * pad)});
        auto status = memberStatus(_services.resource.twoDas, *creature);
        float share = creature->maxHitPoints() > 0 ? std::clamp(static_cast<float>(creature->currentHitPoints()) / creature->maxHitPoints(), 0.0f, 1.0f) : 0.0f;
        bool selected = _game.module() && _game.module()->area() && _game.module()->area()->selectedObject() == creature;
        glm::vec3 colour = tint(presence.colour);
        _services.graphics.context.withBlendMode(BlendMode::Normal, [&]() {
            fillRect(_services, {x - pad, y - pad}, {cardWidth, size + 2.0f * pad}, glm::vec4(0.025f, 0.075f, 0.08f, 0.92f));
            fillRect(_services, {x - pad, y - pad}, {cardWidth, scale}, glm::vec4(0.25f, 0.55f, 0.5f, 0.9f));
            fillRect(_services, {x - pad, y - pad}, {32.0f * scale, scale}, glm::vec4(0.8f, 0.65f, 0.35f, 1.0f));
            // Frame in the player's colour (white when selected), then the portrait.
            float frame = (selected ? 3.0f : 2.0f) * scale;
            fillRect(_services, {x - frame, y - frame}, {size + 2.0f * frame, size + 2.0f * frame}, selected ? glm::vec4(1.0f) : glm::vec4(colour, 1.0f));
            fillRect(_services, {x, y}, {size, size}, glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
            if (auto portrait = creature->portrait()) {
                _services.graphics.context.bindTexture(*portrait);
                glm::mat4 transform(1.0f);
                transform = glm::translate(transform, glm::vec3(x, y, 0.0f));
                transform = glm::scale(transform, glm::vec3(size, size, 1.0f));
                _services.graphics.uniforms.setLocals([transform](auto &locals) {
                    locals.reset();
                    locals.model = transform;
                });
                _services.graphics.context.useProgram(_services.graphics.shaderRegistry.get(ShaderProgramId::mvpTexture));
                _services.graphics.meshRegistry.get(MeshName::quad).draw(_services.graphics.statistic);
            }
            // Status markers: down darkens it red; chips for cannot-act, effects and combat.
            if (status.down) {
                fillRect(_services, {x, y}, {size, size}, glm::vec4(0.6f, 0.0f, 0.0f, 0.55f));
            }
            float chip = 8.0f * scale;
            if (status.debilitated) {
                fillRect(_services, {x, y}, {chip, chip}, glm::vec4(1.0f, 0.85f, 0.2f, 1.0f));
            }
            if (status.helped) {
                fillRect(_services, {x + size - chip, y}, {chip, chip}, glm::vec4(0.3f, 0.8f, 1.0f, 1.0f));
            }
            if (status.hindered) {
                fillRect(_services, {x + size - chip, y + chip + scale}, {chip, chip}, glm::vec4(1.0f, 0.3f, 0.3f, 1.0f));
            }
            if (creature->isInCombat()) {
                fillRect(_services, {x, y + size - chip}, {chip, chip}, glm::vec4(1.0f, 0.5f, 0.1f, 1.0f));
            }
            // Compact name, health text and bar to the right of the portrait.
            float textX = x + size + 10.0f * scale;
            float textWidth = cardWidth - size - 3.0f * pad - 10.0f * scale;
            float barTop = y + size - scale;
            float barHeight = 3.0f * scale;
            glm::vec4 bar = share > 0.5f ? glm::vec4(0.2f, 0.82f, 0.7f, 1.0f) : share > 0.25f ? glm::vec4(0.95f, 0.8f, 0.2f, 1.0f) : glm::vec4(0.9f, 0.25f, 0.2f, 1.0f);
            fillRect(_services, {textX, barTop}, {textWidth, barHeight}, glm::vec4(0.0f, 0.0f, 0.0f, 0.7f));
            fillRect(_services, {textX, barTop}, {textWidth * share, barHeight}, bar);
            std::string label = presence.name;
            if (font.measure(label, scale) > textWidth) {
                while (!label.empty() && font.measure(label + "...", scale) > textWidth) {
                    size_t last = label.size() - 1;
                    while (last > 0 && (static_cast<unsigned char>(label[last]) & 0xc0) == 0x80) --last;
                    label.erase(last);
                }
                label += "...";
            }
            font.render(label, glm::vec3(textX, y + 4.0f * scale, 0.0f), glm::vec4(colour, 1.0f), TextGravity::RightBottom, scale);
            std::string health = std::to_string(std::max(0, creature->currentHitPoints())) + "/" + std::to_string(creature->maxHitPoints()) + " HP";
            font.render(health, glm::vec3(textX, y + font.height() * scale + 10.0f * scale, 0.0f), glm::vec4(0.85f, 0.84f, 0.7f, 1.0f), TextGravity::RightBottom, scale);
        });
        y += size + gap + 2.0f * pad;
    }
}

bool HUD::handleCoopPortraitClick(const input::Event &event) {
    if (event.type != input::EventType::MouseButtonDown || event.button.button != input::MouseButton::Left || _coopPortraits.empty()) {
        return false;
    }
    auto module = _game.module();
    if (!module || !module->area()) {
        return false;
    }
    for (const auto &entry : _coopPortraits) {
        const auto &r = entry.rect;
        if (event.button.x >= r.x && event.button.x <= r.x + r.z && event.button.y >= r.y && event.button.y <= r.y + r.w) {
            // Selecting it targets it like any creature clicked in the world.
            module->area()->selectObject(entry.creature);
            return true;
        }
    }
    return false;
}

} // namespace game

} // namespace reone
