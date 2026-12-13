/* Copyright (c) 2026 The reone project contributors */

#include "reone/game/coopchatui.h"

#include "reone/game/coopchat.h"

namespace reone {

namespace game {

using input::EventType;
using input::KeyCode;

void CoopChatInput::open() {
    _open = true;
    _text.clear();
}

void CoopChatInput::close() {
    _open = false;
    _text.clear();
}

std::string CoopChatInput::takeLine() {
    size_t begin = _text.find_first_not_of(' ');
    size_t end = _text.find_last_not_of(' ');
    std::string line = begin == std::string::npos ? std::string() : _text.substr(begin, end - begin + 1);
    _text.clear();
    return line;
}

CoopChatInput::Result CoopChatInput::handle(const input::Event &event, KeyCode openKey) {
    if (_open && event.type == EventType::Text) {
        if (event.text.size() <= kMaxLength - _text.size()) _text += event.text;
        return Result::Consumed;
    }
    if (event.type != EventType::KeyDown && event.type != EventType::KeyUp) {
        return Result::Ignored;
    }
    if (!_open) {
        if (event.type == EventType::KeyDown && !event.key.repeat && openKey != KeyCode::Unknown && event.key.code == openKey) {
            open();
            return Result::Opened;
        }
        return Result::Ignored;
    }
    if (event.type == EventType::KeyUp) {
        // Releasing a key cannot start anything; the game may need to let go of it.
        return Result::Ignored;
    }
    if (event.key.code == KeyCode::Return) {
        _open = false;
        return Result::Send;
    }
    if (event.key.code == KeyCode::Escape) {
        close();
        return Result::Cancel;
    }
    if (event.key.code == KeyCode::Backspace && !_text.empty()) {
        auto start = _text.size() - 1;
        while (start > 0 && (static_cast<unsigned char>(_text[start]) & 0xc0) == 0x80) --start;
        _text.resize(start);
    }
    return Result::Consumed;
}

void applyChatInputResult(CoopChatInput::Result result, ChatLog &log) {
    switch (result) {
    case CoopChatInput::Result::Opened:
        log.setOpen(true);
        break;
    case CoopChatInput::Result::Send:
    case CoopChatInput::Result::Cancel:
        log.setOpen(false);
        break;
    default:
        break;
    }
}

} // namespace game

} // namespace reone
