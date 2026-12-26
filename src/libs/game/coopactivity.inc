// Display only. Menu reports never grant access to any item or interaction.
Activity CoopSession::localMenuActivity() const {
    if (_game.levelUpInProgress()) return Activity::LevelUp;
    switch (_game.subScreenId()) {
    case 1: return Activity::Equipment;
    case 2: return Activity::Inventory;
    default: return Activity::Idle;
    }
}

Activity CoopSession::activityFor(uint32_t localId) const {
    uint32_t id = isHost() ? localId : _ids.host(localId).value_or(0);
    auto it = _partyActivity.actors.find(id);
    return it == _partyActivity.actors.end() ? Activity::Idle : it->second;
}

void CoopSession::toggleObjective(const std::string &plotId) {
    if (!isHost() || !hasLobbyRules() || plotId.empty()) return;
    auto &journal = _game.journal();
    for (const auto &quest : journal.quests()) {
        if (quest.plotId != plotId || journal.isCompleted(plotId)) continue;
        _partyJournal.pinned = _partyJournal.pinned == plotId ? "" : plotId;
        _lastJournalBytes.clear();
        _nextJournalCheck = 0;
        ++_journalRevision;
        return;
    }
}

// Read-only projection. Guests never write quest flags or import host save data.
void CoopSession::syncJournal(const std::set<uint32_t> &peers) {
    if (!_game.isTSL()) return;
    const auto now = chatNow();
    const bool resend = peers != _activityPeers || _partyJournal.generation != _generation;
    if (!resend && now < _nextJournalCheck) return;
    _nextJournalCheck = now + .35;
    auto &journal = _game.journal();
    const auto &quests = journal.quests();
    if (!resend && !_lastJournalBytes.empty() && _partyJournal.quests.size() == quests.size() &&
        std::equal(quests.begin(), quests.end(), _partyJournal.quests.begin(),
            [](const auto &a, const auto &b) { return a.plotId == b.plotId && a.state == b.state; })) return;
    PartyJournal board;
    board.generation = _generation;
    for (const auto &quest : journal.quests()) {
        if (quest.plotId.empty() || quest.plotId.size() > 128) continue;
        const bool done = journal.isCompleted(quest.plotId);
        board.quests.push_back({quest.plotId, quest.state, done});
        if (!done && quest.plotId == _partyJournal.pinned) board.pinned = quest.plotId;
    }
    auto bytes = encode(board);
    if (bytes.empty() || (!resend && bytes == _lastJournalBytes)) return;
    _partyJournal = std::move(board);
    ++_journalRevision;
    for (auto &[key, c] : _clients)
        if (!c.replaced && peers.count(c.clientId)) send(key, bytes);
    _lastJournalBytes = std::move(bytes);
}

// Poll alongside network traffic: menus can remain open while simulation is paused.
void CoopSession::updatePartyActivity() {
    if (_config.midnightSignal || _config.dedicated) return;
    if (isClient()) {
        if (!_hostConnection || _clientState != ClientState::Joined || !_moduleLoaded ||
            !_loadedGeneration || _loadedGeneration != _module.generation) {
            _sentMenu = {};
            return;
        }
        MenuActivity report {_loadedGeneration, localMenuActivity()};
        if (_sentMenu.menu != report.menu || _sentMenu.generation != report.generation) {
            send(_hostConnection, encode(report));
            _sentMenu = report;
        }
        return;
    }
    if (!_generation || !_game.module() || _game.module() != _hostModule.lock()) return;
    PartyActivity next;
    next.generation = _generation;
    auto host = _game.party().getLeader();
    Activity own = localMenuActivity();
    if (!_pcSpeaker) {
        if (_game.currentScreen() == Game::Screen::Store) own = Activity::Trading;
        if (_game.currentScreen() == Game::Screen::Upgrade) own = Activity::Workbench;
        if (_game.currentScreen() == Game::Screen::Conversation && _game._conversation &&
            _game._conversation == static_cast<Conversation *>(_game._computer.get())) own = Activity::Terminal;
    }
    if (host && own != Activity::Idle) next.actors[host->id()] = own;
    std::set<uint32_t> peers;
    for (auto &[key, c] : _clients) {
        if (!c.welcomed || c.replaced || !c.clientId || c.loadedGeneration != _generation) continue;
        peers.insert(c.clientId);
        auto id = hostControlledId(c);
        if (!id || next.actors.size() >= kMaxPartyEntries) continue;
        auto menu = _guestMenus.find(c.clientId);
        Activity a = menu == _guestMenus.end() ? Activity::Idle : menu->second;
        if (c.storeOpen) a = Activity::Trading;
        else if (c.benchOpen) a = Activity::Workbench;
        else if (c.terminalControl && _game.currentScreen() == Game::Screen::Conversation &&
                 _game._conversation && _game._conversation == static_cast<Conversation *>(_game._computer.get()))
            a = Activity::Terminal;
        if (a != Activity::Idle) next.actors[id] = a;
    }
    syncJournal(peers);
    if (peers == _activityPeers && next.generation == _partyActivity.generation &&
        next.actors == _partyActivity.actors) return;
    _activityPeers = std::move(peers);
    _partyActivity = std::move(next);
    auto bytes = encode(_partyActivity);
    for (auto &[key, c] : _clients)
        if (!c.replaced && _activityPeers.count(c.clientId)) send(key, bytes);
}
