/* Adapted from Force Bond DiscordRpc.cpp for the native OdysseyMP app. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <strsafe.h>
#include <cstdint>
#include <string>
#include "discordrpc.h"
#include "discordinvite.h"

namespace discordrpc {
namespace {
HANDLE g_pipe = INVALID_HANDLE_VALUE;
std::wstring g_lastError = L"not connected";
std::uint32_t g_nonce = 0;
InviteInbox g_inbox;
bool g_subscribed = false;

void SetError(const wchar_t* reason, DWORD code = 0) {
    wchar_t text[160] = {};
    if (code) StringCchPrintfW(text, _countof(text), L"%s (Win32 %lu)", reason, code);
    else StringCchCopyW(text, _countof(text), reason);
    g_lastError = text;
}


bool WriteAll(HANDLE pipe, const void* data, DWORD bytes) {
    const auto* current = static_cast<const std::uint8_t*>(data);
    while (bytes) {
        DWORD written = 0;
        if (!WriteFile(pipe, current, bytes, &written, nullptr) || written == 0) return false;
        current += written;
        bytes -= written;
    }
    return true;
}

bool ReadAll(HANDLE pipe, void* data, DWORD bytes) {
    auto* current = static_cast<std::uint8_t*>(data);
    while (bytes) {
        DWORD received = 0;
        if (!ReadFile(pipe, current, bytes, &received, nullptr) || received == 0) return false;
        current += received;
        bytes -= received;
    }
    return true;
}

void Put32(std::uint8_t* data, std::uint32_t value) {
    data[0] = static_cast<std::uint8_t>(value);
    data[1] = static_cast<std::uint8_t>(value >> 8);
    data[2] = static_cast<std::uint8_t>(value >> 16);
    data[3] = static_cast<std::uint8_t>(value >> 24);
}

bool SendFrame(HANDLE pipe, std::uint32_t opcode, const std::string& body) {
    std::uint8_t header[8]{};
    Put32(header, opcode);
    Put32(header + 4, static_cast<std::uint32_t>(body.size()));
    return WriteAll(pipe, header, sizeof(header)) &&
        WriteAll(pipe, body.data(), static_cast<DWORD>(body.size()));
}

bool ReadFrame(HANDLE pipe, std::uint32_t* frameOpcode, std::string* body) {
    std::uint8_t header[8]{};
    if (!ReadAll(pipe, header, sizeof(header))) return false;
    const std::uint32_t opcode = header[0] | (static_cast<std::uint32_t>(header[1]) << 8) |
        (static_cast<std::uint32_t>(header[2]) << 16) |
        (static_cast<std::uint32_t>(header[3]) << 24);
    const std::uint32_t bytes = header[4] | (static_cast<std::uint32_t>(header[5]) << 8) |
        (static_cast<std::uint32_t>(header[6]) << 16) |
        (static_cast<std::uint32_t>(header[7]) << 24);
    if (bytes > 65536) return false;
    *frameOpcode = opcode;
    body->resize(bytes);
    if (bytes == 0) return true;
    return ReadAll(pipe, &(*body)[0], bytes);
}

bool ReadFrameWithTimeout(HANDLE pipe, std::uint32_t* frameOpcode,
    std::string* body, DWORD timeoutMs) {
    const DWORD started = GetTickCount();
    for (;;) {
        DWORD available = 0;
        if (!PeekNamedPipe(pipe, nullptr, 0, nullptr, &available, nullptr)) return false;
        if (available >= 8) {
            std::uint8_t header[8] {}; DWORD peeked = 0;
            if (!PeekNamedPipe(pipe, header, 8, &peeked, nullptr, nullptr) || peeked != 8) return false;
            std::uint32_t length = static_cast<std::uint32_t>(header[4]) | (static_cast<std::uint32_t>(header[5]) << 8) |
                (static_cast<std::uint32_t>(header[6]) << 16) | (static_cast<std::uint32_t>(header[7]) << 24);
            if (length > 65536) return false;
            if (available < 8 + length) {
                if (GetTickCount() - started >= timeoutMs) return false;
                Sleep(10); continue;
            }
            if (!ReadFrame(pipe, frameOpcode, body)) return false;
            if (*frameOpcode == 3) {
                if (!SendFrame(pipe, 4, *body)) return false;
                continue;
            }
            return true;
        }
        if (GetTickCount() - started >= timeoutMs) return false;
        Sleep(10);
    }
}

bool ToUtf8(const wchar_t* value, std::string* output) {
    const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value, -1,
        nullptr, 0, nullptr, nullptr);
    if (size <= 0 || size > 4096) return false;
    std::string buffer(static_cast<std::size_t>(size), '\0');
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value, -1,
            &buffer[0], size, nullptr, nullptr) <= 0) return false;
    buffer.resize(static_cast<std::size_t>(size - 1));
    *output = std::move(buffer);
    return true;
}

std::string EscapeJson(const std::string& value) {
    std::string escaped;
    escaped.reserve(value.size() + 16);
    for (unsigned char c : value) {
        switch (c) {
        case '"': escaped += "\\\""; break;
        case '\\': escaped += "\\\\"; break;
        case '\b': escaped += "\\b"; break;
        case '\f': escaped += "\\f"; break;
        case '\n': escaped += "\\n"; break;
        case '\r': escaped += "\\r"; break;
        case '\t': escaped += "\\t"; break;
        default:
            if (c < 0x20) escaped += ' ';
            else escaped += static_cast<char>(c);
        }
    }
    return escaped;
}

HANDLE Connect() {
    DWORD lastError = ERROR_FILE_NOT_FOUND;
    for (int index = 0; index != 10; ++index) {
        wchar_t name[64] = {};
        // Windows named-pipe clients use \\.\pipe\<name>; the \\?\ device
        // namespace is not the named-pipe namespace and can never reach Discord.
        StringCchPrintfW(name, _countof(name), L"\\\\.\\pipe\\discord-ipc-%d", index);
        if (!WaitNamedPipeW(name, 250)) {
            lastError = GetLastError();
            continue;
        }
        HANDLE pipe = CreateFileW(name, GENERIC_READ | GENERIC_WRITE, 0, nullptr,
            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (pipe != INVALID_HANDLE_VALUE) return pipe;
        lastError = GetLastError();
    }
    SetError(L"Could not open Discord IPC named pipe", lastError);
    return INVALID_HANDLE_VALUE;
}
} // namespace

// Activity events and command acknowledgements share one pipe. Never mistake an
// invite or subscription response for the SET_ACTIVITY acknowledgement.
bool AwaitAck(const std::string &nonce) {
    DWORD started = GetTickCount();
    for (;;) {
        const DWORD elapsed = GetTickCount() - started;
        if (elapsed >= 1500) return false;
        std::uint32_t opcode = 0; std::string body;
        if (!ReadFrameWithTimeout(g_pipe, &opcode, &body, 1500 - elapsed)) return false;
        if (opcode != 1) return false;
        boost::system::error_code ec;
        auto message = boost::json::parse(body, ec);
        if (ec || !message.is_object()) continue;
        g_inbox.dispatch(message);
        auto n = message.as_object().if_contains("nonce");
        if (n && n->is_string() && n->as_string() == nonce) {
            auto evt = message.as_object().if_contains("evt");
            return !evt || *evt != "ERROR";
        }
    }
    return false;
}

void Poll() {
    if (g_pipe == INVALID_HANDLE_VALUE) return;
    for (int n = 0; n < 32; ++n) {
        DWORD available = 0;
        if (!PeekNamedPipe(g_pipe, nullptr, 0, nullptr, &available, nullptr)) { Clear(); return; }
        if (available < 8) return;
        std::uint32_t opcode = 0; std::string body;
        if (!ReadFrameWithTimeout(g_pipe, &opcode, &body, 0)) return;
        if (opcode != 1) { Clear(); return; }
        boost::system::error_code ec;
        auto message = boost::json::parse(body, ec);
        if (!ec) g_inbox.dispatch(message);
    }
}
uint64_t TakeInvite() { auto lobby = g_inbox.pending; g_inbox.pending = 0; return lobby; }
bool InvitesReady() { return g_subscribed; }

bool Publish(const wchar_t* details, const wchar_t* state, int players, int capacity, uint64_t lobby) {
    std::string detailsUtf8, stateUtf8;
    if (!ToUtf8(details, &detailsUtf8) || !ToUtf8(state, &stateUtf8)) {
        SetError(L"text could not be encoded as UTF-8");
        return false;
    }
    if (g_pipe == INVALID_HANDLE_VALUE) {
        g_subscribed = false;
        g_pipe = Connect();
        if (g_pipe == INVALID_HANDLE_VALUE) return false;
        std::string handshake = "{\"v\":1,\"client_id\":\"1558885772889690193\"}";
        std::string response;
        std::uint32_t opcode = 0;
        if (!SendFrame(g_pipe, 0, handshake)) {
            SetError(L"Discord IPC handshake write failed", GetLastError());
            CloseHandle(g_pipe);
            g_pipe = INVALID_HANDLE_VALUE;
            return false;
        }
        if (!ReadFrameWithTimeout(g_pipe, &opcode, &response, 1500)) {
            SetError(L"Discord IPC handshake response could not be read", GetLastError());
            CloseHandle(g_pipe);
            g_pipe = INVALID_HANDLE_VALUE;
            return false;
        }
        if (opcode != 1) {
            SetError(L"Discord IPC returned an unexpected handshake opcode");
            CloseHandle(g_pipe);
            g_pipe = INVALID_HANDLE_VALUE;
            return false;
        }
        if (response.find("READY") == std::string::npos) {
            SetError(L"Discord IPC did not return READY; check the application ID and Discord client");
            CloseHandle(g_pipe);
            g_pipe = INVALID_HANDLE_VALUE;
            return false;
        }
    }

    if (!g_subscribed) {
        auto nonce = "odmp-sub-" + std::to_string(++g_nonce);
        g_subscribed = SendFrame(g_pipe, 1, "{\"cmd\":\"SUBSCRIBE\",\"evt\":\"ACTIVITY_JOIN\",\"nonce\":\"" + nonce + "\"}") && AwaitAck(nonce);
    }

    char pid[24] = {};
    StringCchPrintfA(pid, _countof(pid), "%lu", GetCurrentProcessId());
    std::string activity = "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":";
    activity += pid;
    activity += ",\"activity\":{\"type\":0,\"details\":\"";
    activity += EscapeJson(detailsUtf8);
    activity += "\",\"state\":\"";
    activity += EscapeJson(stateUtf8);
    char nonce[48] = {};
    StringCchPrintfA(nonce, _countof(nonce), "odmp-%lu-%u", GetCurrentProcessId(), ++g_nonce);
    static const auto started = [] { FILETIME time{}; GetSystemTimeAsFileTime(&time);
        ULARGE_INTEGER ticks{}; ticks.LowPart = time.dwLowDateTime; ticks.HighPart = time.dwHighDateTime;
        return (ticks.QuadPart - 116444736000000000ULL) / 10000000ULL; }();
    activity += "\",\"timestamps\":{\"start\":" + std::to_string(started) + "}";
    if (players > 0 && capacity > 0) {
        if (capacity > 8) capacity = 8;
        if (players > capacity) players = capacity;
        activity += ",\"party\":{\"size\":[" + std::to_string(players) + "," + std::to_string(capacity) + "]";
        if (lobby) activity += ",\"id\":\"forcebond-steam-" + std::to_string(lobby) + "\"";
        activity += "}";
    }
    if (lobby && players < capacity) activity += ",\"secrets\":{\"join\":\"" + JoinSecret(lobby) + "\"},\"instance\":true";
    activity += "}},\"nonce\":\"";
    activity += nonce;
    activity += "\"}";
    const bool ok = SendFrame(g_pipe, 1, activity);
    if (!ok) {
        SetError(L"Discord IPC SET_ACTIVITY write failed", GetLastError());
        CloseHandle(g_pipe);
        g_pipe = INVALID_HANDLE_VALUE;
        return false;
    }
    if (!AwaitAck(nonce)) {
        SetError(L"Discord did not acknowledge SET_ACTIVITY within 1.5 seconds", GetLastError());
        CloseHandle(g_pipe);
        g_pipe = INVALID_HANDLE_VALUE;
        return false;
    }
    g_lastError = L"activity sent";
    return true;
}

const wchar_t* LastError() { return g_lastError.c_str(); }

void Clear() {
    g_subscribed = false; g_inbox.pending = 0;
    if (g_pipe == INVALID_HANDLE_VALUE) return;
    CloseHandle(g_pipe); g_pipe = INVALID_HANDLE_VALUE;
}
#ifdef ODMP_DISCORD_RPC_TESTS
void AttachPipeForTesting(void* pipe) { Clear(); g_pipe = static_cast<HANDLE>(pipe); }
#endif
} // namespace discordrpc
