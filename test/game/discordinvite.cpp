#include <gtest/gtest.h>
#include "../../src/apps/engine/discordinvite.h"
#include "reone/net/steamlobbyerrors.h"

namespace {
constexpr uint64_t lobby = 109775241488624622ULL;
TEST(ForceBondDiscordInvite, steam_lobby_rejections_keep_distinct_failure_reasons) {
    EXPECT_TRUE(reone::net::steamLobbyEntryError(1).empty());
    EXPECT_EQ("steam:lobby_closed", reone::net::steamLobbyEntryError(2));
    EXPECT_EQ("steam:join_denied", reone::net::steamLobbyEntryError(3));
    EXPECT_EQ("steam:lobby_full", reone::net::steamLobbyEntryError(4));
    EXPECT_EQ("steam:lobby_error:999", reone::net::steamLobbyEntryError(999));
}
TEST(ForceBondDiscordInvite, accepts_only_versioned_steam_lobby_ids) {
    EXPECT_EQ(lobby, discordrpc::ParseJoinSecret(discordrpc::JoinSecret(lobby)));
    for (const auto *bad : {"", "steam://run/208580", "forcebond:steam:v1:0",
            "forcebond:steam:v1:76561198219196476", "forcebond:steam:v1:109775241488624622junk",
            "forcebond:steam:v1:18446744073709551616", "forcebond:steam:v1:-109775241488624622",
            "forcebond:steam:v2:109775241488624622", "forcebond:steam:v1:0109775241488624622"})
        EXPECT_EQ(0u, discordrpc::ParseJoinSecret(bad)) << bad;
}
TEST(ForceBondDiscordInvite, join_event_survives_interleaved_command_acknowledgements) {
    discordrpc::InviteInbox inbox;
    inbox.dispatch(boost::json::parse(R"({"cmd":"DISPATCH","evt":"ACTIVITY_JOIN","data":{"secret":"forcebond:steam:v1:109775241488624622"}})"));
    inbox.dispatch(boost::json::parse(R"({"cmd":"SET_ACTIVITY","nonce":"odmp-1","evt":null,"data":{}})"));
    EXPECT_EQ(lobby, inbox.pending);
}
TEST(ForceBondDiscordInvite, rejects_malformed_and_response_shaped_events) {
    discordrpc::InviteInbox inbox;
    for (const auto *bad : {R"([])", R"({"cmd":"DISPATCH","evt":"ACTIVITY_JOIN","data":{"secret":123}})",
            R"({"cmd":"SUBSCRIBE","evt":"ACTIVITY_JOIN","data":{"secret":"forcebond:steam:v1:109775241488624622"}})",
            R"({"cmd":"DISPATCH","evt":"ACTIVITY_JOIN","nonce":"ack","data":{"secret":"forcebond:steam:v1:109775241488624622"}})",
            R"({"cmd":"DISPATCH","evt":"ACTIVITY_SPECTATE","data":{"secret":"forcebond:steam:v1:109775241488624622"}})"})
        inbox.dispatch(boost::json::parse(bad));
    EXPECT_EQ(0u, inbox.pending);
}
}
