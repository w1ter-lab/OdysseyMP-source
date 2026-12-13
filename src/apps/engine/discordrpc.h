#pragma once
#include <cstdint>

namespace discordrpc {
bool Publish(const wchar_t* details, const wchar_t* state, int players = 1, int capacity = 2, uint64_t lobby = 0);
void Poll();
uint64_t TakeInvite();
bool InvitesReady();
const wchar_t* LastError();
void Clear();
#ifdef ODMP_DISCORD_RPC_TESTS
void AttachPipeForTesting(void* pipe);
#endif
}
