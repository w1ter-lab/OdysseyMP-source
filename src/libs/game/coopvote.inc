// Match the ordered reply IDs across localized clients, never translated text.
uint32_t CoopSession::voteFingerprint() {
    // Story replicas also carry the host actor ID for camera framing. Only
    // the authoritative side uses a nonzero speaker to mean a handoff.
    if (!_replyVoting || _config.dedicated || _config.midnightSignal || (isHost() && _pcSpeaker) || _clientTerminal ||
        _game._screen != Game::Screen::Conversation || !_game._conversation ||
        _game._conversation != static_cast<Conversation *>(_game._dialog.get()) ||
        !_game._conversation->isReplyListShown() || coopPersonalConversation(_game)) return 0;
    auto s = _game._conversation->inspectionState();
    if (!s.dialog || !s.entry || s.paused || s.replies.size() < 2 || s.replies.size() > kMaxReplies) return 0;
    uint32_t hash = 2166136261u;
    auto mix = [&](uint32_t value) { hash = (hash ^ value) * 16777619u; };
    for (unsigned char c : s.dialog->resRef) mix(c);
    // Some scripted entries are synthetic. Only vote on rows the host replicates.
    auto index = [](const auto &nodes, auto *node) {
        for (size_t i = 0; i < nodes.size(); ++i)
            if (&nodes[i] == node) return int(i);
        return -1;
    };
    int entry = index(s.dialog->entries, s.entry);
    if (entry < 0) return 0;
    mix(entry);
    for (auto *reply : s.replies) {
        int id = index(s.dialog->replies, reply);
        if (id < 0) return 0;
        mix(id);
    }
    return hash ? hash : 1;
}

void CoopSession::voteTick() {
    auto key = voteFingerprint();
    bool changed = key != _votePrompt.fingerprint;
    if (changed) {
        info("Co-op dialogue list: " + std::to_string(key));
        _votes.clear();
        if (++_voteSerial == 0) ++_voteSerial;
        _votePrompt = {key ? _voteSerial : 0u, key, 0};
    }
    if (!key && !changed) return;
    for (auto &[connection, c] : _clients) {
        if (!c.welcomed || !c.clientId || c.replaced || c.loadedGeneration != _generation || c.terminalControl) {
            _votes.erase(c.clientId);
            continue;
        }
        if (!key || _votes.emplace(c.clientId, 0).second) {
            send(connection, encode(_votePrompt));
            info("Co-op dialogue prompt: player=" + std::to_string(c.clientId));
        }
    }
}

void CoopSession::hostVote(HostClient &client, const DialogueVote &vote) {
    auto it = _votes.find(client.clientId);
    if (it == _votes.end() || client.replaced || client.terminalControl || client.loadedGeneration != _generation ||
        vote.round != _votePrompt.round || voteFingerprint() != _votePrompt.fingerprint ||
        vote.choice > _game._conversation->inspectionState().replies.size() || it->second == vote.choice) return;
    it->second = vote.choice;
    auto ack = _votePrompt;
    ack.choice = vote.choice;
    send(client.connection, encode(ack));
    info("Co-op dialogue vote: round=" + std::to_string(vote.round) + " player=" +
         std::to_string(client.clientId) + " choice=" + std::to_string(vote.choice));
}
