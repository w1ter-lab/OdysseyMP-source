/* Copyright (c) 2026 OdysseyMP contributors. GPL-3.0-or-later.
 * Optional Steamworks adapter. The matching v012 socket ABI is declared by
 * Valve's GameNetworkingSockets headers; no private engine addresses are used.
 */
#include "reone/net/steamtransport.h"
#include "reone/net/steamlobbyerrors.h"
#include "reone/system/logutil.h"
#if defined(_WIN32) && defined(REONE_HAVE_GNS)
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <steam/isteamnetworkingsockets.h>
#include <chrono>
#include <cstring>
#include <map>
#include <set>

namespace reone::net {
namespace {
using Clock = std::chrono::steady_clock;
using Id = uint64_t;
struct Callback { int user; int type; unsigned char *data; int size; };
struct Api {
    HMODULE module {};
    bool ready {};
    int pipe {};
    void *mm {}, *friends {}, *user {}, *networking {};
    bool recording {}, hostClosed {};
    std::vector<std::string> voiceLabels;
    std::set<Id> voicePeers;
    void (*voiceStart)(void *) {};
    void (*voiceStop)(void *) {};
    int (*voiceAvailable)(void *, uint32_t *, uint32_t *, uint32_t) {};
    int (*voiceGet)(void *, bool, void *, uint32_t, uint32_t *, bool, void *, uint32_t, uint32_t *, uint32_t) {};
    int (*voiceDecode)(void *, const void *, uint32_t, void *, uint32_t, uint32_t *, uint32_t) {};
    uint32_t (*voiceRate)(void *) {};
    bool (*p2pSend)(void *, Id, const void *, uint32_t, int, int) {};
    bool (*p2pAvailable)(void *, uint32_t *, int) {};
    bool (*p2pRead)(void *, void *, uint32_t, uint32_t *, Id *, int) {};
    bool (*p2pAccept)(void *, Id) {};
    const char *(*friendName)(void *, Id) {};
    ISteamNetworkingSockets *sockets {};
    Id self {}, invite {}, lobby {};
    std::string name, error;
    std::map<Id, int> abandoned;
    int (*init)(char *) {};
    void (*shutdown)() {};
    void (*dispatchInit)() {};
    int (*getPipe)() {};
    void (*runFrame)(int) {};
    bool (*next)(int, Callback *) {};
    void (*freeCallback)(int) {};
    bool (*callResult)(int, Id, void *, int, int, bool *) {};
    Id (*createLobby)(void *, int, int) {};
    Id (*joinLobby)(void *, Id) {};
    void (*leaveLobby)(void *, Id) {};
    Id (*owner)(void *, Id) {};
    int (*memberCount)(void *, Id) {};
    int (*memberLimit)(void *, Id) {};
    Id (*member)(void *, Id, int) {};
    const char *(*getData)(void *, Id, const char *) {};
    bool (*setData)(void *, Id, const char *, const char *) {};
    bool (*joinable)(void *, Id, bool) {};
    void (*inviteDialog)(void *, Id) {};
    void (*overlay)(void *, const char *) {};
    bool (*presence)(void *, const char *, const char *) {};

