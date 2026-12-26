// Host-owned exchange. Only IDs and amounts cross from client to host. Items never leave
// their current owner until both players accept the same frozen offer.
namespace {
constexpr int kWalletLimit = CoopSession::ExchangePanel::walletLimit;
bool transferable(Game &game, const Item &item) {
    return item.isRuntimeLive() && !item.plotFlag() && !item.isEquipped() &&
           !item.isInfinite() && !item.isCredits() && !item.remainingCharges() &&
           !item.blueprintResRef().empty() && item.blueprintResRef().size() <= 16 &&
           item.stackSize() > 0 && item.stackSize() <= 65535 &&
           !item.localizedName().empty() && game.services().resource.gffs.get(item.blueprintResRef(), resource::ResType::Uti);
}

ExchangeRow exchangeRow(const Item &item) {
    auto title = stripChatControls(item.localizedName());
    if (title.empty() || !validUtf8(title)) title = item.blueprintResRef();
    ExchangeRow row {item.id(), cutUtf8(title, 82), item.localizedNameRef(), static_cast<uint16_t>(item.stackSize())};
    if (auto icon = item.icon()) {
        auto &name = icon->name();
        if (name.size() <= 16 && std::all_of(name.begin(),name.end(),[](unsigned char c) {
            return std::isalnum(c) || c == '_' || c == '-';
        })) row.icon = name;
    }
    return row;
}
}

CoopSession::HostClient *CoopSession::exchangeClient(uint32_t id) {
    if (id) for (auto &[key, c] : _clients)
        if (c.clientId == id && c.welcomed && !c.replaced) return &c;
    return nullptr;
}

std::shared_ptr<Creature> CoopSession::exchangeActor(uint32_t id) {
    if (!freeMode() || _config.midnightSignal || _hostDefeated || !_game.module() ||
        _game.currentScreen() != Game::Screen::InGame || _inModuleSnapshot) return {};
    auto actor = _game.party().actualPlayer();
    if (id) {
        auto c = exchangeClient(id);
        if (!c || !c->guestReceived || !c->guestId || c->loadedGeneration != _generation ||
            c->storeOpen || c->viewing || c->terminalControl || !_guests.count(c->name) ||
            hostControlledId(*c) != c->guestId) return {};
        actor = _game.getObjectById<Creature>(c->guestId);
    }
    if (!actor || !actor->isRuntimeLive() || actor->isDead() || actor->isInCombat()) return {};
    return actor;
}

bool CoopSession::exchangeValid(const Exchange &d) {
    if (d.generation != _generation || d.expires <= chatNow()) return false;
    auto a = exchangeActor(d.sides[0].player), b = exchangeActor(d.sides[1].player);
    return a && b && a != b && a->id() == d.sides[0].actor && b->id() == d.sides[1].actor &&
           glm::distance(a->position(), b->position()) <= 8.f;
}

void CoopSession::exchangeSend(uint32_t id, const ExchangeView &v) {
    if (!id) exchangeReceive(v);
    else if (auto c = exchangeClient(id)) send(c->connection, encode(v));
}

void CoopSession::exchangeClose(uint32_t token, ExchangePhase phase) {
    auto it = _exchanges.find(token);
    if (it == _exchanges.end()) return;
    auto deal = std::move(it->second);
    _exchanges.erase(it);
    // A completed deal carries its own receipt, even if the panel was just dismissed.
    if (phase == ExchangePhase::Done) return exchangePublish(deal, true);
    for (auto &side : deal.sides) exchangeSend(side.player, {phase, token});
}

void CoopSession::exchangeTick() {
    for (auto it = _exchanges.begin(); it != _exchanges.end();) {
        auto &d = (it++)->second;
        if (!exchangeValid(d)) exchangeClose(d.token, ExchangePhase::Cancelled);
    }
}

// Evaluate the actual recipient on the host. Compare one active slot, not the party leader.
static void compareExchangeItem(ExchangeRow &row, const Creature &recipient, const Item &item, ServicesView &services) {
    using S = InventorySlots;
    for (int slot : {S::body, S::head, S::hands, S::belt, S::implant, S::rightArm, S::leftArm, S::rightWeapon, S::leftWeapon}) {
        auto verdict = evaluateEquipmentCandidate(recipient, slot, &item);
        if (!verdict.visible) continue;
        using R = EquipmentCandidateReason;
        if (verdict.valid) {
            row.fit = verdict.action == EquipmentCandidateAction::EquipAndClearOffHand ? ExchangeFit::ClearsOffHand : ExchangeFit::Fits;
        } else if (verdict.reason == R::MissingRequiredFeat) row.fit = ExchangeFit::MissingFeat;
        else if (verdict.reason == R::WrongBodyType || verdict.reason == R::SubraceDenied) row.fit = ExchangeFit::Body;
        else if (verdict.reason == R::NonEquippable) row.fit = ExchangeFit::Restricted;
        else row.fit = ExchangeFit::Incompatible;
        auto equipped = recipient.getEquippedItem(verdict.actualSlot);
        auto before = equipped ? equipmentBonuses(*equipped, services) : EquipmentBonuses{};
        if (equipped) {
            auto current = exchangeRow(*equipped);
            row.equippedName = current.label;
            row.equippedRef = std::max(-1, current.nameRef);
        }
        auto after = equipmentBonuses(item, services);
        static_assert(std::tuple_size<EquipmentBonuses>::value == std::tuple_size<decltype(row.bonusDelta)>::value);
        for (size_t i = 0; i < after.size(); ++i) row.bonusDelta[i] = after[i] - before[i];
        return;
    }
}

