/*
 * Copyright (c) 2020-2023 The reone project contributors
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "reone/game/object/camera/animated.h"

#include "reone/game/di/services.h"
#include "reone/graphics/types.h"
#include "reone/scene/di/services.h"
#include "reone/scene/graphs.h"
#include "reone/scene/node/camera.h"
#include "reone/scene/node/model.h"

using namespace reone::graphics;
using namespace reone::scene;

namespace reone {

namespace game {

void AnimatedCamera::load() {
    auto &scene = _services.scene.graphs.get(_sceneName);
    _sceneNode = scene.newCamera();
    rebuildProjection();
}

float AnimatedCamera::projectionFovy() const {
    return glm::radians(_fovy);
}

void AnimatedCamera::update(float dt) {
    Camera::update(dt);

    if (_model) {
        _model->update(dt);
    }
}

std::string AnimatedCamera::animationName(int ordinal) {
    constexpr int firstOrdinal = 1000;
    constexpr int bandSize = 200;
    constexpr int clipsPerBand = 128;
    constexpr const char *suffixes[] {"", "w", "l", "wl"};
    if (ordinal < firstOrdinal || ordinal >= firstOrdinal + bandSize * 4) {
        return {};
    }
    const int offset = ordinal - firstOrdinal;
    const int clip = offset % bandSize;
    if (clip >= clipsPerBand) {
        return {};
    }
    // The original camera clip table names its 29th entry as clip 39.
    const int number = clip == 28 ? 39 : clip + 1;
    return str(boost::format("cut%03d%s") % number % suffixes[offset / bandSize]);
}

void AnimatedCamera::playAnimation(int animNumber) {
    if (_model) {
        const auto name = animationName(animNumber);
        if (name.empty()) {
            return;
        }
        AnimationProperties properties;
        if (animNumber >= 1400) {
            properties.flags |= AnimationFlags::loop;
        }
        _model->playAnimation(name, nullptr, properties);
    }
}

bool AnimatedCamera::isAnimationFinished() const {
    return _model ? _model->isAnimationFinished() : false;
}

void AnimatedCamera::setModel(std::shared_ptr<Model> model) {
    if ((_model && &_model->model() == model.get()) ||
        (!_model && !model))
        return;

    if (auto *parent = _sceneNode->parent()) {
        parent->removeChild(*_sceneNode);
    }

    if (model) {
        auto &scene = _services.scene.graphs.get(_sceneName);
        _model = scene.newModel(*model, ModelUsage::Camera);
        _model->attach("camerahook", *_sceneNode);
    } else {
        _model.reset();
    }
}

void AnimatedCamera::setFieldOfView(float fovy) {
    if (_fovy == fovy) {
        return;
    }
    _fovy = fovy;
    rebuildProjection();
}

} // namespace game

} // namespace reone
