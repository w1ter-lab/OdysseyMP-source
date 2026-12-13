#pragma once

#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace reone::game {

// Server-side routing for active Roleplay locations. A visit identifies one
// loading attempt, including when a player returns to the same location.
class RoleplayLocations {
public:
    using PlayerId = uint32_t;
    using VisitId = uint64_t;

    explicit RoleplayLocations(std::set<std::string> locations) :
        _locations(std::move(locations)) {}

    std::optional<VisitId> beginVisit(PlayerId player, const std::string &location) {
        if (!player || !_locations.count(location) ||
            _lastVisit == std::numeric_limits<VisitId>::max()) {
            return std::nullopt;
        }
        const auto visit = ++_lastVisit;
        _players.insert_or_assign(player, Visit {location, visit, false, {}, {}});
        return visit;
    }

    // Registered exits belong to a specific location, even when two maps use
    // the same exit tag. The client never gets to supply the destination.
    bool registerExit(const std::string &source, const std::string &exit, const std::string &destination) {
        if (exit.empty() || source == destination || !_locations.count(source) || !_locations.count(destination)) {
            return false;
        }
        return _exits.emplace(std::make_pair(source, exit), destination).second;
    }

    using Checkpoint = std::vector<uint8_t>;

    struct Travel {
        std::string destination;
        VisitId visit;
    };

    std::optional<Travel> beginTravel(PlayerId player, const std::string &exit, Checkpoint checkpoint) {
        const auto current = _players.find(player);
        if (current == _players.end() || !current->second.loaded || checkpoint.empty()) {
            return std::nullopt;
        }
        const auto route = _exits.find({current->second.location, exit});
        if (route == _exits.end()) {
            return std::nullopt;
        }
        if (_lastVisit == std::numeric_limits<VisitId>::max()) {
            return std::nullopt;
        }
        const auto visit = ++_lastVisit;
        Visit next {route->second, visit, false, std::move(checkpoint), current->second.location};
        current->second = std::move(next);
        return Travel {route->second, visit};
    }

    // Only the selected destination and current visit can retrieve the snapshot.
    const Checkpoint *travelCheckpoint(PlayerId player, VisitId visit, const std::string &destination) const {
        const auto current = _players.find(player);
        if (current == _players.end() || current->second.id != visit ||
            current->second.loaded || current->second.location != destination ||
            current->second.checkpoint.empty()) {
            return nullptr;
        }
        return &current->second.checkpoint;
    }

    // A failed destination load starts a new visit to the source using the
    // same snapshot. Delayed acknowledgements from the failed map are stale.
    std::optional<Travel> returnToSource(PlayerId player, VisitId visit) {
        auto current = _players.find(player);
        if (current == _players.end() || current->second.id != visit ||
            current->second.loaded || current->second.source.empty() ||
            _lastVisit == std::numeric_limits<VisitId>::max()) {
            return std::nullopt;
        }
        auto &state = current->second;
        state.location = std::move(state.source);
        state.source.clear();
        state.id = ++_lastVisit;
        return Travel {state.location, state.id};
    }

    bool confirmLoaded(PlayerId player, VisitId visit) {
        auto it = _players.find(player);
        if (it == _players.end() || it->second.id != visit) {
            return false;
        }
        it->second.loaded = true;
        it->second.checkpoint.clear();
        it->second.source.clear();
        return true;
    }

    // Replication and commands use the same confirmed location. During a
    // transfer the player belongs to neither map's active audience.
    std::optional<std::string> confirmedLocation(PlayerId player, VisitId visit) const {
        const auto current = _players.find(player);
        if (current == _players.end() || !current->second.loaded || current->second.id != visit) {
            return std::nullopt;
        }
        return current->second.location;
    }

    void disconnect(PlayerId player) {
        _players.erase(player);
    }

    // A command belongs to the visit that produced it. This also rejects
    // commands buffered before a trip away and back to the same location.
    bool acceptsCommand(PlayerId player, VisitId visit, const std::string &location) const {
        return confirmedLocation(player, visit) == location;
    }

    std::vector<PlayerId> recipients(const std::string &location) const {
        std::vector<PlayerId> result;
        for (const auto &[player, visit] : _players) {
            if (visit.loaded && visit.location == location) {
                result.push_back(player);
            }
        }
        return result;
    }

private:
    struct Visit {
        std::string location;
        VisitId id;
        bool loaded;
        Checkpoint checkpoint;
        std::string source;
    };

    std::set<std::string> _locations;
    std::map<std::pair<std::string, std::string>, std::string> _exits;
    std::map<PlayerId, Visit> _players;
    VisitId _lastVisit {0};
};

} // namespace reone::game
