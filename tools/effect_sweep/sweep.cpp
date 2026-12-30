// Test tool, not part of the mod: switches the game's screen effects on by request, so they can be
// checked in ultrawide without waiting for a storm, a story scene and so on. See sweep.py.
//
// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 ViS Ultrawide Mod contributors
//
// build.bat makes ViSSweep.asi. Copy it next to village.exe for a test, and delete it afterwards.
// NEVER SAVE while it is in use: some switches are ordinary game flags and would end up in the save.
// All addresses are for build 27130486 ("ver.1.33") and must be found again after a game update.
#include <Windows.h>
#include <cstdint>
#include <cstring>
#include "safetyhook.hpp"

namespace {
uint8_t* game;
template <class T> T Fn(uintptr_t rva) { return reinterpret_cast<T>(game + rva); }
template <class T> T& At(void* p, size_t off) { return *reinterpret_cast<T*>(static_cast<uint8_t*>(p) + off); }

struct Command { volatile LONG sent, done; int op, a, b, found, sequence[32]; };
Command* cmd;
SafetyHookMid hook;
void* picture; // the story artwork being shown, or null

using Task = void* (*)(void* filter, void** out, int priority, void* fn, void* extra);
void Spawn(void* filter, uintptr_t fn) { void* out = nullptr; Fn<Task>(0x797A00)(filter, &out, 0xC, game + fn, nullptr); }
// Some tasks take a list of names; this is the one-entry list the game passes them.
void SpawnNamed(void* filter, uintptr_t fn) {
    struct { uint64_t count = 1; uint8_t name[24]{}; } arg;
    Fn<void (*)(void*, size_t, void*, const char*)>(0x7992A0)(arg.name, 13, nullptr, Fn<const char*>(0xA47747));
    void* out = nullptr;
    Fn<void* (*)(void*, void**, void*, void*)>(0x797EC0)(filter, &out, &arg, game + fn);
}
void* NewAnime(int id, int sequence) {
    void* anime = nullptr;
    Fn<void* (*)(void*, void**, int64_t)>(0x772C50)(nullptr, &anime, id);
    if (anime) Fn<void (*)(void*, int, int)>(0x942070)(anime, sequence, 0);
    return anime;
}
void ShowPicture(void* filter, int id, int index, float x, float y) {
    // An animation only takes a sequence number it really has, which is how they are found.
    void* probe = NewAnime(id, 0);
    cmd->found = 0;
    for (int n = 0; probe && n < 2000 && cmd->found < 32; ++n) {
        At<void*>(probe, 0x60) = nullptr;
        Fn<void (*)(void*, int, int)>(0x942070)(probe, n, 0);
        auto now = At<uint16_t*>(probe, 0x60);
        if (now && *now == n) cmd->sequence[cmd->found++] = n;
    }
    if (index >= cmd->found) return;
    // The same request the game makes for its lightning: position, unused, scale, colour, unused, flags,
    // and then an empty callback, which has to be zeroed.
    alignas(16) float request[10][4] = {{x, y, -1000}, {}, {1, 1, 1}, {}, {}, {}};
    reinterpret_cast<int&>(request[3][0]) = -1;
    reinterpret_cast<int&>(request[5][0]) = 2;
    void *made = nullptr, *out = nullptr;
    Fn<void* (*)(void**, int, int64_t, int, void*, void*)>(0x7F6DC0)(&made, 7, id, cmd->sequence[index], request, request + 6);
    Fn<void* (*)(void*, void**, void**)>(0x762380)(At<void*>(filter, 8), &out, &made);
    picture = out;
}
void SetFlag(int id, bool on) { Fn<void (*)(int, bool)>(0x27F380)(id, on); }

void Run(void* filter, int op, int a, int b) {
    void* world = At<void*>(*reinterpret_cast<void**>(game + 0x1121190), 0x208);
    switch (op) {
    case 1: SetFlag(a, b != 0); break;
    case 2: // weather; +0x700 is what the game's own "replay weather" sets
        Fn<void (*)(void*, int64_t)>(0x144D30)(world, a);
        At<uint8_t>(filter, 0x700) = 1;
        break;
    case 3: Fn<void (*)(void*, int)>(0x1A29A0)(filter, a); break;  // horror level
    case 4: Fn<void (*)(void*, int)>(0x1A2AC0)(filter, a); break;  // second horror level
    case 5: Fn<void (*)(void*, bool)>(0x1A2C30)(filter, a != 0); break; // hiding
    case 6: Fn<void (*)(void*, bool)>(0x1A2D50)(filter, a != 0); break; // mountain pass mist
    case 7: Fn<void (*)(void*, bool)>(0x1A2F60)(filter, a != 0); break; // strange forest
    case 8: SetFlag(0x834, true); SpawnNamed(filter, 0x1A2D40); break; // lost house
    case 9: // dream: its animation is kept at +0x590, and a task places it
        At<void*>(filter, 0x590) = NewAnime(0x59B, 0x3F2);
        Spawn(filter, 0x1A2C20);
        break;
    case 10: Fn<void (*)(void*, int)>(0x1A20F0)(filter, a); break; // damage, strength 0 to 2
    case 11: // only the drawing half of the strange forest: the other half ends it outside its own area
        SetFlag(0x841, a != 0);
        At<int>(filter, 0x5D8) = 0xCC;
        if (a) SpawnNamed(filter, 0x1A3130);
        break;
    case 13: { // time of day: the clock counts seconds, and each day starts at 7:00
        int64_t& clock = At<int64_t>(world, 0x3270);
        clock += (a - 7) * 3600 - clock % 86400;
        break;
    }
    case 12: // artwork from story scenes, at the centre like the scripts do; b picks one of its sequences
    case 14: // the same, but at the top left corner, where full-screen filters go
        if (picture) (*reinterpret_cast<void (***)(void*, bool)>(picture))[0xB8 / 8](picture, false);
        picture = nullptr;
        if (a) ShowPicture(filter, a, b, op == 12 ? 960.0f : 0.0f, op == 12 ? 540.0f : 0.0f);
        break;
    }
}

void OnFilterUpdate(SafetyHookContext& ctx) {
    if (cmd->sent == cmd->done) return;
    Run(reinterpret_cast<void*>(ctx.rcx), cmd->op, cmd->a, cmd->b);
    cmd->done = cmd->sent;
}
}

BOOL WINAPI DllMain(HINSTANCE, DWORD reason, void*) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    game = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    static const uint8_t start[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x18, 0x55}; // stay off if the game changed
    if (std::memcmp(game + 0x19BF30, start, sizeof start) != 0) return TRUE;
    HANDLE map = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, 4096, L"ViSSweep");
    cmd = map ? static_cast<Command*>(MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, 4096)) : nullptr;
    if (cmd) hook = safetyhook::create_mid(game + 0x19BF30, OnFilterUpdate);
    return TRUE;
}
