// Both Story modes use the same actor validation. Only the host chooses a
// consumable, advances treatment and changes hit points.
std::shared_ptr<Creature> CoopSession::aidActor(uint32_t player) {
    if (!player) return _config.dedicated ? nullptr : _game.party().getLeader();
    auto c = exchangeClient(player);
    if (!c || c->loadedGeneration != _generation || c->terminalControl || c->storeOpen || c->viewing) return {};
    auto id = hostControlledId(*c);
    return id ? _game.getObjectById<Creature>(id) : nullptr;
}

bool CoopSession::aidAllowed(const Creature &helper, const Creature &target) {
    if (!_game.module() || !_game.module()->area() || _hostDefeated || _inModuleSnapshot ||
        _game.currentScreen() != Game::Screen::InGame || _config.midnightSignal ||
        !helper.isRuntimeLive() || helper.isDead() || helper.currentHitPoints() <= 0 ||
        helper.isKnockedDown() || helper.isMovementRestricted() || !target.isRuntimeLive() ||
        !target.isDead() || glm::distance(helper.position(),target.position()) > kAidRange) return false;
    bool player = !_config.dedicated && _game.party().getLeader().get() == &target;
    for (auto &[key, c] : _clients) {
        if (c.welcomed && !c.replaced && c.loadedGeneration == _generation && hostControlledId(c) == target.id())
            player = true;
    }
    return player && _game.module()->area()->hasLineOfSight(helper,target);
}

std::vector<CoopSession::AidMarker> CoopSession::aidMarkers() const {
    std::vector<AidMarker> result;
    if (_config.midnightSignal || partyDefeated()) return result;
    auto leader = _game.party().getLeader();
    if (!leader) return result;
    float best = kAidRange;
    int nearest = -1;
    auto ownId = isHost() ? leader->id() : controlledHostId();
    // Avoid constructing a full character look and status icons per frame.
    auto add = [&](const std::shared_ptr<Object> &object, uint32_t id) {
        if (!object || !object->isDead() || !object->isRuntimeLive()) return;
        Presence p {object, {}, 0, id == ownId};
        AidMarker marker;
        marker.target = p.object;
        marker.own = p.own;
        marker.distance = glm::distance(leader->position(), p.object->position());
        for (auto &[helper, s] : _aidProgress) {
            if (s.target != id) continue;
            marker.percent = s.percent;
            marker.helping = helper == ownId;
        }
        if (!p.own && !leader->isDead() && marker.percent < 0 && marker.distance <= best) {
            best = marker.distance;
            nearest = int(result.size());
        }
        result.push_back(marker);
    };
    if (isHost()) {
        if (!_config.dedicated) add(leader,leader->id());
        for (auto &[key,c] : _clients) {
            if (!c.welcomed || c.replaced || c.loadedGeneration != _generation) continue;
            auto id = hostControlledId(c);
            if (id && id != ownId) add(_game.getObjectById<Creature>(id),id);
        }
    } else {
        for (auto &[id,replica] : _replicas) {
            if (!replica.localId || !replica.state.dead || replica.state.look.playerName.empty()) continue;
            add(_game.getObjectById<Creature>(replica.localId),id);
        }
    }
    if (nearest >= 0) result[nearest].nearest = true;
    return result;
}

void CoopSession::aidKey() {
    auto leader = _game.party().getLeader();
    if (!leader || leader->isDead() || _config.midnightSignal) return;
    auto ownId = isHost() ? leader->id() : controlledHostId();
    AidRequest request;
    if (!_aidProgress.count(ownId)) {
        for (auto &marker : aidMarkers()) {
            if (marker.nearest)
                request.target = isHost() ? marker.target->id() : _ids.host(marker.target->id()).value_or(0);
        }
        if (!request.target) return;
    }
    if (isHost()) aidRequest(0, request.target);
    else if (_clientState == ClientState::Joined && _hostConnection) send(_hostConnection, encode(request));
}

std::optional<AidResult> CoopSession::aidNotice() const {
    return _aidNoticeUntil > chatNow() ? std::optional<AidResult>(_aidResult) : std::nullopt;
}

void CoopSession::aidReceive(const AidState &s) {
    if (s.result == AidResult::Active) {
        _aidProgress[s.helper] = s;
        return;
    }
    _aidProgress.erase(s.helper);
    auto leader = _game.party().getLeader();
    if (!leader) return;
    uint32_t ownId = isHost() ? leader->id() : controlledHostId();
    if (ownId == s.helper || (ownId == s.target && s.result == AidResult::Raised)) {
        _aidResult = s.result;
        _aidNoticeUntil = chatNow() + 2.0;
    }
}

void CoopSession::aidPublish(AidState s) {
    if (s.result != AidResult::Active) {
        auto helper = _game.getObjectById<Creature>(s.helper);
        if (helper && helper->isRuntimeLive() && !helper->isDead()) {
            const Object &actor = *helper;
            auto clip = actor.getAnimationName(AnimationType::FireForgetTreatInjured);
            if (!clip.empty() && actor.getActiveAnimationName() == clip) helper->resumeStateDrivenAnimation();
        }
    }
    aidReceive(s);
    auto bytes = encode(s);
    for (auto &[key, c] : _clients)
        if (c.welcomed && !c.replaced && c.loadedGeneration == _generation) send(c.connection, bytes);
}

