/* Copyright (c) 2026 OdysseyMP contributors. GPL-3.0-or-later. */
#pragma once
#include <cstdint>
namespace reone::input {
class PushToTalk {
public:
    void press(uint64_t now, bool repeat = false) {
        if (repeat) return;
        if (_latched) { _latched = _held = false; _cancel = true; _tap = false; return; }
        if (_tap && now >= _lastTap && now - _lastTap <= 300) { _latched = true; _tap = false; }
        else { _lastTap = now; _tap = true; }
        _held = true;
    }
    void release() { _held = _cancel = false; }
    void clear() { _held = _latched = _cancel = _tap = false; _lastTap = 0; }
    bool active() const { return !_cancel && (_held || _latched); }
    bool latched() const { return _latched; }
    bool consumingRelease() const { return _held || _cancel; }
private:
    bool _held {}, _latched {}, _cancel {}, _tap {};
    uint64_t _lastTap {};
};
}
