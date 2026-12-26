#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <gtest/gtest.h>
#include <boost/json.hpp>
#include <thread>
#include "../../src/apps/engine/discordrpc.h"
#include "../../src/apps/engine/forcebondpresence.h"

namespace {
bool transfer(HANDLE pipe, void *data, DWORD size, bool write) {
    auto *p = static_cast<char *>(data);
    while (size) {
        DWORD done = 0;
        if (!(write ? WriteFile(pipe, p, size, &done, nullptr) : ReadFile(pipe, p, size, &done, nullptr)) || !done) return false;
        p += done; size -= done;
    }
    return true;
}
bool send(HANDLE pipe, const std::string &body, uint32_t opcode = 1) {
    uint32_t header[] = {opcode, static_cast<uint32_t>(body.size())};
    return transfer(pipe, header, 8, true) && transfer(pipe, const_cast<char *>(body.data()), static_cast<DWORD>(body.size()), true);
}
bool receive(HANDLE pipe, boost::json::value &out) {
    uint32_t header[2] {};
    if (!transfer(pipe, header, 8, false) || header[0] != 1 || header[1] > 65536) return false;
    std::string body(header[1], '\0');
    if (!transfer(pipe, body.data(), header[1], false)) return false;
    boost::system::error_code ec; out = boost::json::parse(body, ec); return !ec;
}
class ForceBondDiscordIPC : public ::testing::TestWithParam<bool> {};
TEST_P(ForceBondDiscordIPC, retains_cold_start_or_presence_interleaved_invite_and_polls_idle_events) {
    const bool coldStart = GetParam();
    auto name = L"\\\\.\\pipe\\forcebond-discord-test-" + std::to_wstring(GetCurrentProcessId());
    HANDLE server = CreateNamedPipeW(name.c_str(), PIPE_ACCESS_DUPLEX, PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT, 1, 65536, 65536, 0, nullptr);
    ASSERT_NE(INVALID_HANDLE_VALUE, server);
    HANDLE client = CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (client == INVALID_HANDLE_VALUE) { CloseHandle(server); FAIL() << "test pipe connection failed"; }
    discordrpc::AttachPipeForTesting(client);
    boost::json::value presence, full, menu;
    bool serverOk = false;
    std::thread worker([&] {
        ConnectNamedPipe(server, nullptr);
        boost::json::value subscription;
        if (!receive(server, subscription)) return;
        auto ack = [&](const boost::json::value &command) {
            return send(server, boost::json::serialize(boost::json::object{
                {"cmd", command.at("cmd")}, {"nonce", command.at("nonce")}, {"evt", nullptr}, {"data", boost::json::object{}}}));
        };
        if (subscription.at("evt") != "ACTIVITY_JOIN") return;
        // Discord can already have an accepted invite waiting for a freshly
        // launched game before the subscription acknowledgement is read.
        if (coldStart && !send(server, R"({"cmd":"DISPATCH","evt":"ACTIVITY_JOIN","data":{"secret":"forcebond:steam:v1:109775241488624622"}})")) return;
        if (!ack(subscription) || !receive(server, presence)) return;
        if (!coldStart && !send(server, R"({"cmd":"DISPATCH","evt":"ACTIVITY_JOIN","data":{"secret":"forcebond:steam:v1:109775241488624622"}})")) return;
        if (!ack(presence) || !receive(server, full) || !ack(full)) return;
        if (!send(server, R"({"cmd":"DISPATCH","evt":"ACTIVITY_JOIN","data":{"secret":"forcebond:steam:v1:109775241488624622"}})")) return;
        serverOk = receive(server, menu) && ack(menu);
    });
    bool published = discordrpc::Publish(L"Force Bond", L"Peragus", 1, 3, 109775241488624622ULL);
    auto invite = discordrpc::TakeInvite();
    EXPECT_EQ(0u, discordrpc::TakeInvite());
    bool fullPublished = published && discordrpc::Publish(L"Force Bond", L"Peragus", 3, 3, 109775241488624622ULL);
    uint64_t idleInvite = 0;
    for (int n = 0; n < 20 && !idleInvite; ++n) {
        discordrpc::Poll(); idleInvite = discordrpc::TakeInvite();
        if (!idleInvite) Sleep(5);
    }
    // Even stale Steam data must not expose the old party after leaving play.
    auto next = reone::forceBondPresence(false, "101per", "101PER", coldStart, 1, 109775241488624622ULL);
    bool menuPublished = fullPublished && discordrpc::Publish(
        std::wstring(next.details.begin(), next.details.end()).c_str(),
        std::wstring(next.state.begin(), next.state.end()).c_str(),
        next.players, next.capacity, next.lobby);
    discordrpc::Clear();
    CancelSynchronousIo(worker.native_handle()); worker.join(); CloseHandle(server);
    ASSERT_TRUE(serverOk); ASSERT_TRUE(published); ASSERT_TRUE(fullPublished);
    EXPECT_EQ(109775241488624622ULL, invite);
    EXPECT_EQ(109775241488624622ULL, idleInvite);
    auto &activity = presence.at("args").at("activity");
    EXPECT_EQ("forcebond:steam:v1:109775241488624622", activity.at("secrets").at("join"));
    EXPECT_EQ("forcebond-steam-109775241488624622", activity.at("party").at("id"));
    EXPECT_FALSE(full.at("args").at("activity").as_object().contains("secrets"));
    ASSERT_TRUE(menuPublished);
    auto &idle = menu.at("args").at("activity").as_object();
    EXPECT_EQ("Main menu", idle.at("state"));
    EXPECT_FALSE(idle.contains("party"));
    EXPECT_FALSE(idle.contains("secrets"));
    EXPECT_FALSE(idle.contains("instance"));
}
INSTANTIATE_TEST_SUITE_P(ColdAndWarmStart, ForceBondDiscordIPC, ::testing::Values(true, false));
}