void CoopSession::exchangePublish(const Exchange &d, bool completed) {
    for (int i = 0; i < 2; ++i) {
        auto &me = d.sides[i], &other = d.sides[1-i];
        ExchangeView v;
        v.phase = me.locked && other.locked ? ExchangePhase::Review : ExchangePhase::Edit;
        if (completed) v.phase = ExchangePhase::Done;
        v.token = d.token;
        v.wallet = me.player ? _guests.at(exchangeClient(me.player)->name).credits : _game.party().gold();
        v.mine = me.credits;
        v.theirs = other.credits;
        v.partner = chatName(other.player ? exchangeClient(other.player)->name :
                            (_config.playerName.empty() ? "Host" : _config.playerName));
        v.locked = me.locked;
        v.accepted = me.accepted;
        v.incoming = other.stacks;
        if (!completed && !v.incoming.empty()) {
            auto recipient = exchangeActor(me.player);
            if (recipient) for (auto &row : v.incoming)
                if (auto item = _game.getObjectById<Item>(row.id))
                    compareExchangeItem(row, *recipient, *item, _game.services());
        }
        if (me.locked) v.rows = me.stacks;
        else {
            auto actor = exchangeActor(me.player);
            for (auto &item : actor->items())
                if (item && transferable(_game, *item) && v.rows.size() < kMaxInventoryItems)
                    v.rows.push_back(exchangeRow(*item));
        }
        exchangeSend(me.player, v);
    }
}

// Inspect only locked offers. Derive bonuses from the actual instance, never from a guest's text.
static void describeExchangeItem(ExchangeRow &row, const Item &item, ServicesView &services) {
    row.descriptionRef = std::max(-1, item.displayDescriptionRef());
    auto add = [&](std::string text) {
        if (!validUtf8(text)) return;
        std::replace(text.begin(), text.end(), '\n', ' ');
        text = stripChatControls(text);
        while (!text.empty()) {
            if (row.details.size() == 47) { row.details.emplace_back("..."); break; }
            if (row.details.size() >= 48) break;
            auto chunk = cutUtf8(text, kMaxStringBytes);
            if (chunk.size() < text.size()) {
                auto split = chunk.rfind(' ');
                if (split != std::string::npos && split > 0) chunk.resize(split);
            }
            row.details.push_back(chunk);
            text.erase(0, chunk.size());
            boost::trim_left(text);
        }
    };
    auto lines = buildItemDescriptionLines(item, services);
    for (size_t i = item.localizedName().empty() ? 0 : 1; i < lines.size(); ++i) {
        if (lines[i] == "Description" && row.descriptionRef >= 0) break;
        add(lines[i]);
    }
}

void CoopSession::exchangeRequest(uint32_t id, const ExchangeRequest &r) {
    if (!isHost() || !freeMode() || _config.midnightSignal) return;
    using A = ExchangeAction;
    auto actor = exchangeActor(id);
    auto busy = [&](uint32_t who) {
        for (auto &[token, d] : _exchanges)
            for (auto &side : d.sides) if (side.player == who) return true;
        return false;
    };
    if (r.action == A::Browse || r.action == A::Invite) {
        if (busy(id)) return;
        auto now = chatNow();
        if (r.action == A::Browse && _lastBrowse.count(id) && now - _lastBrowse[id] < .35) return;
        if (r.action == A::Invite && (!_lastBrowse.count(id) || now - _lastBrowse.at(id) > 90)) {
            exchangeSend(id, {ExchangePhase::Unavailable});
            return;
        }
        if (r.action == A::Browse) _lastBrowse[id] = now;
        ExchangeView v;
        auto add = [&](uint32_t who, const std::string &name) {
            if (!actor || id == who || busy(who)) return;
            auto partner = exchangeActor(who);
            if (partner && partner != actor && glm::distance(partner->position(),actor->position()) <= 8.f)
                v.rows.push_back({who, chatName(name)});
        };
        add(0, _config.playerName.empty() ? "Host" : _config.playerName);
        for (auto &[key, c] : _clients) if (c.clientId) add(c.clientId, c.name);
        if (r.action == A::Browse) {
            exchangeSend(id, v);
            return;
        }
        if (std::none_of(v.rows.begin(),v.rows.end(),[&](auto &row){return row.id == r.peer;})) {
            exchangeSend(id, {ExchangePhase::Unavailable});
            return;
        }
        _lastBrowse.erase(id);
        auto &d = _exchanges[++_exchangeSerial];
        d.token = _exchangeSerial;
        d.generation = _generation;
        d.expires = now + 90;
        d.sides[0] = {id, actor->id()};
        d.sides[1] = {r.peer, exchangeActor(r.peer)->id()};
        exchangePublish(d);
        return;
    }

    auto it = _exchanges.find(r.token);
    if (it == _exchanges.end()) return;
    auto &d = it->second;
    auto &me = d.sides[d.sides[0].player == id ? 0 : 1];
    if (me.player != id) return;
    auto cancel = [&]() { exchangeClose(r.token, ExchangePhase::Cancelled); };
    if (r.action == A::Cancel || !exchangeValid(d)) return cancel();
    if (r.action == A::Offer && !me.locked) {
        const int funds = id ? _guests.at(exchangeClient(id)->name).credits : _game.party().gold();
        if (r.items.size() > 3 || r.credits > kWalletLimit || funds < int(r.credits)) return cancel();
        for (auto pick : r.items) {
            auto item = _game.getObjectById<Item>(pick.id);
            if (!item || item->owner() != actor->id() || !transferable(_game, *item) ||
                !pick.quantity || pick.quantity > item->stackSize()) return cancel();
            auto row = exchangeRow(*item);
            describeExchangeItem(row, *item, _game.services());
            me.originalSizes.push_back(row.quantity);
            row.quantity = pick.quantity;
            me.stacks.push_back(row);
        }
        me.credits = r.credits;
        me.locked = true;
    } else if (r.action == A::Accept && d.sides[0].locked && d.sides[1].locked && !me.accepted) {
        me.accepted = true;
        if (d.sides[0].accepted && d.sides[1].accepted) {
            bool ok = exchangeCommit(d);
            exchangeClose(r.token, ok ? ExchangePhase::Done : ExchangePhase::Cancelled);
            return;
        }
    } else return;
    exchangePublish(d);
}

