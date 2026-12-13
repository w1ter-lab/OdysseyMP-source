/* Copyright (c) 2026 OdysseyMP contributors. SPDX-License-Identifier: GPL-3.0-or-later */

#pragma once

namespace reone {
namespace game {

// Choose from the running game's resources, independently of the HUD layout.
// KOTOR II ships fnt_d16x16 without the 'a' suffix used by KOTOR I.
inline const char *hudFontResRef(bool tsl, int width) {
    return width > 1279 ? "fnt_d16x16b" : (tsl ? "fnt_d16x16" : "fnt_d16x16a");
}

} // namespace game
} // namespace reone
