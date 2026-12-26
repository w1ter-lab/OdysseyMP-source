/* Copyright (c) 2026 The reone project contributors */

// Round trips for the chat and ping messages (type ids from 100).

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <string>
#include <vector>

#include "reone/net/protocol.h"

using namespace reone::net;

namespace {

const std::string kPlayerNameMax(32, 'n');

// Decodes, re-encodes to the same bytes, and rejects every strict prefix and any trailing byte.
template <class T>
void expectRoundTrip(const T &message, const char *what) {
    auto bytes = encode(message);
    ASSERT_FALSE(bytes.empty()) << what;
    T back;
    ASSERT_TRUE(decode(bytes, back)) << what;
    EXPECT_EQ(bytes, encode(back)) << what;
    for (size_t n = 0; n < bytes.size(); ++n) {
        std::vector<uint8_t> prefix(bytes.begin(), bytes.begin() + n);
        T partial;
        EXPECT_FALSE(decode(prefix, partial)) << what << ": accepted a prefix of " << n << " bytes";
    }
    auto longer = bytes;
    longer.push_back(0);
    T extra;
    EXPECT_FALSE(decode(longer, extra)) << what << ": accepted a trailing byte";
}

} // namespace

TEST(NetChat, chat_send_round_trips_and_leaves_the_text_for_the_host_to_judge) {
    ChatSend s;
    s.channel = ChatChannel::Team;
    s.text = std::string(kMaxChatBytes, 'a');
    expectRoundTrip(s, "longest line");
    expectRoundTrip(ChatSend {}, "empty line");

    // Too long, control characters and bad UTF-8 still decode: the host answers with a notice.
    ChatSend out;
    s.text = std::string(kMaxChatWireBytes, 'a');
    EXPECT_TRUE(decode(encode(s), out));
    s.text = "a\x01\xFF";
    EXPECT_TRUE(decode(encode(s), out));
    s.text = std::string(kMaxChatWireBytes + 1, 'a');
    EXPECT_FALSE(decode(encode(s), out)) << "past the wire limit";

    auto bytes = encode(ChatSend {});
    bytes[1] = 2;
    EXPECT_FALSE(decode(bytes, out)) << "unknown channel";

    EXPECT_EQ(100, static_cast<int>(MessageType::ChatSend));
    EXPECT_TRUE(isClientMessage(MessageType::ChatSend));
    EXPECT_FALSE(isHostMessage(MessageType::ChatSend));
    EXPECT_STREQ("chat_send", messageTypeName(MessageType::ChatSend));
    ASSERT_TRUE(peekType(encode(ChatSend {})));
    EXPECT_EQ(MessageType::ChatSend, *peekType(encode(ChatSend {})));
    EXPECT_LE(encode(s).size(), kMaxClientMessageBytes);
}

TEST(NetChat, chat_message_round_trips_and_refuses_bad_text) {
    ChatMessage m;
    m.sender = UINT32_MAX;
    m.name = kPlayerNameMax;
    m.colour = kChatColours - 1;
    m.channel = ChatChannel::Team;
    m.text = std::string(kMaxChatBytes, 'x');
    expectRoundTrip(m, "longest line");
    m.text = "h\xC3\xA9llo \xE2\x9C\x93";
    expectRoundTrip(m, "utf-8");

    ChatMessage out;
    auto refused = [&](const char *what, auto change) {
        ChatMessage c = m;
        change(c);
        EXPECT_FALSE(decode(encode(c), out)) << what;
    };
    refused("empty text", [](ChatMessage &c) { c.text.clear(); });
    refused("empty name", [](ChatMessage &c) { c.name.clear(); });
    refused("control character", [](ChatMessage &c) { c.text = "a\nb"; });
    refused("invalid utf-8", [](ChatMessage &c) { c.text = "a\xC3"; });
    refused("overlong utf-8", [](ChatMessage &c) { c.text = "\xC0\x80"; });
    refused("surrogate", [](ChatMessage &c) { c.text = "\xED\xA0\x80"; });
    refused("colour out of range", [](ChatMessage &c) { c.colour = kChatColours; });
    refused("text too long", [](ChatMessage &c) { c.text = std::string(kMaxChatBytes + 1, 'x'); });

    EXPECT_EQ(101, static_cast<int>(MessageType::ChatMessage));
    EXPECT_TRUE(isHostMessage(MessageType::ChatMessage));
    EXPECT_FALSE(isClientMessage(MessageType::ChatMessage));
    EXPECT_STREQ("chat_message", messageTypeName(MessageType::ChatMessage));
    EXPECT_EQ(MessageType::ChatMessage, *peekType(encode(m)));
}