bool CoopSession::exchangeCommit(const Exchange &d) {
    std::shared_ptr<Creature> actors[2];
    std::vector<std::shared_ptr<Item>> items[2];
    int balances[2] {};
    if (d.sides[0].stacks.empty() && d.sides[1].stacks.empty() &&
        d.sides[0].credits == d.sides[1].credits) return false;
    for (int i = 0; i < 2; ++i) {
        auto &side = d.sides[i];
        auto &other = d.sides[1-i];
        auto actor = actors[i] = exchangeActor(side.player);
        auto client = exchangeClient(side.player);
        auto funds = client ? _guests.at(client->name).credits : _game.party().gold();
        if (funds < 0 || funds > kWalletLimit || static_cast<int>(side.credits) > funds) return false;
        balances[i] = funds - int(side.credits) + int(other.credits);
        if (balances[i] > kWalletLimit) return false;
        auto total = actor->items().size() + other.stacks.size();
        if (client) total += actor->equipment().size() + client->unresolvedGuestItems.size();
        for (auto &row : side.stacks) {
            const auto original = side.originalSizes.at(items[i].size());
            auto item = _game.getObjectById<Item>(row.id);
            if (!item || !transferable(_game, *item) || item->owner() != actor->id() ||
                exchangeRow(*item).label != row.label || item->stackSize() != original || !row.quantity || row.quantity > original ||
                std::find(actor->items().begin(), actor->items().end(), item) == actor->items().end() ||
                std::find(items[i].begin(), items[i].end(), item) != items[i].end()) return false;
            // Do not complete a deal with different bonuses than the ones reviewed.
            auto current = exchangeRow(*item);
            describeExchangeItem(current, *item, _game.services());
            if (current.details != row.details || current.descriptionRef != row.descriptionRef) return false;
            if (original == row.quantity) --total; // Only a whole stack frees a slot.
            items[i].push_back(item);
        }
        if (total > (client ? kMaxGuestItems : kMaxInventoryItems)) return false;
    }
    // Keep originals intact until every new stack has an owner. Do not merge during rollback.
    std::shared_ptr<Item> moved[2][3];
    try {
        for (int i = 0; i < 2; ++i) for (size_t j = 0; j < items[i].size(); ++j) {
            auto &source = items[i][j];
            auto quantity = d.sides[i].stacks[j].quantity;
            auto &part = moved[i][j];
            if (quantity == source->stackSize()) {
                actors[i]->removeItemStack(source);
                part = source;
            } else {
                part = _game.newItemClone(*source);
                part->setStackSize(quantity);
            }
            actors[1-i]->addReplicatedStack(part);
        }
    } catch (const std::exception &) {
        for (int i = 0; i < 2; ++i) for (size_t j = 0; j < items[i].size(); ++j) {
            auto &part = moved[i][j];
            if (!part) continue;
            if (part->owner() == actors[1-i]->id()) actors[1-i]->removeItemStack(part);
            if (part == items[i][j]) actors[i]->addReplicatedStack(part);
            else _game.destroyRuntimeObjectGraph(part);
        }
        return false;
    }
    for (int i = 0; i < 2; ++i) for (size_t j = 0; j < items[i].size(); ++j)
        if (moved[i][j] != items[i][j])
            items[i][j]->setStackSize(d.sides[i].originalSizes[j] - d.sides[i].stacks[j].quantity);
    for (int i = 0; i < 2; ++i) {
        if (auto c = exchangeClient(d.sides[i].player)) _guests.at(c->name).credits = balances[i];
        else {
            int delta = balances[i] - _game.party().gold();
            if (delta > 0) _game.party().giveGold(delta);
            else if (delta < 0) _game.party().takeGold(-delta);
        }
    }
    for (auto &side : d.sides) if (auto c = exchangeClient(side.player)) {
        hostSyncGuest(*c, true);
        hostSendGuestInventory(*c);
    }
    info("Co-op: exchange committed #" + std::to_string(d.token));
    return true;
}
void CoopSession::ExchangePanel::filterRows() {
    stopDrag();
    hover = pressed = -1;
    cursor = firstRow = 0;
    view.rows.clear();
    auto needle = tradeName(query);
    auto name = [](const auto &row){return tradeName(row.label.substr(0,row.label.rfind("  x")));};
    for (auto &row : catalog) {
        if (category==4 && row.quantity<2) continue;
        if (category>0 && category<4 && categories.at(row.id)!=category) continue;
        if (!needle.empty() && name(row).find(needle)==std::string::npos) continue;
        view.rows.push_back(row);
    }
    if (order) std::stable_sort(view.rows.begin(),view.rows.end(),[&](const auto &a,const auto &b){
        if (order==2 && a.quantity!=b.quantity) return a.quantity>b.quantity;
        return name(a)<name(b);
    });
}