void CoopSession::aidRequest(uint32_t player, uint32_t id) {
    if (auto it = _aidAttempts.find(player); it != _aidAttempts.end()) {
        if (!id) {
            auto state = it->second.state;
            _aidAttempts.erase(it);
            state.result = AidResult::Interrupted;
            aidPublish(state);
        }
        return;
    }
    if (!id || _game.isPaused()) return;
    auto helper = aidActor(player);
    auto target = _game.getObjectById<Creature>(id);
    if (!helper || !target || target == helper || !target->isDead()) return;
    AidAttempt a;
    a.state = {helper->id(), id};
    auto reject = [&](AidResult reason) {
        a.state.result = reason;
        if (!player) aidReceive(a.state);
        else if (auto c = exchangeClient(player)) send(c->connection, encode(a.state));
    };
    if (!target->isRaiseable() || !aidAllowed(*helper,*target)) return reject(AidResult::Blocked);
    for (auto &[who, other] : _aidAttempts)
        if (other.state.target == id) return reject(AidResult::Busy);
    auto owner = freeMode() ? helper : _game.party().actualPlayer();
    if (!owner) return;
    const bool droid = target->racialType() == RacialType::Droid;
    // Do not treat antidotes or squad stims as medpacs. Prefer the least
    // expensive tier and reserve one unit per active attempt in a shared bag.
    for (int tier = 1; tier <= 3 && !a.item; ++tier) {
        auto res = std::string(droid ? "g_i_drdrepeqp00" : "g_i_medeqpmnt0") + std::to_string(tier);
        for (auto &item : owner->items()) {
            if (!item || !item->isRuntimeLive() || item->plotFlag() || item->isEquipped() ||
                !boost::iequals(item->blueprintResRef(),res)) continue;
            int reserved = 0;
            for (auto &[who, other] : _aidAttempts) if (other.item == item->id()) ++reserved;
            if (reserved >= item->stackSize()) continue;
            a.item = item->id();
            a.restore = 10 + tier * 10;
            break;
        }
    }
    if (!a.item) return reject(droid ? AidResult::NoKit : AidResult::NoMedpac);
    a.owner = owner->id();
    a.generation = _generation;
    a.origin = helper->position();
    a.hp = helper->currentHitPoints();
    a.damageTick = helper->lastDamageTick();
    helper->face(*target);
    helper->playAnimation(AnimationType::FireForgetTreatInjured);
    _aidAttempts.emplace(player,a);
    aidPublish(a.state);
}

void CoopSession::aidTick() {
    constexpr float duration = 2.5f;
    for (auto it = _aidAttempts.begin(); it != _aidAttempts.end();) {
        auto current = it++;
        auto &a = current->second;
        auto helper = aidActor(current->first);
        auto target = _game.getObjectById<Creature>(a.state.target);
        auto owner = freeMode() ? helper : _game.party().actualPlayer();
        auto item = _game.getObjectById<Item>(a.item);
        bool valid = helper && helper->id() == a.state.helper && target && owner && owner->id() == a.owner &&
                     a.generation == _generation && aidAllowed(*helper,*target) &&
                     glm::distance(helper->position(),a.origin) < .45f && helper->currentHitPoints() >= a.hp &&
                     (helper->lastDamageTick() == a.damageTick || helper->lastDamageTotal() <= 0) &&
                     item && item->isRuntimeLive() && !item->isEquipped() && item->stackSize() > 0 &&
                     std::find(owner->items().begin(), owner->items().end(), item) != owner->items().end();
        if (valid) {
            if (_game.isPaused()) continue;
            a.hp = helper->currentHitPoints();
            a.damageTick = helper->lastDamageTick();
            a.elapsed += _game.tickSeconds();
            if (a.elapsed < duration) {
                auto progress = uint8_t(100 * a.elapsed / duration);
                if (progress >= a.state.percent + 5) {
                    a.state.percent = progress;
                    aidPublish(a.state);
                }
                continue;
            }
        }
        a.state.result = AidResult::Interrupted;
        // A post-combat auto-raise or a different healing action wins the race.
        // Never charge for a refused resurrection.
        if (valid && target->resurrect(a.restore)) {
            bool last = false;
            owner->removeItem(item,last);
            info("Co-op field aid: " + item->blueprintResRef() + " owner=" + std::to_string(owner->id()) +
                 " remaining=" + std::to_string(last ? 0 : item->stackSize()));
            if (last) _game.destroyRuntimeObjectGraph(item);
            a.state.result = AidResult::Raised;
            a.state.percent = 100;
            for (auto &[key,c] : _clients) {
                if (!c.welcomed || !c.guestId || (c.guestId != helper->id() && c.guestId != target->id())) continue;
                hostSyncGuest(c,true);
                if (freeMode()) hostSendGuestInventory(c);
            }
            info("Co-op field aid: raised " + std::to_string(target->id()) + " by " + std::to_string(helper->id()));
        }
        aidPublish(a.state);
        _aidAttempts.erase(current);
    }
}
