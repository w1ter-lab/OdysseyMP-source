// Host-authoritative rules. The client mirror is never loaded from its own preferences.
void CoopSession::loadLobbyRules() {
    if (!isHost() || !hasLobbyRules()) return;
    auto &prefs=_game.userSettings();
    const std::string key=freeMode()?"lobby.plus.":"lobby.story.";
    _config.maxClients=std::clamp(prefs.getInt(key+"guests",_config.maxClients),1,freeMode()?7:2);
    _config.hostOnlyTransitions=prefs.getBool(key+"hostExits",_config.hostOnlyTransitions);
    _guestPause=prefs.getBool(key+"guestPause",false);
    _replyVoting=prefs.getBool(key+"votes",true);
    if (prefs.has(key+"scaling")) _config.enemyScaling=prefs.getBool(key+"scaling",true)?1.f:0.f;
}

bool CoopSession::saveLobbyRules() {
    if (!isHost() || !hasLobbyRules()) return false;
    auto &prefs=_game.userSettings();
    if (prefs.path().empty()) return false;
    const std::string key=freeMode()?"lobby.plus.":"lobby.story.";
    prefs.setInt(key+"guests",_config.maxClients);
    prefs.setBool(key+"hostExits",lobbyHostExits());
    prefs.setBool(key+"votes",lobbyVoting());
    prefs.setBool(key+"scaling",lobbyScaling());
    prefs.setBool(key+"guestPause",_guestPause);
    prefs.save();
    UserSettings saved;
    saved.load(prefs.path());
    return saved.getBool(key+"guestPause",!_guestPause)==_guestPause &&
        saved.getInt(key+"guests",-1)==_config.maxClients &&
        saved.getBool(key+"hostExits",!lobbyHostExits())==lobbyHostExits() &&
        saved.getBool(key+"votes",!lobbyVoting())==lobbyVoting() &&
        saved.getBool(key+"scaling",!lobbyScaling())==lobbyScaling();
}

void CoopSession::sendLobbyRules(HostClient &client) {
    if (!isHost() || !hasLobbyRules() || !client.welcomed || client.replaced) return;
    hostNotice(client,NoticeKind::Info,"FBR1:"+std::to_string(lobbyCapacity())+
        (lobbyScaling()?"1":"0")+(lobbyHostExits()?"1":"0")+(lobbyVoting()?"1":"0")+
        (lobbyGuestPause()?"1":"0")+(lobbyClosed()?"1":"0"));
}

void CoopSession::receiveLobbyRules(const std::string &text) {
    if (!isClient() || (text.size()!=9 && text.size()!=11) || text.compare(0,5,"FBR1:") ||
        text[5]<'2' || text[5]>(freeMode()?'8':'3') || text.find_first_not_of("01",6)!=std::string::npos) return;
    _config.maxClients=text[5]-'1';
    _config.enemyScaling=text[6]=='1'?1.f:0.f;
    _config.hostOnlyTransitions=text[7]=='1';
    _replyVoting=text[8]=='1';
    _guestPause=text.size()==11 && text[9]=='1';
    _joinClosed=text.size()==11 && text[10]=='1';
    _rulesKnown=true;
    info("Lobby rules received "+text);
}

void CoopSession::changeLobbyRule(int index) {
    if (!isHost() || !hasLobbyRules()) return;
    switch (index) {
    case 0: {
        int occupied=int(reservedSeats().size());
        for (auto &[id,c]:_clients) if (c.welcomed && !c.replaced) ++occupied;
        int maximum=freeMode()?7:2;
        _config.maxClients=_config.maxClients>=maximum?std::max(1,occupied):_config.maxClients+1;
        hostUpdateServiceLock();
        break;
    }
    case 1:
        _config.enemyScaling=lobbyScaling()?0.f:1.f;
        _scalePlayers=0; // Recompute on the next normal host update, even if nobody joined.
        break;
    case 2: _config.hostOnlyTransitions=!_config.hostOnlyTransitions; break;
    case 3: _replyVoting=!_replyVoting; break;
    case 4: _guestPause=!_guestPause && !_config.noPause; break;
    case 5: _joinClosed=!_joinClosed; break;
    case 6: // Guided: host handles transitions and pauses.
    case 7: // Cooperative: guests can initiate travel and pause.
        _guestPause=index==7 && !_config.noPause;
        _config.hostOnlyTransitions=index==6;
        _replyVoting=true;
        _config.enemyScaling=1.f;
        _scalePlayers=0;
        break;
    default: return;
    }
    for (auto &[id,c]:_clients) sendLobbyRules(c);
    info("Lobby rule changed "+std::to_string(index));
}

std::vector<CoopSession::ReservedSeat> CoopSession::reservedSeats(uint64_t exceptToken) const {
    std::vector<ReservedSeat> result;
    if (!isHost() || !hasLobbyRules()) return result;
    const auto now=std::chrono::steady_clock::now();
    for (const auto &[token,entry]:_rejoinTokens) {
        if (token==exceptToken || !entry.seatClient || entry.seatUntil<=now) continue;
        result.push_back({entry.seatClient,entry.name,int(std::chrono::ceil<std::chrono::seconds>(entry.seatUntil-now).count())});
    }
    std::sort(result.begin(),result.end(),[](auto &a,auto &b){return a.clientId<b.clientId;});
    return result;
}

bool CoopSession::releaseSeat(uint32_t id) {
    if (!isHost() || !hasLobbyRules() || !id) return false;
    for (auto &[token,entry]:_rejoinTokens) {
        if (entry.seatClient!=id || entry.seatUntil<=std::chrono::steady_clock::now()) continue;
        entry.seatUntil={};
        info("Lobby released seat for client "+std::to_string(id));
        return true;
    }
    return false;
}

int CoopSession::lobbyPing(uint32_t id) const {
    if (_transport && isHost())
        for (const auto &[connection,c]:_clients)
            if (c.welcomed && c.clientId==id) return _transport->pingMs(connection);
    return -1;
}
