/* Copyright (c) 2026 The reone project contributors */
#pragma once

#include <glm/gtc/matrix_transform.hpp>
#include "reone/graphics/context.h"
#include "reone/graphics/font.h"
#include "reone/graphics/meshregistry.h"
#include "reone/graphics/shaderregistry.h"
#include "reone/graphics/texture.h"
#include "reone/graphics/textutil.h"
#include "reone/graphics/uniforms.h"
#include "reone/scene/render/pass/retro.h"
#include "reone/game/game.h"
#include "reone/gui/control.h"
#include "reone/gui/gui.h"

namespace reone::game::coopstyle {

using ControlRect = gui::Control::Extent;
using graphics::TextGravity;

constexpr glm::vec4 kLobbyGold {0.98f, 0.85f, 0.63f, 1.0f};
constexpr glm::vec4 kLobbySecondary {0.58f, 0.76f, 0.73f, 1.0f};
constexpr glm::vec4 kLobbyLine {0.20f, 0.50f, 0.46f, 1.0f};
constexpr glm::vec4 kLobbyPanel {0.018f, 0.092f, 0.090f, 1.0f};
constexpr glm::vec4 kLobbyCard {0.026f, 0.13f, 0.12f, 1.0f};

inline ControlRect inset(ControlRect rect, int amount) {
    return {rect.left + amount, rect.top + amount, rect.width - 2 * amount, rect.height - 2 * amount};
}

inline ControlRect screenRect(gui::IGUI &gui, const gui::Control &control) {
    auto bounds = control.extent();
    const auto &offset = &control == &gui.rootControl() ? gui.rootOffset() : gui.controlOffset();
    bounds.left += offset.x;
    bounds.top += offset.y;
    return bounds;
}

class LobbyPainter {
public:
    LobbyPainter(Game &game, ServicesView &services, graphics::Font &font, float scale) :
        _graphics(services.graphics), _font(font), _scale(scale),
        _images(game.options().graphics, _graphics.context, _graphics.shaderRegistry,
                _graphics.statistic, _graphics.meshRegistry, _graphics.textureRegistry, _graphics.uniforms) {
        const auto &screen = game.options().graphics;
        _graphics.uniforms.setGlobals([&screen](auto &globals) {
            globals.reset();
            globals.projection = glm::ortho(0.0f, float(screen.width), float(screen.height), 0.0f, 0.0f, 100.0f);
            globals.projectionInv = glm::inverse(globals.projection);
        });
    }

    void rect(ControlRect bounds, glm::vec4 color) {
        if (bounds.width <= 0 || bounds.height <= 0) return;
        auto model = glm::translate(glm::mat4(1.0f), {float(bounds.left), float(bounds.top), 0.0f});
        model = glm::scale(model, {float(bounds.width), float(bounds.height), 1.0f});
        _graphics.uniforms.setLocals([&](auto &locals) {
            locals.reset();
            locals.model = model;
            locals.color = color;
        });
        _graphics.context.useProgram(_graphics.shaderRegistry.get(graphics::ShaderProgramId::mvpColor));
        _graphics.meshRegistry.get(graphics::MeshName::quad).draw(_graphics.statistic);
    }

    void frame(ControlRect bounds, glm::vec4 fill, glm::vec4 edge = kLobbyLine) {
        rect(bounds, edge);
        rect(inset(bounds, std::max(1, int(2 * _scale))), fill);
    }

    void text(std::string_view value, ControlRect bounds, float size, glm::vec4 color = kLobbyGold, bool center = false) {
        if (value.empty() || bounds.width <= 0) return;
        const float base = size * _scale;
        const float width = _font.measure(value, base);
        const float fit = width <= bounds.width ? base : base * bounds.width / width;
        const float x = bounds.left + (center ? bounds.width * 0.5f : 0.0f);
        _graphics.context.withBlendMode(graphics::BlendMode::Normal, [&] {
            _font.render(value, {x, bounds.top + bounds.height * 0.5f, 0.0f}, color,
                         center ? TextGravity::CenterCenter : TextGravity::RightCenter, fit);
        });
    }

    void portrait(const std::shared_ptr<graphics::Texture> &image, ControlRect bounds, bool host) {
        frame(bounds, kLobbyPanel, host ? glm::vec4(0.67f, 0.51f, 0.27f, 1.0f) : kLobbyLine);
        bounds = inset(bounds, std::max(2, int(3 * _scale)));
        if (image) {
            _images.drawIcon(*image, {bounds.left, bounds.top}, {bounds.width, bounds.height});
        } else {
            const int unit = std::max(1, bounds.width / 8);
            const int x = bounds.left + bounds.width / 2;
            const int y = bounds.top + bounds.height / 2;
            rect({x - unit / 2, y - 2 * unit, unit, 2 * unit}, kLobbyLine);
            rect({x - unit, y - 3 * unit / 2, 2 * unit, unit}, kLobbyLine);
            rect({x - 3 * unit / 2, y, 3 * unit, unit}, kLobbyLine);
            rect({x - 2 * unit, y + unit, 4 * unit, unit}, kLobbyLine);
        }
    }

    void paragraph(const std::string &value, ControlRect bounds, float size) {
        const int pitch = std::max(1, int(_font.height() * size * _scale * 1.35f));
        const int bottom = bounds.top + bounds.height;
        bounds.height = pitch;
        for (const auto &line : graphics::breakText(value, _font, bounds.width, size * _scale)) {
            if (bounds.top + pitch > bottom) break;
            text(line, bounds, size, kLobbySecondary);
            bounds.top += pitch;
        }
    }

    void button(const gui::Control &control, bool primary = false, bool danger = false) {
        button(control, control.extent(), primary, danger);
    }

    void button(const gui::Control &control, ControlRect bounds, bool primary = false, bool danger = false) {
        const bool hover = control.isSelected() && !control.isDisabled();
        const glm::vec4 fill = danger ? (hover ? glm::vec4(0.42f, 0.15f, 0.09f, 1.0f) : glm::vec4(0.20f, 0.08f, 0.045f, 1.0f)) :
            hover ? glm::vec4(0.12f, 0.37f, 0.33f, 1.0f) : primary ? glm::vec4(0.08f, 0.24f, 0.21f, 1.0f) : kLobbyCard;
        frame(bounds, fill, danger ? glm::vec4(0.73f, 0.31f, 0.22f, 1.0f) : kLobbyLine);
        text(control.text().text, inset(bounds, 8), 1.25f, control.isDisabled() ? kLobbySecondary : kLobbyGold, true);
    }

private:
    graphics::GraphicsServices &_graphics;
    graphics::Font &_font;
    float _scale;
    scene::RetroRenderPass _images;
};

} // namespace reone::game::coopstyle
