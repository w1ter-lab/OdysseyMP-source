/* Copyright (c) 2026 OdysseyMP contributors. GPL-3.0-or-later. */
#include "engine.h"
#include "SDL3/SDL.h"
#include "reone/audio/clip.h"
#include "reone/audio/source.h"
#include "reone/game/coopsession.h"
#include "reone/game/object/creature.h"
#include "reone/game/object/module.h"
#include "reone/net/steamtransport.h"

namespace reone {
bool Engine::forceBondVoiceAllowed() const {
    return _options.steam && _game && _game->coop() && net::steamLobby() && _focus.focused() &&
        !_forceBondAdminOpen && (!_console || !_console->isOpen()) && !_game->chatInput().isOpen() && !_game->isMoviePlaying() &&
        !_game->miniGame() && !_game->isPopupVisible() &&
        _game->currentScreen() == game::Game::Screen::InGame &&
        _game->cameraType() == game::CameraType::ThirdPerson && _game->module() && _game->module()->area();
}
bool Engine::handleForceBondVoice(const SDL_Event &event) {
    if (!_options.steam || (event.type != SDL_EVENT_KEY_DOWN && event.type != SDL_EVENT_KEY_UP)) return false;
    auto code = _forceBondVoiceKey >= 112 ? static_cast<SDL_Scancode>(SDL_SCANCODE_F1 + _forceBondVoiceKey - 112) :
        SDL_GetScancodeFromKey(static_cast<SDL_Keycode>(_forceBondVoiceKey + ('a' - 'A')), nullptr);
    if (event.key.scancode != code) return false;
    if (event.type == SDL_EVENT_KEY_UP) {
        bool consumed = _voiceKeyState.consumingRelease();
        _voiceKeyState.release();
        return consumed || forceBondVoiceAllowed();
    }
    if (!forceBondVoiceAllowed()) return false; // names and save-title fields receive the original key
    if (event.key.repeat) return true;
    _voiceKeyState.press(SDL_GetTicks(), event.key.repeat);
    return true;
}
void Engine::updateForceBondVoice() {
    if (!_options.steam) return;
    bool allowed = forceBondVoiceAllowed();
    if (!allowed) _voiceKeyState.clear();
    bool recording = allowed && _voiceKeyState.active();
    net::setSteamVoiceRecording(recording);
    auto frames = net::pollSteamVoice();
    if (!allowed) {
        for (auto &entry : _voiceSpeakers) if (entry.second.source) entry.second.source->stop();
        _voiceSpeakers.clear(); net::setSteamVoiceLabels({}); return;
    }
    auto presences = _game->coop()->presences();
    std::shared_ptr<game::Object> listener;
    for (const auto &p : presences) if (p.own) listener = p.object;
    std::map<uint64_t, glm::vec3> positions;
    auto now = SDL_GetTicks();
    for (auto &frame : frames) {
        // The visible presence must map unambiguously to the Steam persona.
        // Never play an unidentified speaker at the listener's location.
        std::shared_ptr<game::Object> object; int matches = 0;
        std::string suffix = " (" + frame.name + ")";
        for (const auto &p : presences) if (!p.own && (p.name == frame.name ||
            (p.name.size() >= suffix.size() && p.name.compare(p.name.size() - suffix.size(), suffix.size(), suffix) == 0))) {
            object = p.object; ++matches;
        }
        if (!listener || matches != 1 || !object || glm::distance(listener->position(), object->position()) > 30.0f) continue;
        auto &speaker = _voiceSpeakers[frame.peer];
        speaker.name = frame.name; speaker.position = object->position(); speaker.heard = now;
        // Bound buffered speech to a quarter-second. Late voice is discarded,
        // rather than slowly replayed after the speaker has stopped talking.
        float queued = 0;
        for (const auto &clip : speaker.queue) queued += clip->duration();
        if (queued > 0.25f) speaker.queue.clear();
        auto clip = std::make_shared<audio::AudioClip>();
        audio::AudioClip::Frame pcm; pcm.format = audio::AudioFormat::Mono16;
        pcm.sampleRate = static_cast<int>(frame.rate); pcm.samples.assign(frame.pcm.begin(), frame.pcm.end());
        clip->add(std::move(pcm)); speaker.queue.push_back(std::move(clip));
    }
    std::vector<std::string> labels;
    if (recording) {
        auto key = _forceBondVoiceKey >= 112 ? "F" + std::to_string(_forceBondVoiceKey - 111) : std::string(1, static_cast<char>(_forceBondVoiceKey));
        labels.push_back("[" + key + "] " + (_voiceKeyState.latched() ? "MIC LOCKED" : "MIC ACTIVE"));
    }
    for (auto i = _voiceSpeakers.begin(); i != _voiceSpeakers.end();) {
        auto &speaker = i->second;
        if (now - speaker.heard > 2000) {
            if (speaker.source) speaker.source->stop();
            i = _voiceSpeakers.erase(i); continue;
        }
        if (listener) {
            float gain = std::clamp(1.0f - glm::distance(listener->position(), speaker.position) / 30.0f, 0.0f, 1.0f) * _forceBondVoiceVolume / 100.0f;
            if ((!speaker.source || !speaker.source->isPlaying()) && !speaker.queue.empty()) {
                auto clip = speaker.queue.front(); speaker.queue.pop_front();
                speaker.source = _services->audio.mixer.play(std::move(clip), audio::AudioType::Voice, 1.0f, false, speaker.position);
            }
            if (speaker.source) { speaker.source->setGainFactor(gain); speaker.source->setPosition(speaker.position); }
        }
        if (now - speaker.heard < 750) labels.push_back(speaker.name + " · speaking");
        ++i;
    }
    net::setSteamVoiceLabels(std::move(labels));
}
}
