#pragma once
#include <set>
#include "../gui.h"

namespace reone::game {
class BadgePanel {
public:
    bool handle(Game &game, const input::Event &event, const PresentationGUI *inMenu = nullptr);
    void render(Game &game, ServicesView &services, const PresentationGUI *inMenu = nullptr, bool toast = false);
    bool open() const { return _badgesOpen; }
private:
    int _page {0};
    bool _badgesOpen {false};
    bool _eventBadges {false};
    int _badgeTabHover {-1};
    bool _badgesHover {false};
    std::set<std::string> _badgesEarned;
};
} // namespace reone::game