void CoopSession::exchangeSearch(std::string text, bool backspace) {
    auto &ui = _exchange;
    if (!ui.visible || !ui.searching || ui.pending || ui.view.locked || ui.view.phase!=ExchangePhase::Edit) return;
    if (backspace) {
        if (ui.query.empty()) return;
        ui.query=cutUtf8(ui.query,ui.query.size()-1);
    } else {
        if (!validUtf8(text)) return;
        ui.query=cutUtf8(ui.query+(text==" " ? text : stripChatControls(text)),48);
    }
    ui.filterRows();
}

void CoopSession::exchangeReceive(const ExchangeView &v) {
    using P = ExchangePhase;
    auto &ui = _exchange;
    const bool same = v.token && v.token == ui.view.token;
    if (v.phase == P::Done && v.token && std::any_of(_exchangeHistory.begin(), _exchangeHistory.end(),
        [&](const ExchangeView &entry) { return entry.token == v.token; })) return;
    bool active = ui.visible || ui.pending;
    if (!same || v.locked) {
        int inspecting = ui.inspecting, page = ui.detailPage;
        bool comparing = ui.comparing;
        ui = {};
        if (same && v.phase == P::Review && inspecting >= 0 && size_t(inspecting) < v.incoming.size()) {
            ui.inspecting = inspecting;
            ui.detailPage = page;
            ui.comparing = comparing && v.incoming[inspecting].fit != ExchangeFit::None;
        }
    }
    ui.pressed = ui.hover = -1;
    ui.stopDrag();
    ui.view = v;
    ui.categories.clear();
    // A partner can lock their offer while we type. Never apply the draft to a different row.

    for (auto list : {&ui.view.rows, &ui.view.incoming}) {
        for (auto &row : *list) {
            if (!row.quantity) continue;
            if (row.nameRef >= 0) {
                auto title = stripChatControls(_game.services().resource.strings.getText(row.nameRef));
                if (!title.empty() && validUtf8(title)) row.label = cutUtf8(title,82);
            }
            row.label += "  x" + std::to_string(row.quantity);
            // Own inventory uses local instances. Never interpret a remote id as a local one.
            if (list == &ui.view.rows && !v.locked) {
                ui.categories[row.id]=3;
                uint32_t local = row.id;
                if (!isHost()) {
                    auto it = _invHost.find(row.id);
                    if (it == _invHost.end()) continue;
                    local = it->second;
                }
                if (auto item = _game.getObjectById<Item>(local)) {
                    ui.categories[row.id]=(item->isEquippable(InventorySlots::rightWeapon) ||
                        item->isEquippable(InventorySlots::leftWeapon)) ? 1 : item->isEquippable() ? 2 : 3;
                    describeExchangeItem(row, *item, _game.services());
                }
            }
            if (row.equippedRef >= 0) {
                auto name = stripChatControls(_game.services().resource.strings.getText(row.equippedRef));
                if (!name.empty() && validUtf8(name)) row.equippedName = cutUtf8(name,82);
            }
            const auto *language = std::getenv("FORCEBOND_GAME_LANGUAGE");
            bool ru = language && std::string_view(language) == "ru";
            std::vector<std::string> wrapped;
            auto append = [&](std::string text) {
                std::replace(text.begin(), text.end(), '\n', ' ');
                text = stripChatControls(text);
                if (!validUtf8(text)) return;
                if (ru) {
                    for (auto [en, local] : {std::pair{"Feats Granted:", "Получаемые навыки:"}, {"Defense Bonus:", "Бонус к защите:"},
                             {"Armor Proficiency: Heavy", "Ношение тяжёлой брони"},
                             {"Armor Proficiency: Medium", "Ношение средней брони"},
                             {"Armor Proficiency: Light", "Ношение лёгкой брони"},
                             {"User Limitation: Human", "Только для людей"},
                             {"User Limitation: Droid", "Только для дроидов"},
                             {"User Limitation:", "Ограничение:"},
                             {"Attack Modifier:", "Модификатор атаки:"}, {"Damage Bonus:", "Бонус к урону:"},
                             {"Saves:", "Спасброски:"}, {"Damage Immunity:", "Иммунитет к урону:"},
                             {"Immunity:", "Иммунитет:"}, {"Damage Resistance:", "Сопротивление урону:"},
                             {"Regeneration:", "Регенерация:"}, {"Activate Item:", "Активация предмета:"},
                             {"Range:", "Дальность:"}, {"On Hit:", "При попадании:"},
                             {"Requirements / Restrictions:", "Требования и ограничения:"}, {"Damage:", "Урон:"},
                             {"Feats Required:", "Необходимые навыки:"}, {"Description", "Описание"},
                             {"Special / Properties:", "Особые свойства:"}, {"Skills:", "Навыки:"}, {"Attributes:", "Характеристики:"}})
                        if (boost::starts_with(text, en)) { text.replace(0, std::string_view(en).size(), local); break; }
                    auto value = text.find(": ");
                    value = value == std::string::npos ? 0 : value + 2;
                    for (auto [en, local] : {std::pair{"Fire ", "Огонь "}, {"Cold ", "Холод "}, {"Energy ", "Энергия "},
                             {"Bludgeoning ", "Дробящий "}, {"Piercing ", "Колющий "}, {"Slashing ", "Режущий "},
                             {"Fortitude ", "Стойкость "}, {"Will ", "Воля "}, {"Reflex ", "Реакция "},
                             {"Strength ", "Сила "}, {"Dexterity ", "Ловкость "}, {"Constitution ", "Телосложение "},
                             {"Intelligence ", "Интеллект "}, {"Wisdom ", "Мудрость "}, {"Charisma ", "Харизма "}}) {
                        auto length = std::string_view(en).size();
                        if (!text.compare(value, length, en)) { text.replace(value, length, local); break; }
                    }
                }
                std::string current;
                std::vector<std::string> words;
                boost::split(words, text, boost::is_any_of(" "));
                for (auto &part : words) {
                    if (part.empty()) continue;
                    if (!current.empty() && current.size() + part.size() >= (ru ? 88u : 54u)) {
                        wrapped.push_back(current);
                        current.clear();
                    }
                    if (!current.empty()) current += ' ';
                    current += part;
                }
                if (!current.empty()) wrapped.push_back(current);
            };
            for (size_t i = 0; i < row.details.size();) {
                size_t next = i + 1;
                while (next < row.details.size() && row.details[next] == row.details[i]) ++next;
                append(row.details[i] + (next > i+1 ? "  (x" + std::to_string(next-i) + ")" : ""));
                i = next;
            }
            if (row.descriptionRef >= 0) {
                auto text = _game.services().resource.strings.getText(row.descriptionRef);
                if (!text.empty()) {
                    append("Description");
                    append(text);
                }
            }
            row.details = std::move(wrapped);
        }
    }
    if (v.phase == P::Done && v.token && !v.partner.empty() && v.rows.size() <= 3) {
        _exchangeHistory.push_front(ui.view);
        if (_exchangeHistory.size() > 20) _exchangeHistory.pop_back();
    }
    if (!v.locked && v.phase==P::Edit) {
        ui.catalog = ui.view.rows;
        auto editing = ui.editingStack;
        ui.filterRows();
        if (editing) {
            auto it=std::find_if(ui.view.rows.begin(),ui.view.rows.end(),[&](auto &r){return r.id==editing;});
            if (it==ui.view.rows.end()) ui.editingStack=0;
            else { ui.cursor=int(it-ui.view.rows.begin()); ui.firstRow=std::max(0,ui.cursor-5); }
        }
    }
    if (!v.locked && !v.rows.empty()) ui.cursor = std::min(ui.cursor, int(v.rows.size())-1);
    ui.firstRow = std::clamp(ui.firstRow,0,std::max(0,int(v.rows.size())-6));
    ui.pending = false;
    ui.visible = active && v.phase <= P::Review;
    ui.until = chatNow() + (v.phase <= P::Review ? 90.0 : v.phase == P::Done ? 6.0 : 4.0);
}

