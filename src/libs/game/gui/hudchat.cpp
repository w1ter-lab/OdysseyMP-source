#ifdef _MSC_VER
#pragma execution_character_set("utf-8")
#endif

/* Copyright (c) 2026 The reone project contributors */

// Co-op chat overlay and ping markers on the in-game HUD (coopchatui.h).
// Text and flat quads only, in the engine's HUD font, so the K1 and K2
// layouts share it and it carries no layout's art.

#include "reone/game/gui/hud.h"
#include "reone/net/steamtransport.h"

#include "reone/game/coopsession.h"
#include "reone/game/game.h"
#include "reone/game/hudfont.h"
#include "reone/game/object/camera.h"
#include "reone/game/object/creature.h"
#include "reone/graphics/camera.h"
#include "reone/graphics/context.h"
#include "reone/graphics/font.h"
#include "reone/graphics/mesh.h"
#include "reone/graphics/meshregistry.h"
#include "reone/graphics/shaderregistry.h"
#include "reone/graphics/uniforms.h"
#include "reone/resource/provider/fonts.h"
#include "reone/scene/node/camera.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

using namespace reone::graphics;

namespace reone {

namespace game {

namespace {

void drawRect(ServicesView &services, glm::vec2 position, glm::vec2 size, glm::vec4 color) {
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

glm::vec3 colourOf(uint8_t index) {
    auto c = chatColour(index);
    return glm::vec3(c.r, c.g, c.b);
}

} // namespace

float HUD::chatOverlayBottom() const {
    // Above the lowest HUD controls on the left of the screen (K1: the
    // party/menu bar, K2: the action bar), so the line never covers them.
    const auto &options = _game.options().graphics;
    float width = static_cast<float>(options.width);
    float height = static_cast<float>(options.height);
    float bottom = height * 0.82f;
    auto &root = _gui->rootControl();
    const auto &offset = _gui->controlOffset();
    for (auto &child : root.children()) {
        auto &control = child.get();
        if (!control.isVisible()) {
            continue;
        }
        const auto &extent = control.extent();
        float left = static_cast<float>(offset.x + extent.left);
        float top = static_cast<float>(offset.y + extent.top);
        if (extent.width <= 0 || extent.height <= 0 || extent.width > width * 0.9f) {
            continue; // the full-screen frame, if any
        }
        if (left < width * 0.4f && top > height * 0.6f) {
            bottom = std::min(bottom, top);
        }
    }
    return bottom;
}

void HUD::renderCoopChat() {
    auto *coop = _game.coop();
    if (!coop) {
        return;
    }
    const auto &input = _game.chatInput();
    double now = coop->chatNow();
    auto lines = coop->chatLog().visible(now);
    auto pings = coop->pingBoard().active(now);
    auto voice = net::steamVoiceLabels();
    const auto *language = std::getenv("FORCEBOND_GAME_LANGUAGE");
    const bool russian = language && std::string_view(language) == "ru";
    if (lines.empty() && pings.empty() && !input.isOpen() && voice.empty()) {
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
    float lineHeight = font.height() * scale * 1.2f;
    float pad = 6.0f * scale;
    float left = 12.0f * scale;
    float bottom = chatOverlayBottom() - pad;

    _services.graphics.uniforms.setGlobals([&options](auto &globals) {
        globals.reset();
        globals.projection = glm::ortho(0.0f, static_cast<float>(options.width), static_cast<float>(options.height), 0.0f, 0.0f, 100.0f);
        globals.projectionInv = glm::inverse(globals.projection);
    });

    // Pings: a marker and the sender (and object) over the point.
    std::shared_ptr<graphics::Camera> graphicsCamera;
    if (auto camera = _game.getActiveCamera()) {
        if (auto node = camera->cameraSceneNode()) {
            graphicsCamera = node->camera();
        }
    }

    _services.graphics.context.withBlendMode(BlendMode::Normal, [&]() {
        if (graphicsCamera) {
            glm::vec4 viewport(0.0f, 0.0f, 1.0f, 1.0f);
            const auto leader = _game.party().getLeader();
            const auto origin = leader ? leader->position() : graphicsCamera->position();
            for (const auto &shown : pings) {
                const auto &marker = *shown.marker;
                glm::vec3 position(marker.position.x, marker.position.y, marker.position.z);
                const bool behind = glm::dot(graphicsCamera->forward(), position - graphicsCamera->position()) <= 0.0f;
                glm::vec3 ground = glm::project(position, graphicsCamera->view(), graphicsCamera->projection(), viewport);
                glm::vec3 above = glm::project(position + glm::vec3(0.0f, 0.0f, 1.8f), graphicsCamera->view(), graphicsCamera->projection(), viewport);
                glm::vec2 base(ground.x * options.width, (1.0f - ground.y) * options.height);
                glm::vec2 top(above.x * options.width, (1.0f - above.y) * options.height);
                glm::vec3 colour = colourOf(marker.colour);
                float alpha = shown.alpha;
                const int distance = static_cast<int>(std::round(glm::length(position - origin)));
                std::string label = marker.targetName.empty() ? marker.name : marker.targetName + "  (" + marker.name + ")";
                label += "  " + std::to_string(distance) + " m";
                if (behind || !std::isfinite(base.x) || !std::isfinite(base.y) ||
                    base.x < 0 || base.x > options.width || base.y < 0 || base.y > options.height) {
                    const glm::vec2 center(options.width * 0.5f, options.height * 0.5f);
                    glm::vec2 direction = (base - center) / center;
                    if (behind) direction = -direction;
                    if (!std::isfinite(direction.x) || !std::isfinite(direction.y) ||
                        glm::length(direction) < 0.001f) {
                        direction = {0.0f, 1.0f};
                    }
                    std::string markerLabel = (std::abs(direction.x) > std::abs(direction.y)
                        ? (direction.x < 0 ? "< " : "> ") : (direction.y < 0 ? "^ " : "v ")) + label;
                    const float markerScale = std::min(scale, (options.width - 6.0f * pad) /
                        std::max(1.0f, font.measure(markerLabel, 1.0f)));
                    const float halfWidth = font.measure(markerLabel, markerScale) * 0.5f + pad;
                    direction /= std::max(std::abs(direction.x), std::abs(direction.y));
                    const glm::vec2 anchor = center + direction * glm::max(
                        center - glm::vec2(halfWidth + pad, lineHeight + 3.0f * pad), glm::vec2(0.0f));
                    drawRect(_services, {anchor.x - halfWidth, anchor.y - lineHeight * 0.5f},
                             {halfWidth * 2.0f, lineHeight}, glm::vec4(0.0f, 0.0f, 0.0f, 0.65f * alpha));
                    font.render(markerLabel, glm::vec3(anchor, 0.0f), glm::vec4(colour, alpha),
                                TextGravity::CenterCenter, markerScale);
                    continue;
                }
                // A pulsing ring on the ground (a square frame) and a stem up to the label.
                float pulse = 0.5f + 0.5f * static_cast<float>(std::sin(now * 6.0));
                float ring = (10.0f + 4.0f * pulse) * scale;
                float t = 2.0f * scale;
                glm::vec4 c(colour, alpha);
                drawRect(_services, {base.x - ring, base.y - ring}, {2.0f * ring, t}, c);
                drawRect(_services, {base.x - ring, base.y + ring - t}, {2.0f * ring, t}, c);
                drawRect(_services, {base.x - ring, base.y - ring}, {t, 2.0f * ring}, c);
                drawRect(_services, {base.x + ring - t, base.y - ring}, {t, 2.0f * ring}, c);
                float stemTop = std::min(top.y, base.y - ring);
                drawRect(_services, {base.x - t * 0.5f, stemTop}, {t, std::max(0.0f, base.y - ring - stemTop)}, glm::vec4(colour, alpha * 0.8f));
                const float labelScale = std::min(scale, (options.width - 6.0f * pad) /
                    std::max(1.0f, font.measure(label, 1.0f)));
                float labelWidth = font.measure(label, labelScale);
                // Keep the label on screen when the point is near an edge.
                float labelX = std::clamp(top.x, labelWidth * 0.5f + 2.0f * pad, static_cast<float>(options.width) - labelWidth * 0.5f - 2.0f * pad);
                drawRect(_services, {labelX - labelWidth * 0.5f - pad, stemTop - lineHeight - pad * 0.5f}, {labelWidth + 2.0f * pad, lineHeight},
                         glm::vec4(0.0f, 0.0f, 0.0f, 0.55f * alpha));
                font.render(label, glm::vec3(labelX, stemTop - lineHeight * 0.5f - pad * 0.5f, 0.0f), glm::vec4(colour, alpha), TextGravity::CenterCenter, labelScale);
            }
        }

        // Independent rows: local microphone and every remote speaker never overlap.
        float voiceScale = std::max(scale, 0.75f);
        float voiceY = 100.0f * voiceScale;
        for (auto speaker : voice) {
            if (russian) {
                for (const auto &[suffix, translation] : {
                         std::pair<std::string_view, std::string_view>{"MIC LOCKED", "МИКРОФОН ЗАКРЕПЛЁН"},
                         {"MIC ACTIVE", "МИКРОФОН ВКЛЮЧЁН"}, {" · speaking", " · говорит"}}) {
                    if (speaker.size() >= suffix.size() && speaker.compare(speaker.size() - suffix.size(), suffix.size(), suffix) == 0) {
                        speaker.replace(speaker.size() - suffix.size(), suffix.size(), translation);
                        break;
                    }
                }
            }
            float w = std::min(font.measure(speaker, voiceScale) + 16.0f * voiceScale, options.width * 0.45f);
            float h = font.height() * voiceScale + 12.0f * voiceScale;
            float x = options.width - w - 16.0f * voiceScale;
            drawRect(_services, {x, voiceY}, {w, h}, glm::vec4(0.025f, 0.075f, 0.08f, 0.92f));
            drawRect(_services, {x, voiceY}, {2.0f * voiceScale, h}, glm::vec4(0.2f, 0.82f, 0.7f, 1.0f));
            font.render(speaker, glm::vec3(x + 8.0f * voiceScale, voiceY + 6.0f * voiceScale, 0.0f), glm::vec4(0.4f, 0.95f, 0.8f, 1.0f), TextGravity::RightBottom, voiceScale);
            voiceY += h + 4.0f * voiceScale;
        }

        // The input line at the bottom, the messages above it.
        float y = bottom;
        if (input.isOpen()) {
            std::string prompt = russian ? "Чат: " : "Say: ";
            std::string text = input.text() + "_";
            float width = std::max(360.0f * scale, font.measure(prompt + text, scale) + 2.0f * pad);
            drawRect(_services, {left - pad, y - lineHeight}, {width, lineHeight}, glm::vec4(0.0f, 0.0f, 0.0f, 0.65f));
            float baseline = y - lineHeight * 0.5f;
            font.render(prompt, glm::vec3(left, baseline, 0.0f), glm::vec4(0.75f, 0.85f, 1.0f, 1.0f), TextGravity::RightCenter, scale);
            font.render(text, glm::vec3(left + font.measure(prompt, scale), baseline, 0.0f), glm::vec4(1.0f), TextGravity::RightCenter, scale);
            y -= lineHeight + pad * 0.5f;
        }
        for (auto it = lines.rbegin(); it != lines.rend(); ++it) {
            const auto &line = *it->line;
            float alpha = it->alpha;
            std::string name = line.name + (line.channel == net::ChatChannel::Team ?
                (russian ? " [группа]: " : " [team]: ") : ": ");
            float nameWidth = font.measure(name, scale);
            float textWidth = font.measure(line.text, scale);
            drawRect(_services, {left - pad, y - lineHeight}, {nameWidth + textWidth + 2.0f * pad, lineHeight}, glm::vec4(0.0f, 0.0f, 0.0f, 0.45f * alpha));
            float baseline = y - lineHeight * 0.5f;
            font.render(name, glm::vec3(left, baseline, 0.0f), glm::vec4(colourOf(line.colour), alpha), TextGravity::RightCenter, scale);
            font.render(line.text, glm::vec3(left + nameWidth, baseline, 0.0f), glm::vec4(0.95f, 0.95f, 0.9f, alpha), TextGravity::RightCenter, scale);
            y -= lineHeight;
        }
    });
}

} // namespace game

} // namespace reone