    template<class T> T symbol(const char *name) {
        auto p = GetProcAddress(module, name);
        if (!p) throw std::runtime_error(std::string("Steam runtime export missing: ") + name);
        return reinterpret_cast<T>(p);
    }
    bool inLobby(Id id) const {
        if (!lobby || !id) return false;
        int n = std::clamp(memberCount(mm, lobby), 0, 8);
        for (int i = 0; i < n; ++i) if (member(mm, lobby, i) == id) return true;
        return false;
    }
} api;

class SteamTransport;
SteamTransport *active {};

class SteamTransport final : public ITransport {
public:
    SteamTransport(bool host, int max, std::string mode) : _host(host), _max(max), _mode(std::move(mode)) {
        if (active) throw std::runtime_error("A Steam transport is already active");
        _group = api.sockets->CreatePollGroup();
        if (!_group) throw std::runtime_error("Steam poll group creation failed");
        api.hostClosed = false; api.error.clear();
        active = this;
    }
    ~SteamTransport() override {
        if (_call) api.abandoned[_call] = _expected;
        if (active == this) active = nullptr;
        for (auto c : _connections) api.sockets->CloseConnection(c, 1000, "session closed", false);
        if (_outgoing && !_connections.count(_outgoing)) api.sockets->CloseConnection(_outgoing, 1000, "session closed", false);
        for (auto c : _accepted) api.sockets->CloseConnection(c, 1000, "session closed", false);
        if (_listen) api.sockets->CloseListenSocket(_listen);
        api.sockets->DestroyPollGroup(_group);
        if (api.lobby) api.leaveLobby(api.mm, api.lobby);
        api.lobby = 0;
        api.voicePeers.clear();
        api.presence(api.friends, "connect", nullptr);
    }
    bool start(Id lobby) {
        if (_host) {
            _listen = api.sockets->CreateListenSocketP2P(0, 0, nullptr);
            if (!_listen) return false;
            _call = api.createLobby(api.mm, 1 /* friends only */, _max + 1);
            _expected = 513; // LobbyCreated_t
        } else {
            _requestedLobby = lobby;
            _call = api.joinLobby(api.mm, lobby);
            _expected = 504; // LobbyEnter_t
        }
        return _call != 0;
    }
    bool isHost() const override { return _host; }
    void poll(std::vector<TransportEvent> &events) override {
        pumpSteam();
        if (_call && Clock::now() - _started > std::chrono::seconds(30)) fail("Steam lobby request timed out");
        for (auto &e : _pending) events.push_back(std::move(e));
        _pending.clear();
        SteamNetworkingMessage_t *messages[32];
        size_t total = 0;
        for (int batch = 0; batch < 16 && total < 8 * 1024 * 1024; ++batch) {
            int n = api.sockets->ReceiveMessagesOnPollGroup(_group, messages, 32);
            if (n <= 0) break;
            for (int i = 0; i < n; ++i) {
                auto *m = messages[i];
                auto found = _peers.find(m->m_conn);
                if (found != _peers.end() && _connections.count(m->m_conn) && api.inLobby(found->second)) {
                    TransportEvent e;
                    e.type = TransportEventType::Message;
                    e.connection = m->m_conn;
                    if (m->m_cbSize >= 0 && m->m_cbSize <= 1024 * 1024) {
                        e.data.assign(static_cast<uint8_t *>(m->m_pData), static_cast<uint8_t *>(m->m_pData) + m->m_cbSize);
                        total += e.data.size(); _stats.bytesReceived += e.data.size(); ++_stats.messagesReceived;
                    } else e.oversizedBytes = static_cast<size_t>(m->m_cbSize);
                    events.push_back(std::move(e));
                }
                m->Release();
            }
            if (n < 32) break;
        }
        for (auto &e : _pending) events.push_back(std::move(e));
        _pending.clear();
    }
    bool send(ConnectionId c, const std::vector<uint8_t> &data, SendMode mode) override {
        if (!_connections.count(c) || data.empty()) return false;
        auto r = api.sockets->SendMessageToConnection(c, data.data(), static_cast<uint32_t>(data.size()),
            mode == SendMode::Reliable ? k_nSteamNetworkingSend_ReliableNoNagle : k_nSteamNetworkingSend_UnreliableNoNagle, nullptr);
        if (r != k_EResultOK) return false;
        _stats.bytesSent += data.size(); ++_stats.messagesSent; return true;
    }
    bool sendLatest(ConnectionId c, const std::vector<uint8_t> &data) override {
        SteamNetConnectionRealTimeStatus_t s {};
        if (api.sockets->GetConnectionRealTimeStatus(c, &s, 0, nullptr) != k_EResultOK ||
            s.m_cbPendingUnreliable > 0 || s.m_cbPendingReliable > 32768) return false;
        return send(c, data, SendMode::Unreliable);
    }
    int64_t queuedSendBytes(ConnectionId c) const override {
        SteamNetConnectionRealTimeStatus_t s {};
        return api.sockets->GetConnectionRealTimeStatus(c, &s, 0, nullptr) == k_EResultOK ?
            static_cast<int64_t>(s.m_cbPendingReliable) + s.m_cbPendingUnreliable : -1;
    }
    int pingMs(ConnectionId c) const override {
        SteamNetConnectionRealTimeStatus_t s {};
        return api.sockets->GetConnectionRealTimeStatus(c, &s, 0, nullptr) == k_EResultOK ? s.m_nPing : -1;
    }
    void close(ConnectionId c, const std::string &reason) override {
        api.sockets->CloseConnection(c, 1000, reason.c_str(), false);
        _connections.erase(c); _accepted.erase(c); _peers.erase(c);
    }
    TransportStats stats() const override { return _stats; }
    std::string describe() const override { return _host ? "Steam P2P host" : "Steam P2P client"; }
    std::string routeDescription(ConnectionId) const override { return "Steam authenticated P2P"; }
    std::string authenticatedPeer(ConnectionId connection) const override {
        auto peer = _peers.find(static_cast<HSteamNetConnection>(connection));
        return peer == _peers.end() ? std::string() : "steam:" + std::to_string(peer->second);
    }
    void setJoinLocked(bool locked) override { if (_host && api.lobby) api.joinable(api.mm, api.lobby, !locked); }