std::vector<CoopSession::ExchangeButton> CoopSession::exchangeButtons(bool ru) const {
    using K = ExchangeKey;
    using P = ExchangePhase;
    const auto &ui = _exchange;
    const auto &v = ui.view;
    std::vector<ExchangeButton> out;
    auto add = [&](K key,int x,int y,int width,std::string label,int index=0,int height=23) {
        out.push_back({key,index,x,y,width,height,std::move(label)});
    };
    if (!ui.visible) {
        if (ui.invited(chatNow())) {
            add(K::Open,-175,-141,168,keyName(_game.keymap().keyFor(KeyAction::CoopTrade)) + (ru?"  Открыть":"  Open"));
            add(K::Cancel,7,-141,168,ru?"Отклонить":"Decline");
        }
        return out;
    }
    if (ui.inspecting >= 0) {
        auto &row = v.incoming.at(ui.inspecting);
        if (v.incoming.size()>1) {
            add(K::Less,-281,116,76,ru?"< Пред.":"< Prev");
            add(K::More,-199,116,76,ru?"След. >":"Next >");
        }
        if (!ui.comparing && row.details.size()>8) {
            add(K::Up,-110,116,56,"-");
            add(K::Down,-49,116,56,"+");
        }
        if (row.fit != ExchangeFit::None)
            add(K::History,19,116,136,ui.comparing?(ru?"Tab  Свойства":"Tab  Details"):(ru?"Tab  Сравнить":"Tab  Compare"));
        add(K::Cancel,161,116,124,ru?"Esc  Назад":"Esc  Back");
    } else if (ui.receipt >= 0) {
        add(K::Up,-250,94,58,"<");
        add(K::Down,-185,94,58,">");
        add(K::History,-119,94,173,ru?"Tab  Игроки":"Tab  Players");
        add(K::Cancel,62,94,188,ru?"Esc  Закрыть":"Esc  Close");
    } else if (ui.editingStack || ui.creditPad) {
        for (int i=0;i<10;++i) add(K::Digit,-284+i*32,136,29,std::to_string((i+1)%10),(i+1)%10);
        add(K::Digit,38,136,49,"<-",10);
        bool valid = ui.creditPad ? !ui.invalidBalance() : ui.draftCount>=0 && ui.draftCount<=v.rows.at(ui.cursor).quantity;
        if (valid) add(K::Submit,93,136,91,ru?"Применить":"Apply");
        add(K::Cancel,190,136,94,ru?"Назад":"Back");
    } else {
        const bool browse = v.phase==P::Browse;
        if (!browse && !v.locked && !ui.pending) {
            static const char *en[]={"All items","Weapons","Equipment","Other","Stacks"};
            static const char *ruNames[]={"Все предметы","Оружие","Снаряжение","Прочее","Стопки"};
            static const char *sortEn[]={"Default order","Name A-Z","Quantity (high)"};
            static const char *sortRu[]={"По умолчанию","По названию","По количеству"};
            auto label=ui.query.empty()?std::string(ru?"Поиск":"Search"):ui.query;
            add(K::Search,-305,-177,218,label+(ui.searching?" |":""),0,28);
            add(K::Category,-81,-177,141,std::string(ru?ruNames[ui.category]:en[ui.category])+" >",0,28);
            add(K::Sort,66,-177,144,std::string(ru?sortRu[ui.order]:sortEn[ui.order])+" >",0,28);
            add(K::ResetFilters,216,-177,89,ru?"Сброс":"Reset",0,28);
        }
        if (!v.locked) {
            int first = ui.firstRow;
            for (int i=first;i<std::min(first+6,int(v.rows.size()));++i) {
                int y=(browse?-83:-55)+23*(i-first);
                if (browse) add(K::Player,-285,y,270,"",i,22);
                else {
                    add(K::Stack,-285,y,193,"",i,22);
                    add(K::Count,-92,y,77,"",i,22);
                }
            }
            if (v.rows.size()>6) {
                add(K::Up,-152,78,60,ru?"Вверх":"Up",0,19);
                add(K::Down,-87,78,64,ru?"Вниз":"Down",0,19);
            }
        }
        for (int i=0;i<int(v.incoming.size());++i) add(K::Preview,15,-55+23*i,268,"",i,22);
        if (browse) add(K::History,-285,136,157,ru?"Tab  История":"Tab  History");
        else if (!v.locked) add(K::Credits,-285,136,157,ru?"Кредиты":"Credits");
        if (!ui.pending && !ui.invalidBalance()) {
            if (v.phase==P::Review && !v.accepted)
                add(K::Confirm,-285,136,170,ru?"Подтвердить":"Confirm trade");
            else if (!v.locked && (!browse || !v.rows.empty()))
                add(K::Submit,-90,136,178,browse?(ru?"Пригласить":"Invite"):(ru?"Предложить":"Lock offer"));
        }
        add(K::Cancel,125,136,160,ru?"Esc  Отмена":"Esc  Cancel");
    }
    return out;
}