TEST(NetChat, ping_messages_round_trip_and_refuse_impossible_values) {
    PingSend p;
    p.position = {kMaxPingCoordinate, -kMaxPingCoordinate, 0.5f};
    p.target = UINT32_MAX;
    expectRoundTrip(p, "extreme ping");
    expectRoundTrip(PingSend {}, "empty ping");
    PingSend pout;
    p.position.x = kMaxPingCoordinate * 2;
    EXPECT_FALSE(decode(encode(p), pout));
    p.position.x = std::numeric_limits<float>::quiet_NaN();
    EXPECT_FALSE(decode(encode(p), pout));
    EXPECT_EQ(102, static_cast<int>(MessageType::PingSend));
    EXPECT_TRUE(isClientMessage(MessageType::PingSend));
    EXPECT_FALSE(isHostMessage(MessageType::PingSend));
    EXPECT_EQ(MessageType::PingSend, *peekType(encode(PingSend {})));

    PingMarker m;
    m.sender = 7;
    m.name = kPlayerNameMax;
    m.colour = 3;
    m.position = {1, 2, 3};
    m.target = 99;
    m.targetName = std::string(kMaxStringBytes, 'o');
    m.seconds = 6.0f;
    expectRoundTrip(m, "marker");
    m.targetName.clear();
    expectRoundTrip(m, "bare point");

    PingMarker out;
    auto refused = [&](const char *what, auto change) {
        PingMarker c = m;
        change(c);
        EXPECT_FALSE(decode(encode(c), out)) << what;
    };
    refused("zero lifetime", [](PingMarker &c) { c.seconds = 0.0f; });
    refused("lifetime too long", [](PingMarker &c) { c.seconds = kMaxPingSeconds + 1; });
    refused("colour", [](PingMarker &c) { c.colour = 200; });
    refused("empty name", [](PingMarker &c) { c.name.clear(); });
    refused("bad target name", [](PingMarker &c) { c.targetName = "\xFF"; });
    refused("position", [](PingMarker &c) { c.position.z = 1e9f; });
    EXPECT_EQ(103, static_cast<int>(MessageType::PingMarker));
    EXPECT_TRUE(isHostMessage(MessageType::PingMarker));
    EXPECT_FALSE(isClientMessage(MessageType::PingMarker));
    EXPECT_EQ(MessageType::PingMarker, *peekType(encode(m)));
}

TEST(NetChat, squad_ping_kinds_round_trip_and_reject_unknown_values) {
    for (int i = 0; i <= 255; ++i) {
        PingSend request, decoded;
        PingMarker marker, received;
        marker.name = "Guest";
        marker.seconds = 4;
        marker.kind = request.kind = static_cast<PingKind>(i);
        const bool valid = i <= static_cast<int>(PingKind::Interact);
        ASSERT_EQ(valid, decode(encode(request), decoded)) << i;
        ASSERT_EQ(valid, decode(encode(marker), received)) << i;
        if (valid) {
            EXPECT_EQ(request.kind, decoded.kind);
            EXPECT_EQ(marker.kind, received.kind);
        }
    }
}

