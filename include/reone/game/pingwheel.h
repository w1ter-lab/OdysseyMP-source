#pragma once
#include "reone/game/coopsession.h"
#include <cmath>

namespace reone::game {
class Module;

// Transient pointer gesture on the local input thread. Never retain a session or area.
struct PingWheel {
    std::weak_ptr<CoopSession> session;
    std::weak_ptr<Module> area;
    glm::ivec2 anchor {0};
    glm::vec3 point {0};
    uint32_t target {0};
    double start {0};
    bool mouse {false};

    bool active(CoopSession *coop, const std::shared_ptr<Module> &module) const {
        return coop && session.lock().get() == coop && module && area.lock() == module &&
               coop->chatNow() - start < 10.0;
    }
    bool open(CoopSession *coop) const { return coop->chatNow() - start >= 0.23; }
    glm::vec2 center(int w, int h) const {
        const float radius = std::min(w, h) * 0.28f;
        return glm::clamp(glm::vec2(anchor), glm::vec2(radius), glm::vec2(w, h) - radius);
    }
    net::PingKind choice(glm::ivec2 cursor, int w, int h) const {
        auto d = glm::vec2(cursor) - center(w, h);
        if (glm::length(d) < std::min(w, h) * 0.045f || cursor == anchor) return net::PingKind::Point;
        int sector = static_cast<int>(std::round(std::atan2(d.x, -d.y) / 0.7853981634f));
        return static_cast<net::PingKind>(1 + (sector + 8) % 8);
    }
};
inline PingWheel &pingWheel() {
    static thread_local PingWheel wheel;
    return wheel;
}
} // namespace reone::game