void CoopSession::exchangeMouse(ExchangeMouse action, float x, float y) {
    using K = ExchangeKey;
    using M = ExchangeMouse;
    auto &ui = _exchange;
    if (!ui.visible && !ui.invited(chatNow())) return;
    if (action==M::Back && ui.searching) { ui.searching=false; return; }
    if (action==M::Press) ui.searching=false;
    if (action == M::Back && ui.dragRow >= 0) {
        ui.stopDrag();
        ui.hover = ui.pressed = -1;
        return;
    }
    if (action == M::Back) {
        ui.hover = ui.pressed = -1;
        return exchangeKey(ui.receipt >= 0 ? K::History : K::Cancel);
    }
    auto scroll = [&](K key) {
        if (ui.receipt >= 0 || ui.inspecting >= 0) return exchangeKey(key);
        if (ui.pending || ui.creditPad || ui.editingStack || ui.view.locked || ui.view.rows.size()<=6) return;
        ui.firstRow = std::clamp(ui.firstRow + (key==K::Up?-1:1),0,int(ui.view.rows.size())-6);
        ui.cursor = std::clamp(ui.cursor,ui.firstRow,ui.firstRow+5);
    };
    if (action == M::ScrollUp || action == M::ScrollDown) {
        ui.hover = ui.pressed = -1;
        ui.stopDrag();
        return scroll(action == M::ScrollUp ? K::Up : K::Down);
    }
    if (action == M::Press) ui.stopDrag();
    if (ui.dragRow >= 0 && (action == M::Move || action == M::Release)) {
        ui.dragX = x;
        ui.dragY = y;
        if (std::abs(x-ui.pressX)>5 || std::abs(y-ui.pressY)>5) ui.dragging = true;
        if (ui.dragging) {
            ui.hover = -1;
            if (action == M::Move) return;
            int index = ui.dragRow;
            ui.stopDrag();
            ui.pressed = -1;
            if (!ui.overDrop() || ui.pending || ui.view.locked || ui.editingStack || ui.creditPad ||
                ui.view.phase != ExchangePhase::Edit || size_t(index) >= ui.view.rows.size()) return;
            ui.cursor = index;
            auto &row = ui.view.rows[index];
            if (ui.stackLimit()) return;
            if (row.quantity > 1) return exchangeKey(K::History);
            if (std::none_of(ui.selected.begin(),ui.selected.end(),[&](auto pick){return pick.id==row.id;}))
                exchangeKey(K::Toggle);
            return;
        }
        if (action == M::Release) ui.stopDrag();
    }
    int pressed = ui.pressed;
    if (action != M::Move) ui.pressed = -1;
    ui.hover = -1;
    for (auto &button : exchangeButtons(false)) {
        if (x<button.x || x>=button.x+button.width || std::abs(y-button.y)>=button.height*.5f) continue;
        ui.hover = button.id();
        if (action == M::Press) {
            ui.pressed = ui.hover;
            if (button.action == K::Stack && !ui.pending) {
                ui.dragRow = button.index;
                ui.pressX = x;
                ui.pressY = y;
            }
        }
        if (action != M::Release || pressed != ui.hover || (ui.pending && button.action!=K::Cancel)) return;
        ui.hover = -1;
        switch (button.action) {
        case K::Search: ui.searching=true; return;
        case K::Category: ui.category=(ui.category+1)%5; return ui.filterRows();
        case K::Sort: ui.order=(ui.order+1)%3; return ui.filterRows();
        case K::ResetFilters: ui.query.clear(); ui.category=ui.order=0; return ui.filterRows();
        case K::Up: case K::Down: return scroll(button.action);
        case K::Player: ui.cursor = button.index; return;
        case K::Stack: ui.cursor = button.index; return exchangeKey(K::Toggle);
        case K::Count: ui.cursor = button.index; return exchangeKey(K::History);
        case K::Credits: ui.previousCredits = ui.credits; ui.credits = 0; ui.creditPad = true; return;
        case K::Digit: return exchangeDigit(button.index==10?-1:button.index);
        case K::Confirm: return exchangeKey(K::Submit);
        case K::Preview:
            exchangeKey(K::Inspect);
            if (ui.inspecting>=0) {
                ui.inspecting = button.index;
                ui.comparing = ui.view.incoming.at(button.index).fit != ExchangeFit::None;
            }
            return;
        default: return exchangeKey(button.action);
        }
    }
}