    void status(const SteamNetConnectionStatusChangedCallback_t &s) {
        bool mine = _host ? s.m_info.m_hListenSocket == _listen : s.m_hConn == _outgoing;
        if (!mine) return;
        auto c = s.m_hConn;
        auto peer = s.m_info.m_identityRemote.GetSteamID64();
        switch (s.m_info.m_eState) {
        case k_ESteamNetworkingConnectionState_Connecting:
            if (_host) {
                bool duplicate = std::any_of(_peers.begin(), _peers.end(), [peer](const auto &p) { return p.second == peer; });
                if (!api.inLobby(peer) || peer == api.self || duplicate || _connections.size() + _accepted.size() >= static_cast<size_t>(_max)) {
                    api.sockets->CloseConnection(c, 1000, "not an eligible lobby member", false); return;
                }
                if (api.sockets->AcceptConnection(c) != k_EResultOK || !api.sockets->SetConnectionPollGroup(c, _group)) {
                    api.sockets->CloseConnection(c, 1000, "accept failed", false); return;
                }
                _accepted.insert(c); _peers[c] = peer;
            }
            break;
        case k_ESteamNetworkingConnectionState_Connected:
            if (!api.inLobby(peer) || (!_host && peer != api.owner(api.mm, api.lobby))) {
                close(c, "Steam identity does not match lobby"); return;
            }
            _accepted.erase(c); _peers[c] = peer;
            if (_connections.insert(c).second) _pending.push_back({TransportEventType::Connected, c, {}, "Steam peer verified"});
            break;
        case k_ESteamNetworkingConnectionState_ClosedByPeer:
            if (!_host && s.m_info.m_eEndReason == 1000) { api.hostClosed = true; api.error = "Host closed the session"; }
            [[fallthrough]];
        case k_ESteamNetworkingConnectionState_ProblemDetectedLocally:
            _pending.push_back({TransportEventType::Disconnected, c, {}, s.m_info.m_szEndDebug});
            close(c, "connection ended"); break;
        default: break;
        }
    }
    void completed(Id call, int type, int bytes) {
        if (call != _call || type != _expected) return;
        unsigned char data[32] {}; bool failed = false;
        if (bytes > 32 || bytes < 16 || !api.callResult(api.pipe, call, data, bytes, type, &failed) || failed) {
            fail("Steam lobby API call failed"); return;
        }
        _call = 0;
        if (_host) {
            int result {}; std::memcpy(&result, data, 4);
            if (result != 1) { fail("Steam CreateLobby result " + std::to_string(result)); return; }
            std::memcpy(&api.lobby, data + 8, 8);
            api.setData(api.mm, api.lobby, "forcebond", "OdysseyMP");
            api.setData(api.mm, api.lobby, "mode", _mode.c_str());
            auto hostId = std::to_string(api.self); api.setData(api.mm, api.lobby, "host", hostId.c_str());
            api.setData(api.mm, api.lobby, "protocol", "odysseymp-steam-1");
        } else {
            uint32_t response {}; std::memcpy(&response, data + 16, 4);
            Id lobby {}; std::memcpy(&lobby, data, 8);
            if (response != 1) { fail(steamLobbyEntryError(response)); return; }
            if (lobby != _requestedLobby) { fail("steam:lobby_mismatch"); return; }
            api.lobby = lobby;
            if (std::string(api.getData(api.mm, lobby, "forcebond")) != "OdysseyMP" ||
                std::string(api.getData(api.mm, lobby, "protocol")) != "odysseymp-steam-1") {
                fail("steam:incompatible_lobby"); return;
            }
            Id owner = api.owner(api.mm, lobby);
            std::string declaredHost(api.getData(api.mm, lobby, "host"));
            if (declaredHost != std::to_string(owner)) { fail("steam:lobby_closed"); api.hostClosed = true; return; }
            if (!owner || owner == api.self) { fail("Invalid Steam lobby host"); return; }
            SteamNetworkingIdentity identity {}; identity.SetSteamID64(owner);
            _outgoing = api.sockets->ConnectP2P(identity, 0, 0, nullptr);
            if (!_outgoing || !api.sockets->SetConnectionPollGroup(_outgoing, _group)) { fail("Steam P2P connect failed"); return; }
        }
        auto connect = "+connect_lobby " + std::to_string(api.lobby);
        api.presence(api.friends, "connect", connect.c_str());
        info("Steam lobby ready: " + std::to_string(api.lobby));
    }
private:
    bool _host;
    int _max;
    std::string _mode;
    HSteamListenSocket _listen {};
    HSteamNetConnection _outgoing {};
    HSteamNetPollGroup _group {};
    Id _call {}, _requestedLobby {};
    int _expected {};
    Clock::time_point _started {Clock::now()};
    std::set<HSteamNetConnection> _connections, _accepted;
    std::map<HSteamNetConnection, Id> _peers;
    std::vector<TransportEvent> _pending;
    TransportStats _stats;
    void fail(const std::string &reason) { warn("Steam transport: " + reason); _call = 0; api.error = reason; _pending.push_back({TransportEventType::Disconnected, 0, {}, reason}); }
};
}

bool initializeSteam(const std::filesystem::path &runtime, std::string &error) {
    if (api.ready) return true;
    try {
        api.module = LoadLibraryExW(std::filesystem::absolute(runtime).c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        if (!api.module) throw std::runtime_error("Cannot load the x64 Steam runtime beside OdysseyMP");
        api.init = api.symbol<decltype(api.init)>("SteamAPI_InitFlat");
        api.shutdown = api.symbol<decltype(api.shutdown)>("SteamAPI_Shutdown");
        SetEnvironmentVariableA("SteamAppId", "208580");
        SetEnvironmentVariableA("SteamGameId", "208580");
        char message[1024] {};
        if (api.init(message) != 0) throw std::runtime_error(std::string("Steam initialization: ") + message);
        api.ready = true;
        api.mm = api.symbol<void *(*)()>("SteamAPI_SteamMatchmaking_v009")();
        api.friends = api.symbol<void *(*)()>("SteamAPI_SteamFriends_v018")();
        api.user = api.symbol<void *(*)()>("SteamAPI_SteamUser_v023")();
        auto apps = api.symbol<void *(*)()>("SteamAPI_SteamApps_v008")();
        if (!api.mm || !api.friends || !api.user || !apps || !api.symbol<bool (*)(void *, uint32_t)>("SteamAPI_ISteamApps_BIsSubscribedApp")(apps, 208580))
            throw std::runtime_error("Steam account must own KOTOR II");
        api.self = api.symbol<Id (*)(void *)>("SteamAPI_ISteamUser_GetSteamID")(api.user);
        api.name = api.symbol<const char *(*)(void *)>("SteamAPI_ISteamFriends_GetPersonaName")(api.friends);
        api.sockets = api.symbol<ISteamNetworkingSockets *(*)()>("SteamAPI_SteamNetworkingSockets_SteamAPI_v012")();
        if (!api.self || !api.sockets) throw std::runtime_error("Steam identity or socket interface unavailable");
#define RESOLVE(field, name) api.field = api.symbol<decltype(api.field)>(name)
        api.networking = api.symbol<void *(*)()>("SteamAPI_SteamNetworking_v006")();
        RESOLVE(voiceStart, "SteamAPI_ISteamUser_StartVoiceRecording"); RESOLVE(voiceStop, "SteamAPI_ISteamUser_StopVoiceRecording");
        RESOLVE(voiceAvailable, "SteamAPI_ISteamUser_GetAvailableVoice"); RESOLVE(voiceGet, "SteamAPI_ISteamUser_GetVoice");
        RESOLVE(voiceDecode, "SteamAPI_ISteamUser_DecompressVoice"); RESOLVE(voiceRate, "SteamAPI_ISteamUser_GetVoiceOptimalSampleRate");
        RESOLVE(p2pSend, "SteamAPI_ISteamNetworking_SendP2PPacket"); RESOLVE(p2pAvailable, "SteamAPI_ISteamNetworking_IsP2PPacketAvailable");
        RESOLVE(p2pRead, "SteamAPI_ISteamNetworking_ReadP2PPacket"); RESOLVE(p2pAccept, "SteamAPI_ISteamNetworking_AcceptP2PSessionWithUser");
        RESOLVE(friendName, "SteamAPI_ISteamFriends_GetFriendPersonaName");
        RESOLVE(dispatchInit, "SteamAPI_ManualDispatch_Init"); RESOLVE(getPipe, "SteamAPI_GetHSteamPipe");
        RESOLVE(runFrame, "SteamAPI_ManualDispatch_RunFrame"); RESOLVE(next, "SteamAPI_ManualDispatch_GetNextCallback");
        RESOLVE(freeCallback, "SteamAPI_ManualDispatch_FreeLastCallback"); RESOLVE(callResult, "SteamAPI_ManualDispatch_GetAPICallResult");
        RESOLVE(createLobby, "SteamAPI_ISteamMatchmaking_CreateLobby"); RESOLVE(joinLobby, "SteamAPI_ISteamMatchmaking_JoinLobby");
        RESOLVE(leaveLobby, "SteamAPI_ISteamMatchmaking_LeaveLobby"); RESOLVE(owner, "SteamAPI_ISteamMatchmaking_GetLobbyOwner");
        RESOLVE(memberLimit, "SteamAPI_ISteamMatchmaking_GetLobbyMemberLimit");
        RESOLVE(memberCount, "SteamAPI_ISteamMatchmaking_GetNumLobbyMembers"); RESOLVE(member, "SteamAPI_ISteamMatchmaking_GetLobbyMemberByIndex");
        RESOLVE(getData, "SteamAPI_ISteamMatchmaking_GetLobbyData"); RESOLVE(setData, "SteamAPI_ISteamMatchmaking_SetLobbyData");
        RESOLVE(joinable, "SteamAPI_ISteamMatchmaking_SetLobbyJoinable"); RESOLVE(inviteDialog, "SteamAPI_ISteamFriends_ActivateGameOverlayInviteDialog");
        RESOLVE(presence, "SteamAPI_ISteamFriends_SetRichPresence");
        api.overlay = reinterpret_cast<decltype(api.overlay)>(GetProcAddress(api.module, "SteamAPI_ISteamFriends_ActivateGameOverlay"));
#undef RESOLVE
        api.dispatchInit(); api.pipe = api.getPipe(); api.sockets->InitAuthentication();
        info("STEAM_READY name=" + api.name + " identity=" + std::to_string(api.self));
        return true;
    } catch (const std::exception &e) { error = e.what(); shutdownSteam(); return false; }
}
void shutdownSteam() {
    if (active) return; // transports must die before the Steam API
    if (api.recording && api.voiceStop) api.voiceStop(api.user);
    if (api.ready && api.shutdown) api.shutdown();
    if (api.module) FreeLibrary(api.module);
    api = Api {};
}
void pumpSteam() {
    if (!api.ready) return;
    api.runFrame(api.pipe);
    Callback c {};
    for (int n = 0; n < 256 && api.next(api.pipe, &c); ++n) {
        if (c.data && c.type == SteamNetConnectionStatusChangedCallback_t::k_iCallback && c.size == sizeof(SteamNetConnectionStatusChangedCallback_t) && active) {
            SteamNetConnectionStatusChangedCallback_t s; std::memcpy(&s, c.data, sizeof(s)); active->status(s);
        } else if (c.data && c.type == 1202 /* P2PSessionRequest_t */ && c.size >= 8) {
            Id peer {}; std::memcpy(&peer, c.data, 8);
            if (peer != api.self && api.inLobby(peer) && api.networking) api.p2pAccept(api.networking, peer);
        } else if (c.data && c.type == 333 && c.size >= 16) {
            std::memcpy(&api.invite, c.data, 8);
        } else if (c.data && c.type == 337 && c.size >= 264) {
            std::string command(reinterpret_cast<char *>(c.data + 8), 256);
            command.resize(command.find('\0') == std::string::npos ? command.size() : command.find('\0'));
            const std::string prefix = "+connect_lobby ";
            if (command.rfind(prefix, 0) == 0) {
                std::string id = command.substr(prefix.size());
                if (!id.empty() && id.size() <= 20 && id.find_first_not_of("0123456789") == std::string::npos) {
                    try { api.invite = std::stoull(id); } catch (...) {}
                }
            }
        } else if (c.data && c.type == 703 && c.size >= 16) {
            Id call; int type, bytes;
            std::memcpy(&call, c.data, 8); std::memcpy(&type, c.data + 8, 4); std::memcpy(&bytes, c.data + 12, 4);
            auto abandoned = api.abandoned.find(call);
            if (abandoned != api.abandoned.end()) {
                unsigned char data[32] {}; bool failed = false;
                if (type == abandoned->second && bytes >= 16 && bytes <= 32 && api.callResult(api.pipe, call, data, bytes, type, &failed) && !failed) {
                    Id lobby {}; std::memcpy(&lobby, data + (type == 513 ? 8 : 0), 8);
                    if (lobby && lobby != api.lobby) api.leaveLobby(api.mm, lobby);
                }
                api.abandoned.erase(abandoned);
            } else if (active) active->completed(call, type, bytes);
        }
        api.freeCallback(api.pipe);
    }
}
uint64_t takeSteamInvite() { auto id = api.invite; api.invite = 0; return id; }
uint64_t steamLobby() { return api.lobby; }
uint64_t steamIdentity() { return api.self; }
bool steamHostClosed() { return api.hostClosed; }
std::string steamLastError() { return api.error; }
int steamPlayerCount() { return api.ready && api.lobby ? std::clamp(api.memberCount(api.mm, api.lobby), 0, 8) : 0; }
std::string steamSessionMode() { return api.ready && api.lobby ? std::string(api.getData(api.mm, api.lobby, "mode")) : ""; }
std::string steamPersonaName() { return api.name; }
std::string steamDiagnostic() {
    if (!api.ready) return "Steam unavailable";
    SteamNetAuthenticationStatus_t auth {}; api.sockets->GetAuthenticationStatus(&auth);
    return "Steam ready; lobby=" + std::to_string(api.lobby) + "; mode=" + steamSessionMode() + "; players=" + std::to_string(steamPlayerCount()) +
        "; capacity=" + std::to_string(api.lobby ? api.memberLimit(api.mm, api.lobby) : 0) + "; auth=" + std::to_string(static_cast<int>(auth.m_eAvail)) + " " + auth.m_debugMsg + (api.error.empty() ? "" : "; error=" + api.error);
}
bool openSteamFriends() { if (!api.ready || !api.overlay) return false; api.overlay(api.friends, "Friends"); return true; }
bool openSteamInvite() { if (!api.ready || !api.lobby || !active || !active->isHost()) return false; api.inviteDialog(api.friends, api.lobby); return true; }
void setSteamVoiceRecording(bool enabled) {
    enabled = enabled && api.ready && api.lobby && api.networking;
    if (enabled == api.recording) return;
    if (!enabled && api.recording) api.voiceStop(api.user);
    // Drop captured tails when closing/opening the microphone, so a later
    // press cannot transmit speech left over from an earlier screen/session.
    if (api.ready && api.voiceAvailable && api.voiceGet) {
        for (int n = 0; n < 4; ++n) {
            uint32_t bytes = 0, written = 0;
            if (api.voiceAvailable(api.user, &bytes, nullptr, 0) != 0 || !bytes || bytes > 65536) break;
            std::vector<uint8_t> discarded(bytes);
            if (api.voiceGet(api.user, true, discarded.data(), bytes, &written, false, nullptr, 0, nullptr, 0) != 0) break;
        }
    }
    if (enabled) api.voiceStart(api.user);
    api.recording = enabled;
}
void setSteamVoiceLabels(std::vector<std::string> labels) { api.voiceLabels = std::move(labels); }
std::vector<std::string> steamVoiceLabels() { return api.voiceLabels; }
std::vector<SteamVoiceFrame> pollSteamVoice() {
    std::vector<SteamVoiceFrame> output;
    if (!api.ready || !api.networking) return output;
    constexpr int channel = 37;
    // Establish the separate legacy voice route when peers enter the lobby,
    // without recording the microphone or delaying the first spoken packet.
    for (auto it = api.voicePeers.begin(); it != api.voicePeers.end();) {
        if (!api.inLobby(*it)) it = api.voicePeers.erase(it); else ++it;
    }
    for (int i = 0; i < steamPlayerCount(); ++i) {
        Id peer = api.member(api.mm, api.lobby, i);
        if (peer && peer != api.self && !api.voicePeers.count(peer)) {
            const char hello[] = "FBVH";
            if (api.p2pSend(api.networking, peer, hello, 4, 0, channel)) api.voicePeers.insert(peer);
        }
    }

    static uint32_t sequence = 0;
    static auto last = Clock::time_point {};
    auto now = Clock::now();
    static auto lastPoll = Clock::time_point {};
    if (now - lastPoll < std::chrono::milliseconds(20)) return output;
    lastPoll = now;
    if (api.recording && now - last >= std::chrono::milliseconds(20)) {
        last = now; uint32_t available = 0;
        if (api.voiceAvailable(api.user, &available, nullptr, 0) == 0 && available > 0 && available <= 65536) {
            std::vector<uint8_t> compressed(available); uint32_t written = 0;
            if (api.voiceGet(api.user, true, compressed.data(), available, &written, false, nullptr, 0, nullptr, 0) == 0 && written) {
                ++sequence; uint16_t count = static_cast<uint16_t>((written + 1099) / 1100);
                int members = steamPlayerCount();
                for (int m = 0; m < members; ++m) {
                    Id peer = api.member(api.mm, api.lobby, m); if (!peer || peer == api.self) continue;
                    for (uint16_t part = 0; part < count; ++part) {
                        size_t size = std::min<size_t>(1100, written - static_cast<size_t>(part) * 1100);
                        std::vector<uint8_t> packet(12 + size);
                        std::memcpy(packet.data(), "FBV1", 4); std::memcpy(packet.data() + 4, &sequence, 4);
                        std::memcpy(packet.data() + 8, &part, 2); std::memcpy(packet.data() + 10, &count, 2);
                        std::memcpy(packet.data() + 12, compressed.data() + static_cast<size_t>(part) * 1100, size);
                        api.p2pSend(api.networking, peer, packet.data(), static_cast<uint32_t>(packet.size()), 0, channel);
                    }
                }
            }
        }
    }
    struct Assembly { uint32_t sequence {}; uint16_t count {}; std::map<uint16_t, std::vector<uint8_t>> parts; Clock::time_point seen; bool complete {}; };
    static std::map<Id, Assembly> assemblies;
    for (auto i = assemblies.begin(); i != assemblies.end();) {
        if (!api.inLobby(i->first) || now - i->second.seen > std::chrono::seconds(2)) i = assemblies.erase(i); else ++i;
    }
    for (int n = 0; n < 64; ++n) {
        uint32_t size = 0;
        if (!api.p2pAvailable(api.networking, &size, channel)) break;
        // A malformed oversized packet must still be drained without allocating unbounded memory.
        std::vector<uint8_t> packet(std::min<uint32_t>(size, 1048576)); Id peer = 0; uint32_t read = 0;
        if (!api.p2pRead(api.networking, packet.data(), static_cast<uint32_t>(packet.size()), &read, &peer, channel)) break;
        if (peer == api.self || !api.inLobby(peer) || read < 13 || read > 1112 || std::memcmp(packet.data(), "FBV1", 4)) continue;
        uint32_t seq {}; uint16_t part {}, count {};
        std::memcpy(&seq, packet.data() + 4, 4); std::memcpy(&part, packet.data() + 8, 2); std::memcpy(&count, packet.data() + 10, 2);
        if (!count || count > 60 || part >= count) continue;
        auto &a = assemblies[peer];
        if (a.count && seq != a.sequence && static_cast<int32_t>(seq - a.sequence) <= 0) continue;
        if (a.sequence != seq || !a.count) { a = Assembly {}; a.sequence = seq; a.count = count; }
        if (a.complete || a.count != count) continue;
        a.seen = now; a.parts[part] = std::vector<uint8_t>(packet.begin() + 12, packet.begin() + read);
        if (a.parts.size() != count) continue;
        std::vector<uint8_t> compressed;
        for (const auto &p : a.parts) compressed.insert(compressed.end(), p.second.begin(), p.second.end());
        a.complete = true; a.parts.clear();
        if (compressed.size() > 65536) continue;
        uint32_t rate = api.voiceRate(api.user);
        if (rate < 8000 || rate > 48000) continue;
        SteamVoiceFrame frame; frame.peer = peer; frame.name = api.friendName(api.friends, peer); frame.rate = rate;
        frame.pcm.resize(262144); uint32_t decoded = 0;
        if (api.voiceDecode(api.user, compressed.data(), static_cast<uint32_t>(compressed.size()), frame.pcm.data(), static_cast<uint32_t>(frame.pcm.size()), &decoded, rate) != 0 || !decoded || decoded % 2 || decoded > rate * 2) continue;
        frame.pcm.resize(decoded); output.push_back(std::move(frame));
    }
    return output;
}
std::unique_ptr<ITransport> createSteamHostTransport(int max, const std::string &mode, std::string &error) {
    if (!api.ready) { error = "Steam is not initialized"; return nullptr; }
    try { auto t = std::make_unique<SteamTransport>(true, std::clamp(max, 1, 7), mode); if (!t->start(0)) throw std::runtime_error("Steam hosting failed"); return t; }
    catch (const std::exception &e) { error = e.what(); return nullptr; }
}
std::unique_ptr<ITransport> createSteamClientTransport(uint64_t lobby, std::string &error) {
    if (!api.ready || !lobby) { error = "Steam or lobby unavailable"; return nullptr; }
    try { auto t = std::make_unique<SteamTransport>(false, 0, ""); if (!t->start(lobby)) throw std::runtime_error("Steam join request failed"); return t; }
    catch (const std::exception &e) { error = e.what(); return nullptr; }
}
}
#else
namespace reone::net {
bool initializeSteam(const std::filesystem::path &, std::string &e) { e = "Steam support unavailable in this build"; return false; }
bool steamHostClosed() { return false; } std::string steamLastError() { return {}; }
int steamPlayerCount() { return 0; } std::string steamSessionMode() { return {}; }
void setSteamVoiceRecording(bool) {} std::vector<SteamVoiceFrame> pollSteamVoice() { return {}; }
void setSteamVoiceLabels(std::vector<std::string>) {} std::vector<std::string> steamVoiceLabels() { return {}; }
void shutdownSteam() {} void pumpSteam() {} uint64_t takeSteamInvite() { return 0; } uint64_t steamLobby() { return 0; } uint64_t steamIdentity() { return 0; }
std::string steamPersonaName() { return {}; } std::string steamDiagnostic() { return "Steam unavailable"; } bool openSteamInvite() { return false; } bool openSteamFriends() { return false; }
std::unique_ptr<ITransport> createSteamHostTransport(int, const std::string &, std::string &e) { e = "Steam unavailable"; return nullptr; }
std::unique_ptr<ITransport> createSteamClientTransport(uint64_t, std::string &e) { e = "Steam unavailable"; return nullptr; }
}
#endif
