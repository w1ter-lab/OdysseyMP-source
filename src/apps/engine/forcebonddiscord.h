/* Copyright (c) 2026 OdysseyMP contributors. GPL-3.0-or-later. */
#pragma once
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <cstdint>

namespace reone {
class ForceBondDiscord {
public:
    ForceBondDiscord();
    ~ForceBondDiscord();
    std::string status();
    void post(bool enabled, std::string details, std::string state, int players, int capacity, uint64_t lobby = 0);
    uint64_t takeInvite();
private:
    std::mutex _mutex;
    std::condition_variable _wake;
    std::thread _worker;
    bool _stop {}, _dirty {}, _enabled {};
    std::string _details, _state, _status {"idle"};
    int _players {1}, _capacity {3};
    uint64_t _lobby {}, _invite {};
    void run();
};
}