void CoopSession::exchangeDigit(int digit) {
    auto &ui = _exchange;
    if (ui.inspecting >= 0 || !ui.visible || ui.pending || ui.view.locked || ui.view.phase != ExchangePhase::Edit) return;
    if (ui.editingStack) {
        if (digit < 0) ui.draftCount = ui.draftCount < 10 ? -1 : ui.draftCount / 10;
        else if (digit <= 9 && ui.draftCount < 100000)
            ui.draftCount = std::max(0, ui.draftCount) * 10 + digit;
        return;
    }
    if (digit < 0) ui.credits /= 10;
    // Keep an unaffordable amount visible until corrected. Nine digits always exceed the cap.
    else if (digit <= 9 && ui.credits < 100000000u)
        ui.credits = ui.credits * 10 + digit;
}

void CoopSession::exchangeKey(ExchangeKey key) {
    using K = ExchangeKey;
    using P = ExchangePhase;
    using A = ExchangeAction;
    auto &ui = _exchange;
    auto &v = ui.view;
    if (ui.searching) { ui.searching=false; return; }
    if (ui.dragRow >= 0) {
        ui.stopDrag();
        ui.pressed = ui.hover = -1;
        return;
    }
    if (ui.pending && ui.until > chatNow() && key != K::Cancel) return;
    if (ui.creditPad) {
        if (key == K::Cancel) ui.credits = ui.previousCredits;
        else if (key != K::Submit || ui.invalidBalance()) return;
        ui.creditPad = false;
        return;
    }
    if (ui.visible && !v.incoming.empty() && !ui.editingStack) {
        if (ui.inspecting >= 0) {
            if (key == K::Cancel || key == K::Inspect) ui.inspecting = -1;
            else if (key == K::Less || key == K::More) {
                int count = int(v.incoming.size());
                ui.inspecting = (ui.inspecting + count + (key == K::Less ? -1 : 1)) % count;
                ui.detailPage = 0;
                ui.comparing = v.incoming[ui.inspecting].fit != ExchangeFit::None;
            } else if (key == K::History && v.incoming[ui.inspecting].fit != ExchangeFit::None) {
                ui.comparing = !ui.comparing;
            } else if (!ui.comparing && (key == K::Up || key == K::Down)) {
                const auto &lines = v.incoming.at(ui.inspecting).details;
                ui.detailPage = std::clamp(ui.detailPage + (key == K::Up ? -1 : 1), 0, std::max(0,(int(lines.size())-1)/8));
            }
            return;
        }
        if (key == K::Inspect) {
            ui.inspecting = 0;
            ui.comparing = v.incoming.front().fit != ExchangeFit::None;
            ui.detailPage = 0;
            return;
        }
    }
    if (ui.visible && v.phase == P::Edit && !v.locked && !v.rows.empty()) {
        const auto &row = v.rows.at(ui.cursor);
        if (ui.editingStack) {
            if (key == K::Cancel || key == K::History) {
                ui.editingStack = 0;
            } else if (key == K::Submit && ui.draftCount >= 0 && ui.draftCount <= row.quantity &&
                       row.id == ui.editingStack && !ui.stackLimit()) {
                auto it = std::find_if(ui.selected.begin(), ui.selected.end(), [&](auto pick) { return pick.id == row.id; });
                const auto count = static_cast<uint16_t>(ui.draftCount);
                if (it == ui.selected.end()) {
                    if (count) ui.selected.push_back({row.id, count});
                } else if (count) it->quantity = count;
                else ui.selected.erase(it);
                ui.editingStack = 0;
            }
            return;
        }
        if (key == K::History && !ui.stackLimit()) {
            ui.editingStack = row.id;
            ui.draftCount = -1;
            return;
        }
    }
    if (ui.visible && v.phase == P::Browse) {
        if (key == K::History) {
            ui.receipt = ui.receipt < 0 ? 0 : -1;
            return;
        }
        if (ui.receipt >= 0 && key != K::Cancel) {
            if (key == K::Up || key == K::Down)
                ui.receipt = std::clamp(ui.receipt + (key == K::Up ? -1 : 1), 0, std::max(0,int(_exchangeHistory.size())-1));
            return;
        }
    }
    ExchangeRequest req;
    req.token = v.token;
    if (key == K::Open) {
        if (v.token && v.phase <= P::Review && ui.until > chatNow()) {
            ui.visible = true;
            return;
        }
        req.action = A::Browse;
    } else if (key == K::Cancel) {
        ui = {};
        if (!req.token) return;
        req.action = A::Cancel;
    } else if (!ui.visible) return;
    else if (key == K::Up || key == K::Down) {
        ui.cursor = std::clamp(ui.cursor + (key == K::Up ? -1 : 1), 0, std::max(0,int(v.rows.size())-1));
        ui.firstRow = std::clamp(ui.firstRow,std::max(0,ui.cursor-5),ui.cursor);
        return;
    } else if (v.phase == P::Browse && key == K::Submit && !v.rows.empty()) {
        req.action = A::Invite;
        req.peer = v.rows.at(ui.cursor).id;
    } else if (v.phase == P::Edit && !v.locked) {
        if ((key == K::Less || key == K::More || key == K::Toggle) && !v.rows.empty()) {
            const auto &row = v.rows.at(ui.cursor);
            auto it = std::find_if(ui.selected.begin(), ui.selected.end(), [&](auto pick) { return pick.id == row.id; });
            if (it == ui.selected.end()) {
                if (ui.selected.size() < 3 && key != K::Less)
                    ui.selected.push_back({row.id, key == K::Toggle ? row.quantity : uint16_t(1)});
            } else if (key == K::Toggle || (key == K::Less && it->quantity == 1)) {
                ui.selected.erase(it);
            } else if (key == K::Less) {
                --it->quantity;
            } else if (it->quantity < row.quantity) {
                ++it->quantity;
            }
            return;
        }
        if (key != K::Submit || ui.invalidBalance()) return;
        req.action = A::Offer;
        req.items = ui.selected;
        req.credits = ui.credits;
    } else if (v.phase == P::Review && !v.accepted && key == K::Submit) {
        if (ui.invalidBalance()) return;
        req.action = A::Accept;
    } else return;
    ui.pending = key != K::Cancel;
    ui.until = chatNow() + 5;
    if (isHost()) exchangeRequest(0, req);
    else if (_clientState == ClientState::Joined && _hostConnection) send(_hostConnection, encode(req));
}
