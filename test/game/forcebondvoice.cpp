/* Copyright (c) 2026 OdysseyMP contributors. GPL-3.0-or-later. */
#include <gtest/gtest.h>
#include "reone/input/pushtotalk.h"
using reone::input::PushToTalk;
TEST(ForceBondVoiceInput, holdingAndReleasingDoesNotLatch) {
    PushToTalk key; key.press(0); EXPECT_TRUE(key.active()); key.release(); EXPECT_FALSE(key.active());
    key.press(500); EXPECT_FALSE(key.latched());
}
TEST(ForceBondVoiceInput, doubleTapLatchesAndNextPressStopsUntilReleased) {
    PushToTalk key; key.press(0); key.release(); key.press(200); key.release(); EXPECT_TRUE(key.latched());
    key.press(700); EXPECT_FALSE(key.active()); EXPECT_TRUE(key.consumingRelease());
    key.press(710, true); EXPECT_FALSE(key.active()); key.release(); key.press(1000); EXPECT_TRUE(key.active()); EXPECT_FALSE(key.latched());
}
TEST(ForceBondVoiceInput, focusAndScreenChangesClearLatchAndDoubleTapHistory) {
    PushToTalk key; key.press(1); key.release(); key.press(200); EXPECT_TRUE(key.latched()); key.clear();
    EXPECT_FALSE(key.active()); EXPECT_FALSE(key.consumingRelease()); key.press(250); EXPECT_FALSE(key.latched());
}
TEST(ForceBondVoiceInput, keyRepeatCannotBecomeADoubleTap) {
    PushToTalk key; key.press(1); key.press(100, true); EXPECT_FALSE(key.latched()); key.release(); EXPECT_FALSE(key.active());
}
