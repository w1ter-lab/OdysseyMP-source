/* Copyright (c) 2026 OdysseyMP contributors. GPL-3.0-or-later. */
#pragma once
#include "reone/net/bytes.h"
#include "reone/net/protocol.h"
#include <map>
#include <stdexcept>

namespace reone::game {
inline constexpr const char *kGuestCheckpointFile = "forcebond-guests.bin";
inline constexpr size_t kMaxSavedGuests = 40;
using GuestCheckpoint = std::map<std::string, net::GuestCharacter>;
inline std::vector<uint8_t> encodeGuestCheckpoint(const GuestCheckpoint &guests, bool personalInventory) {
    if (guests.size() > kMaxSavedGuests) throw std::runtime_error("too many saved guest characters");
    net::ByteWriter w; w.u32(0x31474346); w.boolean(personalInventory); w.u16(static_cast<uint16_t>(guests.size()));
    for (const auto &[identity, guest] : guests) {
        auto bytes = net::encode(guest);
        if (identity.empty() || identity.size() > 128 || bytes.empty() || bytes.size() > net::kMaxGuestCharacterBytes)
            throw std::runtime_error("invalid saved guest character");
        w.str(identity); w.u32(static_cast<uint32_t>(bytes.size()));
        for (auto b : bytes) w.u8(b);
    }
    return w.bytes();
}
inline bool decodeGuestCheckpoint(const std::vector<uint8_t> &bytes, bool personalInventory, GuestCheckpoint &out) {
    if (bytes.size() > 700000) return false;
    net::ByteReader r(bytes, 128);
    if (r.u32() != 0x31474346 || r.boolean() != personalInventory) return false;
    auto count = r.u16(); if (count > kMaxSavedGuests) return false;
    GuestCheckpoint parsed;
    for (int i = 0; i < count; ++i) {
        auto id = r.str(); auto size = r.u32();
        if (!r.ok() || id.empty() || size > net::kMaxGuestCharacterBytes || size > r.remaining()) return false;
        std::vector<uint8_t> payload; payload.reserve(size);
        for (uint32_t n = 0; n < size; ++n) payload.push_back(r.u8());
        net::GuestCharacter guest;
        if (!net::decode(payload, guest) || !parsed.emplace(std::move(id), std::move(guest)).second) return false;
    }
    if (!r.ok() || !r.atEnd()) return false;
    out = std::move(parsed); return true;
}
} // namespace reone::game