TEST(NetChat, party_activity_is_display_only) {
    EXPECT_TRUE(isClientMessage(MessageType::MenuActivity));
    EXPECT_FALSE(isClientMessage(MessageType::PartyActivity));
    EXPECT_TRUE(isHostMessage(MessageType::PartyActivity));
    EXPECT_FALSE(isHostMessage(MessageType::MenuActivity));
    expectRoundTrip(MenuActivity{1, Activity::Inventory}, "inventory");
    expectRoundTrip(MenuActivity{1, Activity::Idle}, "close");
    expectRoundTrip(PartyActivity{1, {{11,Activity::Equipment}, {12,Activity::LevelUp},
                                    {13,Activity::Trading},{14,Activity::Workbench},{15,Activity::Terminal}}}, "party");
    expectRoundTrip(PartyActivity{2, {}}, "reset");
    MenuActivity menu;
    PartyActivity party;
    EXPECT_FALSE(decode(encode(MenuActivity{1,Activity::Trading}),menu));
    EXPECT_FALSE(decode(encode(MenuActivity{0,Activity::Inventory}),menu));
    EXPECT_FALSE(decode(encode(PartyActivity{1,{{0,Activity::Inventory}}}),party));
    EXPECT_FALSE(decode(encode(PartyActivity{1,{{1,Activity::Idle}}}),party));
    EXPECT_FALSE(decode(encode(PartyActivity{1,{{1,static_cast<Activity>(255)}}}),party));
}

TEST(NetChat, dialogue_vote_is_advisory) {
    EXPECT_TRUE(isClientMessage(MessageType::DialogueVote));
    EXPECT_FALSE(isHostMessage(MessageType::DialogueVote));
    EXPECT_TRUE(isHostMessage(MessageType::VotePrompt));
    EXPECT_FALSE(isClientMessage(MessageType::VotePrompt));
    expectRoundTrip(DialogueVote{7,2}, "change vote");
    expectRoundTrip(VotePrompt{7,9,2}, "confirmed");
    expectRoundTrip(VotePrompt{}, "close");
    DialogueVote v;
    VotePrompt p;
    EXPECT_FALSE(decode(encode(DialogueVote{0,1}),v));
    EXPECT_FALSE(decode(encode(DialogueVote{1,0}),v));
    EXPECT_FALSE(decode(encode(DialogueVote{1,65}),v));
    EXPECT_FALSE(decode(encode(VotePrompt{0,0,1}),p));
    EXPECT_FALSE(decode(encode(VotePrompt{1,0,0}),p));
}

TEST(NetChat, field_aid_control_and_progress) {
    expectRoundTrip(AidRequest{99}, "help");
    expectRoundTrip(AidRequest{}, "cancel");
    EXPECT_TRUE(isClientMessage(MessageType::AidRequest));
    EXPECT_FALSE(isClientMessage(MessageType::AidState));
    EXPECT_TRUE(isHostMessage(MessageType::AidState));
    EXPECT_FALSE(isHostMessage(MessageType::AidRequest));
    expectRoundTrip(AidState{11,99,50,AidResult::Active}, "progress");
    expectRoundTrip(AidState{11,99,100,AidResult::Raised}, "raised");
    AidState out;
    EXPECT_FALSE(decode(encode(AidState{11,11,0}),out));
    EXPECT_FALSE(decode(encode(AidState{0,99,0}),out));
    EXPECT_FALSE(decode(encode(AidState{11,99,101}),out));
    EXPECT_FALSE(decode(encode(AidState{11,99,50,static_cast<AidResult>(255)}),out));
}

