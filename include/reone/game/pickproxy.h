#pragma once

#include <cmath>
#include <algorithm>
#include <optional>
#include <glm/glm.hpp>

namespace reone::game {

// Authored invisible interaction anchors have no triangles to pick. Their
// small interaction volume is separate from collision and never blocks walking.
inline constexpr float kInvisibleInteractionRadius = 0.45f;
inline std::optional<float> interactionProxyHit(const glm::vec3 &origin, const glm::vec3 &direction,
                                               const glm::vec3 &center, float range) {
    const float length2 = glm::dot(direction, direction);
    if (!(length2 > 0.0f) || !std::isfinite(length2) || !(range > 0.0f)) return std::nullopt;
    auto dir = direction / std::sqrt(length2);
    auto offset = origin - center;
    float b = glm::dot(offset, dir);
    float c = glm::dot(offset, offset) - kInvisibleInteractionRadius * kInvisibleInteractionRadius;
    float discriminant = b * b - c;
    if (!(discriminant >= 0.0f)) return std::nullopt;
    float near = -b - std::sqrt(discriminant);
    float far = -b + std::sqrt(discriminant);
    if (far < 0.0f) return std::nullopt;
    float hit = std::max(0.0f, near);
    return hit <= range ? std::optional<float>(hit) : std::nullopt;
}

} // namespace reone::game
