#pragma once
#include <boost/json.hpp>
#include <charconv>
#include <cstdint>
#include <string>
#include <string_view>

namespace discordrpc {
inline std::string JoinSecret(uint64_t lobby) {
    return lobby ? "forcebond:steam:v1:" + std::to_string(lobby) : std::string();
}
inline uint64_t ParseJoinSecret(std::string_view secret) {
    constexpr std::string_view prefix = "forcebond:steam:v1:";
    if (secret.substr(0, prefix.size()) != prefix) return 0;
    secret.remove_prefix(prefix.size());
    if (secret.empty() || secret.size() > 20 || secret.front() == '0') return 0;
    uint64_t lobby = 0;
    auto parsed = std::from_chars(secret.data(), secret.data() + secret.size(), lobby);
    // Only public-universe Steam chat/lobby IDs, never an executable, URL or command.
    if (parsed.ec != std::errc() || parsed.ptr != secret.data() + secret.size() ||
        (lobby >> 56) != 1 || ((lobby >> 52) & 15) != 8 ||
        !((lobby >> 32) & 0x40000) || !(lobby & 0xffffffff)) return 0;
    return lobby;
}
// Owned exclusively by the Discord I/O thread; Engine consumes via its mutex-protected queue.
struct InviteInbox {
    uint64_t pending {};
    void dispatch(const boost::json::value &message) {
        if (!message.is_object()) return;
        const auto &o = message.as_object();
        auto cmd = o.if_contains("cmd"), evt = o.if_contains("evt"), data = o.if_contains("data");
        auto nonce = o.if_contains("nonce");
        if (nonce && !nonce->is_null()) return; // A response is not an unsolicited invite.
        if (!cmd || *cmd != "DISPATCH" || !evt || *evt != "ACTIVITY_JOIN" || !data || !data->is_object()) return;
        auto secret = data->as_object().if_contains("secret");
        if (secret && secret->is_string()) {
            const auto &s = secret->as_string();
            if (auto lobby = ParseJoinSecret(std::string_view(s.data(), s.size()))) pending = lobby;
        }
    }
};
}