TEST(NetChat, exchange_contract) {
    ExchangeRequest req {ExchangeAction::Offer, 42, 0, 10000000, {{1,1},{2,3},{3,65535}}};
    expectRoundTrip(req, "exchange offer");
    EXPECT_TRUE(isClientMessage(MessageType::ExchangeRequest));
    EXPECT_FALSE(isHostMessage(MessageType::ExchangeRequest));
    ExchangeRequest out;
    ASSERT_TRUE(decode(encode(req), out));
    ASSERT_EQ(3u, out.items.size());
    EXPECT_EQ(3, out.items[1].quantity);
    EXPECT_EQ(65535, out.items[2].quantity);
    auto truncated = encode(req);
    truncated.pop_back();
    EXPECT_FALSE(decode(truncated, out));
    for (auto items : std::vector<std::vector<ExchangePick>>{
             {{0,1}}, {{1,0}}, {{2,1},{2,2}}, {{1,1},{2,1},{3,1},{4,1}}}) {
        req.items = items;
        EXPECT_FALSE(decode(encode(req),out));
    }
    req.items.clear();
    req.credits++;
    EXPECT_FALSE(decode(encode(req),out));
    req.credits = 1;
    req.action = static_cast<ExchangeAction>(255);
    EXPECT_FALSE(decode(encode(req),out));
    ExchangeView view;
    view.phase = ExchangePhase::Review;
    view.token = 42;
    view.locked = true;
    view.partner = "Guest";
    view.rows.push_back({123,"Belt",42,1});
    view.incoming.push_back({321,"Medpac",99,3});
    view.rows.front().icon = "i_belt_001";
    view.incoming.front().icon = "ia_heavy_001";
    view.incoming.front().fit = ExchangeFit::MissingFeat;
    view.incoming.front().equippedName = "Test armor";
    view.incoming.front().equippedRef = 123;
    view.incoming.front().bonusDelta = {4, -2};
    view.incoming.front().descriptionRef = 101;
    view.incoming.front().details = {"Defense Bonus: +3", "Feats Required:", "Light Armor"};
    expectRoundTrip(view, "exchange review");
    ExchangeView inspected;
    ASSERT_TRUE(decode(encode(view), inspected));
    ASSERT_EQ(1u, inspected.incoming.size());
    EXPECT_EQ(view.incoming.front().details, inspected.incoming.front().details);
    EXPECT_EQ(101, inspected.incoming.front().descriptionRef);
    EXPECT_EQ(ExchangeFit::MissingFeat, inspected.incoming.front().fit);
    EXPECT_EQ("Test armor", inspected.incoming.front().equippedName);
    EXPECT_EQ(123, inspected.incoming.front().equippedRef);
    EXPECT_EQ(view.incoming.front().bonusDelta, inspected.incoming.front().bonusDelta);
    EXPECT_EQ(view.rows.front().icon, inspected.rows.front().icon);
    EXPECT_EQ(view.incoming.front().icon, inspected.incoming.front().icon);
    auto malformed = view;
    malformed.incoming.front().icon = "../icon";
    EXPECT_FALSE(decode(encode(malformed), inspected));
    malformed = view;
    malformed.incoming.front().fit = static_cast<ExchangeFit>(255);
    EXPECT_FALSE(decode(encode(malformed), inspected));
    malformed = view;
    malformed.incoming.front().details.resize(49, "Test");
    EXPECT_FALSE(decode(encode(malformed), inspected));
    malformed.incoming.front().details = {"bad\nline"};
    EXPECT_FALSE(decode(encode(malformed), inspected));
    view.phase = ExchangePhase::Done;
    view.accepted = true;
    view.wallet = 704;
    view.mine = 4;
    view.theirs = 6;
    expectRoundTrip(view, "completed exchange receipt");
    EXPECT_FALSE(isClientMessage(MessageType::ExchangeView));
    EXPECT_TRUE(isHostMessage(MessageType::ExchangeView));
    ExchangeView decoded;
    view.incoming.resize(4,view.rows.front());
    EXPECT_FALSE(decode(encode(view),decoded));
}

TEST(NetChat, ids_between_the_old_range_and_100_stay_unknown) {
    for (int value = 30; value < 100; ++value) {
        EXPECT_FALSE(peekType({static_cast<uint8_t>(value)})) << value;
    }
    EXPECT_FALSE(peekType({104}));
}

TEST(NetChat, the_protocol_version_was_bumped_for_chat) {
    EXPECT_GE(kProtocolVersion, 6) << "older peers would treat type 100+ as a violation";
}

TEST(NetChat, valid_utf8_follows_the_standard) {
    EXPECT_TRUE(validUtf8(""));
    EXPECT_TRUE(validUtf8("plain"));
    EXPECT_TRUE(validUtf8("\xC2\x80\xDF\xBF\xE0\xA0\x80\xEF\xBF\xBF\xF0\x90\x80\x80\xF4\x8F\xBF\xBF"));
    for (const char *bad : {"\x80", "\xC1\xBF", "\xE0\x9F\xBF", "\xED\xA0\x80", "\xF0\x8F\xBF\xBF", "\xF4\x90\x80\x80", "\xF5\x80\x80\x80", "\xE2\x82", "\xE2\x28\xA1"}) {
        EXPECT_FALSE(validUtf8(bad)) << bad;
    }
}
