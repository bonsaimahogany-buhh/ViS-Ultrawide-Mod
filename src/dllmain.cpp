// ViS Ultrawide Mod - removes the 16:9 black bars from Village in the Shade without stretching.
//
// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 ViS Ultrawide Mod contributors
// This program is free software: you can redistribute it and/or modify it under the terms of the GNU
// General Public License as published by the Free Software Foundation, either version 3 of the License,
// or (at your option) any later version. It comes with ABSOLUTELY NO WARRANTY. See the LICENSE file.
//
// Additional permission under GNU GPL version 3 section 7: if you modify this program, or any covered
// work, by linking or combining it with Village in the Shade (or a modified version of that game), the
// licensors of this program grant you additional permission to convey the resulting work.
//
// HOW IT WORKS
// The game limits its picture to 16:9 in three places, and hooks 1 to 3 below each undo one of them:
//   1. The world is drawn into fixed 1920x1080 buffers. They are made wider at the same height.
//      The game's own camera code then shows more of the world to match the buffer's shape.
//   2. The finished world image is placed on a 16:9 quad. The quad is widened by the same amount.
//   3. A black "aspect panel" is drawn over the sides at the end of the frame. It is opened up.
//
// Two more hooks tidy up the UI, which the game lays out for 16:9:
//   4. Cutscene strips, HUD shading and soft menu images are widened to reach the screen edges.
//   5. The blurred picture of the world behind menus is taken and drawn at full width,
//      and so are the band behind the word "Pause" and the flash of a thunderstorm.
// Another set adds something the game doesn't have:
//   6. Extra zoomed-out levels for the zoom key, and the player's zoom level comes back after
//      cutscenes. See EXTRA ZOOM LEVELS and KEEPING THE ZOOM below.
// Icons, text, portraits and other artwork are never touched, so nothing looks stretched.
//
// COORDINATES
// The UI is laid out on a 1920x1080 canvas that always sits in the middle of the window. Wider
// windows simply show more on both sides: x runs from -330 to 2250 at 21:9 and -960 to 2880 at 32:9.
//
// WHEN THE GAME UPDATES
// Game code is found by byte signature, so small updates may need no change here. If a signature for
// hooks 1 to 3 no longer matches, nothing is hooked at all; hooks 4 to 6 are optional and are only
// skipped. The log names the signature that failed. The object offsets below must be rechecked too.
//
// WHEN PART OF A SCREEN STILL STOPS AT 16:9
// Add Debug=1 to the .ini and open that screen. The log then lists each wide UI image with its
// position and file name. If it is soft shading, add its name to IsSoftOverlay; if it is a bar that
// starts at the left edge, add it to IsEdgeBar. Leave real artwork alone.
// For effects that only last a moment, use Debug=2 instead and press F9 just before one starts: every
// image drawn in the next 5 seconds is then logged.
#include <Windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <share.h>
#include <mutex>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>
#include "safetyhook.hpp"

namespace {

// The canvas the game lays its UI out on.
constexpr float kDesignW = 1920.0f, kDesignH = 1080.0f, kDesignAspect = kDesignW / kDesignH;

struct Rect { float l, t, r, b; };

// Offsets into the game's own objects (build 27130486, "ver.1.33"). The names are ours; they were
// worked out by reading the disassembly and watching memory.
// Graphics object: size of the window's back buffer in pixels.
constexpr size_t kGfxBackbufferW = 0xE0, kGfxBackbufferH = 0xE4;
// Application object: linked list of all render buffers, and the values the depth size comes from.
constexpr size_t kAppBufferList = 0x260, kAppDepthSize = 0x4A8, kAppDepthScale = 0x4AC;
// List node -> buffer -> pointer to its description.
constexpr size_t kNodeBuffer = 0x18, kBufDescHolder = 0x1A8;
// Buffer description. Mode 3 means "exactly this many pixels"; other modes already follow the window.
constexpr size_t kBufSizeMode = 0x5C, kBufW = 0x68, kBufH = 0x6C;
constexpr int    kBufModeFixedPixels = 3;
// UI sprite request, and the drawing function's own locals (relative to rbp).
constexpr size_t kSpriteTexture = 0x10, kSpriteVerts = 0xA8, kSpriteTexW = 0xC4, kSpriteMesh = 0xF0, kLocalTexW = 0xB0, kTextureName = 0x28;
// Aspect panel: the shape it leaves open, and the shape its geometry was last built for.
constexpr size_t kPanelAspect = 0x740, kPanelBuiltFor = 0x744;
// Map camera: zoom mode (0 to 2 are the player's three levels, 3 is the close-up), and the moving zoom
// value (start, current, target). A higher zoom value is closer.
constexpr size_t kCamZoomMode = 0x270, kCamZoom = 0x278, kCamZoomTarget = 0x280;
// Set by scripts: whether the camera follows the player, and whether the player may zoom. The last two
// are the ends of a queue of scripted camera moves; the game leaves the zoom alone unless it is empty.
constexpr size_t kCamFollows = 0x311, kCamMayZoom = 0x312, kCamQueue = 0x318, kCamQueueEnd = 0x320;

// Defaults for everything that can be set in the .ini.
struct Config { bool enabled = true, wideWorld = true, removePanel = true, extendShades = true, keepZoom = true; int debug = 0; int worldHeight = 0; float maxAspect = 0; } cfg;

FILE* logFile = nullptr;
uint8_t** gfxGlobal = nullptr; // the game's global pointer to its graphics object

// Hooks. "Inline" hooks replace a whole function; "mid" hooks run in the middle of one and can read
// and change its registers. They are removed when these objects are destroyed.
SafetyHookInline bufferHook, resizeHook, panelHook, gameEndHook;
using ResizeBufferFn = void(__fastcall*)(void* buffer, int w, int h, int depthSize);
ResizeBufferFn resizeBuffer = nullptr;
// The size the game asked for, and the size we last set.
struct SizeRecord { int origW, origH, setW, setH; };
std::unordered_map<void*, SizeRecord> sizes; // by buffer description; render thread only
std::vector<SafetyHookMid> quadHooks;
SafetyHookMid tiledHook, singleHook;
std::vector<SafetyHookMid> backdropHooks;
SafetyHookMid pauseHook, lightningHook;
std::vector<SafetyHookMid> zoomHooks;
std::vector<float> zoomLevels; // the added zoom levels, farthest first
int zoomLevel = -1;            // the added level in use, or -1 for one of the game's own
struct ZoomChoice { int mode = -1, level = -1; } zoomChoice; // the player's last choice; mode -1 = none yet
// Starts a zoom movement: value (start, current, target), current, new target, timing.
void (*startZoom)(float*, float*, const float*, const void*) = nullptr;
struct alignas(16) ZoomTiming { uint8_t time[16]; int easing; int pad; uint8_t curve[16]; double zero; } zoomTiming = {};
bool inGame = false;    // true while the game's main task (and so its world view) exists
float worldAspect = 0; // aspect the world buffers were created with; 0 until then

void Log(const char* fmt, ...) {
    if (!logFile) return;
    va_list a; va_start(a, fmt); vfprintf(logFile, fmt, a); va_end(a);
    fputc('\n', logFile); fflush(logFile);
}

// The field of type T at a byte offset inside a game object.
template <class T> T& At(void* base, size_t off) { return *reinterpret_cast<T*>(static_cast<uint8_t*>(base) + off); }
bool Near(float a, float b, float eps = 0.01f) { return std::fabs(a - b) < eps; }

// Window aspect, never narrower than 16:9 (narrower windows keep the game's own behaviour).
float TargetAspect() {
    uint8_t* gfx = gfxGlobal ? *gfxGlobal : nullptr;
    if (!gfx) return kDesignAspect;
    int w = At<int>(gfx, kGfxBackbufferW), h = At<int>(gfx, kGfxBackbufferH);
    if (w <= 0 || h <= 0) return kDesignAspect;
    float a = float(w) / float(h);
    // Limited here, so that every part of the mod agrees on the same width.
    if (cfg.maxAspect > kDesignAspect && a > cfg.maxAspect) a = cfg.maxAspect;
    return a > kDesignAspect + 0.01f ? a : kDesignAspect;
}

// Rewrites a fixed-size 16:9 buffer description for the current window. True if it changed.
// This covers the 1920x1080 world image and its smaller 480x270 effect buffers, which have to keep
// the same shape. Fixed buffers of any other shape are something else and are left alone.
bool FitDescription(void* desc) {
    if (!desc || At<int>(desc, kBufSizeMode) != kBufModeFixedPixels) return false;
    int &w = At<int>(desc, kBufW), &h = At<int>(desc, kBufH);
    if (w <= 0 || h <= 0) return false;
    auto it = sizes.find(desc);
    if (it == sizes.end() || w != it->second.setW || h != it->second.setH) { // new, or memory reused
        if (!Near(float(w) / float(h), kDesignAspect, 0.005f)) { sizes.erase(desc); return false; }
        it = sizes.insert_or_assign(desc, SizeRecord{w, h, w, h}).first;
    }
    SizeRecord& r = it->second;
    const float target = TargetAspect();
    // Always scaled from the original size, so repeated window changes don't add up.
    const int newH = cfg.worldHeight > 0 ? int(std::lround(r.origH * (cfg.worldHeight / kDesignH))) : r.origH;
    const int newW = int(std::lround(newH * target));
    worldAspect = target;
    if (newW == w && newH == h) return false;
    Log("world buffer %dx%d -> %dx%d", w, h, newW, newH);
    w = r.setW = newW; h = r.setH = newH;
    return true;
}

// 1a. Buffer creation: (buffer, shared_ptr<description>*).
void* __fastcall CreateBuffer(void* buffer, void** descHolder) {
    if (descHolder) FitDescription(*descHolder);
    return bufferHook.fastcall<void*>(buffer, descHolder);
}

// 1b. The game calls this when the window size changes, but it skips fixed-size buffers. Once it is
//     done, walk its buffer list and refit ours to the new window.
void __fastcall ResizeBuffers(void* app) {
    resizeHook.fastcall<void>(app);
    // The same sum the game does to get the size it passes when resizing its own buffers.
    const int depth = int(float(At<int>(app, kAppDepthSize)) * At<float>(app, kAppDepthScale)) & ~3;
    void** head = At<void**>(app, kAppBufferList);
    if (!head) return;
    for (void** node = static_cast<void**>(*head); node && node != head; node = static_cast<void**>(*node)) {
        void* buffer = At<void*>(node, kNodeBuffer);
        void** holder = buffer ? At<void**>(buffer, kBufDescHolder) : nullptr;
        void* desc = holder ? *holder : nullptr;
        if (FitDescription(desc)) resizeBuffer(buffer, At<int>(desc, kBufW), At<int>(desc, kBufH), depth);
    }
}

// 2. Runs just after the 16:9 rectangle is loaded to build the world quad. The quad has to match the
//    shape of the world buffers exactly, or the picture really would be stretched.
void WidenRect(Rect& r) {
    if (!Near(r.r - r.l, kDesignW, 0.5f) || !Near(r.b - r.t, kDesignH, 0.5f)) { Log("quad left alone: %.1f..%.1f", r.l, r.r); return; }
    const float extra = ((r.b - r.t) * worldAspect - (r.r - r.l)) * 0.5f;
    if (extra <= 0) return;
    r.l -= extra; r.r += extra;
    Log("world quad widened to %.1f..%.1f", r.l, r.r);
}
// The rectangle's four floats (left, top, right, bottom) are in xmm0 at this point.
void OnQuad(SafetyHookContext& ctx) {
    Rect r; std::memcpy(&r, &ctx.xmm0, sizeof r);
    if (cfg.wideWorld) WidenRect(r);
    std::memcpy(&ctx.xmm0, &r, sizeof r);
}
// This one is part of starting the game itself, so it also tells us that gameplay has begun.
void OnMainGameQuad(SafetyHookContext& ctx) { inGame = true; Log("game started"); OnQuad(ctx); }

// Destructor of the game's main task: gameplay is over (back to the title, or closing).
void* __fastcall EndMainGame(void* task, unsigned flags) {
    inGame = false; Log("game ended");
    return gameEndHook.fastcall<void*>(task, flags);
}

// Some screens, such as the end-of-day summary, turn the world off and show a solid 16:9 backdrop
// instead. Without the world, the game's bright blue "nothing here" colour shows on both sides of it,
// so the panel is closed again for as long as such a backdrop is on screen. Counts the panel draws
// since a backdrop was last seen; a few are allowed, so one late frame can't let the blue flash.
std::atomic<int> drawsSinceBackdrop{1000};
constexpr int kBackdropGraceDraws = 3;

// 3. Panel draw. Opened only during the game itself: the title and save menus have loose artwork
//    outside 16:9 that the panel is there to hide. Non-16:9 panels are deliberate framing.
void __fastcall DrawPanel(void* panel, void* a2, void* a3, void* a4) {
    static std::unordered_map<void*, float> openedTo; // panels we changed, and the shape we gave them
    if (drawsSinceBackdrop < 1000) ++drawsSinceBackdrop;
    const bool open = inGame && drawsSinceBackdrop > kBackdropGraceDraws;
    float& aspect = At<float>(panel, kPanelAspect);
    auto it = openedTo.find(panel);
    const bool ours = it != openedTo.end() && aspect == it->second;
    if (ours || Near(aspect, kDesignAspect, 0.001f)) {
        const float target = TargetAspect();
        // Slightly wider than the window, so no thin line of the panel shows at the edges.
        const float want = open && target > kDesignAspect ? target + 0.01f : kDesignAspect;
        if (std::fabs(want - aspect) > 0.0005f) {
            aspect = want;
            At<float>(panel, kPanelBuiltFor) = 0; // makes the game rebuild the panel's shape
            openedTo[panel] = want;
            Log("side panel set to %.4f", want);
        }
    }
    panelHook.fastcall<void>(panel, a2, a3, a4);
}

// 4. UI sprites, once per finished quad. Cutscene strips, HUD shading and full-screen dimming are
//    plain shades blown up to the 1920-wide layout, so they can be widened without distorting
//    anything. Real artwork is drawn near its own size and is left alone.
//    "Magnification" is how many canvas units each texture pixel covers. Examples: cutscene strips
//    about 120, HUD shading 15, Text Log dimming nearly 4, and the quest ribbon (real artwork) 1.
struct SpriteVertex { float x, y, z, color[4], u, v; };
static_assert(sizeof(SpriteVertex) == 36);
constexpr float kMinShadeMagnification = 3.0f;

// File name of the image a sprite draws, or "" if unknown. ReadProcessMemory is used on our own
// process because it fails quietly on a bad pointer, where a normal read would crash the game.
// Part of each name is Japanese (Shift-JIS), so only the plain "ui_1234_" prefix is ever compared.
std::string TextureName(void* sprite) {
    char name[64]{}; void* text = nullptr; SIZE_T got = 0;
    const HANDLE me = GetCurrentProcess();
    auto texture = At<uint8_t*>(sprite, kSpriteTexture);
    if (!texture || !ReadProcessMemory(me, texture + kTextureName, &text, sizeof text, &got) || !text) return "";
    if (!ReadProcessMemory(me, text, name, sizeof name - 1, &got)) return "";
    return name;
}
// Soft full-screen menu images that are drawn near their own size but hold no artwork to distort:
// the dark menu border, its film grain, the Text Log's darkening, the paint-splash masks the map is
// revealed through, and the red vignettes of the "rule broken" scene.
bool IsSoftOverlay(const std::string& name) {
    return name.starts_with("ui_0090_") || name.starts_with("ui_2120_") || name.starts_with("ui_0110_transition_") || name.starts_with("fil_0100_");
}

// The "rule broken" scene (chains, for example when leaving the house at night) shakes copies of the
// world picture. Its animation names this image as a stand-in, and the game swaps in the live world
// picture when it draws. That picture is already wide, so left at 16:9 it would look squeezed;
// widening it by the same factor puts it back at its true shape.
bool IsWorldCopy(const std::string& name) { return cfg.wideWorld && name.starts_with("BG_horror01"); }

// Fog layers laid over some places in bad weather, such as outside the tunnels in the south-east.
// They are drawn off-centre: one end is already far outside 16:9, the other stops at or near its edge.
bool IsFog(const std::string& name) { return name.starts_with("fil_0020_0"); }

// The chains in that scene. Each is placed so that its loose end is hidden past the edge of 16:9.
bool IsChain(const std::string& name) { return name.starts_with("fil_0400_chain"); }

// Solid full-screen backdrops (brown paper) used in place of the world. See drawsSinceBackdrop.
bool IsBackdrop(const std::string& name) { return name.starts_with("ui_0100_"); }

// Bars that start at the left edge of the screen: key guides at the bottom, screen titles at the top.
bool IsEdgeBar(const std::string& name) { return name.starts_with("ui_1140_") || name.starts_with("ui_5090_"); }

// Debug=1 only: one line per distinct wide sprite.
void LogSprite(void* sprite, const char* what, float l, float r, float t, float b, float texels) {
    if (!cfg.debug) return;
    static std::mutex m; static std::set<std::string> seen;
    char key[96]; snprintf(key, sizeof key, "%s: x %.0f..%.0f, height %.0f, texels %.2f", what, l, r, std::fabs(b - t), texels);
    std::lock_guard lock(m);
    if (seen.size() < 1000 && seen.insert(key).second) Log("%s (y %.0f) %s", key, t, TextureName(sprite).c_str());
}

// Debug=2 only: press F9 to record every image drawn in the next 5 seconds (up to 60,000).
void LogEvery(void* sprite, const SpriteVertex* q, int count, int textureWidth) {
    static std::atomic<ULONGLONG> until{0}; static std::atomic<int> left{0};
    const ULONGLONG now = GetTickCount64();
    if (now >= until) {
        if (!(GetAsyncKeyState(VK_F9) & 0x8000)) return;
        until = now + 5000; left = 60000; Log("recording");
    }
    if (left-- <= 0 || !logFile) return;
    fprintf(logFile, "[%llu] '%s' TL %.0f,%.0f TR %.0f,%.0f BL %.0f,%.0f BR %.0f,%.0f u %.2f..%.2f v %.2f..%.2f texw %d n %d a %.2f\n",
        now, TextureName(sprite).c_str(), q[0].x, q[0].y, q[1].x, q[1].y, q[2].x, q[2].y, q[3].x, q[3].y, q[0].u, q[1].u, q[0].v, q[2].v, textureWidth, count, q[0].color[3]);
}

// The coloured frame of the body change scenes has a plain bar along each side of the 16:9 screen. The
// left and right ones are narrow, and the top and bottom ones are the same bar turned on its side, so
// the full-width test further down never sees them.
bool IsBorderBar(const SpriteVertex* q) {
    const auto [l, r] = std::minmax({q[0].x, q[1].x, q[2].x, q[3].x});
    if (l > 1.0f && r < kDesignW - 1.0f) return false;
    const auto [t, b] = std::minmax({q[0].y, q[1].y, q[2].y, q[3].y});
    const bool side = b - t >= kDesignH && r - l < 300.0f;
    const bool turned = r - l >= kDesignW && b - t < 300.0f && Near(q[0].x, q[1].x) && Near(q[2].x, q[3].x);
    return side || turned;
}

// The game already fits some filters to the width of the window itself: the horror, dream and damage
// shading. Widening those again would push their dark edges off the screen, so these two work out what is
// still missing: move the image first, then widen it by k about the centre.
//   - Most are fitted about the centre, some of them gradually. They only need the rest of the width.
//   - The damage flash is fitted from the top left corner, so it has the right size in the wrong place.
// Both go by the image's own shape, because MaxAspect can make our picture narrower than the window.
struct Fit { float k = 1.0f, move = 0.0f; };
Fit ShadeFit(float l, float r, float height) {
    const float k = TargetAspect() / kDesignAspect, middle = (l + r) * 0.5f;
    if (height < kDesignH * 0.9f) return {k, 0.0f}; // a strip: its shape says nothing about its width
    const float missing = std::clamp(k / ((r - l) / height / kDesignAspect), 1.0f, std::max(k, 1.0f));
    return {missing, middle > kDesignW * 0.5f + 100.0f ? kDesignW * 0.5f - middle : 0.0f};
}
Fit BarFit(const SpriteVertex* q) {
    const auto [l, r] = std::minmax({q[0].x, q[1].x, q[2].x, q[3].x});
    const auto [t, b] = std::minmax({q[0].y, q[1].y, q[2].y, q[3].y});
    const bool side = b - t > r - l;
    const float usual = side ? 124.0f / 1286.0f : 1930.0f / 124.0f; // width to height when drawn for 16:9
    const float fitted = (r - l) / (b - t) / usual;                 // how much wider the game has made it
    if (fitted < 1.1f) return {TargetAspect() / kDesignAspect, 0.0f};
    const float gained = kDesignW * 0.5f * (fitted - 1.0f), middle = (l + r) * 0.5f; // added on each side
    const bool fromCorner = !side ? middle > kDesignW * 0.5f + gained * 0.5f
                          : middle < kDesignW * 0.5f ? middle > -gained * 0.5f : middle > kDesignW + gained * 1.5f;
    return {1.0f, fromCorner ? -gained : 0.0f};
}

// Decides what to do with one finished sprite:
//   - one of the chains of the "rule broken" scene              -> move it outwards, same size
//   - a border bar of the body change frame                     -> widen it about the centre
//     (less, or not at all, if the game has fitted it to the screen already: see ShadeFit)
//   - a full-width fog layer that ends near either edge            -> carry that end on to the window's edge
//   - covers the full 16:9 width and is a shade, a soft overlay
//     or a copy of the world picture                            -> widen it about the centre
//   - is a solid backdrop shown instead of the world            -> leave it, and close the side panel
//   - covers the full 16:9 width but is artwork                 -> leave it
//   - a known bar that starts at the left edge                  -> extend its left end only
//   - anything else                                             -> leave it
// Corners are ordered TL TR BL BR; two-triangle quads repeat TR BL after them.
void WidenShade(void* sprite, SpriteVertex* q, int count, int textureWidth) {
    if (cfg.debug > 1) LogEvery(sprite, q, count, textureWidth);
    // Some animation frames are drawn flipped left to right (the mailbox's paper grain does this), so
    // never assume that corner 0 is on the left.
    const bool mirrored = q[0].x > q[1].x;
    const float l = std::min(q[0].x, q[1].x), r = std::max(q[0].x, q[1].x);
    if (cfg.debug && l <= 1.0f && r - l >= 300.0f && r < kDesignW - 1.0f && TextureName(sprite).starts_with("ui_"))
        LogSprite(sprite, q[0].u > 0.001f ? "left bar (u not 0)" : "left bar", l, r, q[0].y, q[2].y, q[0].u);
    // Only long, tilted sprites can be chains (they are 400 to 1250 long), which keeps name lookups rare.
    if (!Near(q[0].y, q[1].y) && std::hypot(q[2].x - q[0].x, q[2].y - q[0].y) >= 300.0f && IsChain(TextureName(sprite))) {
        // Moving by the width gained on each side keeps the end hidden, without stretching the chain.
        const float gained = (kDesignH * TargetAspect() - kDesignW) * 0.5f;
        const float middle = (q[0].x + q[1].x + q[2].x + q[3].x) * 0.25f;
        const float move = middle < kDesignW * 0.5f ? -gained : gained;
        for (int i = 0; i < count; ++i) q[i].x += move;
        return;
    }
    if (IsBorderBar(q) && TextureName(sprite).starts_with("fil_0100_")) {
        // Same treatment as the full-width pieces of the frame, so the bars stay on its edges.
        const auto [k, move] = BarFit(q);
        for (int i = 0; i < count; ++i) q[i].x = kDesignW * 0.5f + (q[i].x + move - kDesignW * 0.5f) * k;
        LogSprite(sprite, "border bar", l, r, q[0].y, q[2].y, float(textureWidth));
        return;
    }
    if (r - l < 600.0f || (l > 1.0f && r < kDesignW - 1.0f)) return; // the quick way out for nearly every sprite
    if (!Near(q[2].x, q[0].x) || !Near(q[3].x, q[1].x) || !Near(q[0].y, q[1].y) || !Near(q[2].y, q[3].y)) return; // rotated
    if (r - l >= kDesignW && IsFog(TextureName(sprite))) { // narrower ones are loose patches of fog, fine as they are
        // Widening about the centre would pull in ends that are already far enough out, so each end is
        // moved on its own, and only outwards. Fog has no shapes in it that the change could distort.
        const float gained = (kDesignH * TargetAspect() - kDesignW) * 0.5f;
        const float newL = l <= 1.0f ? std::min(l, -gained) : l;
        const float newR = r >= kDesignW - 1.0f ? std::max(r, kDesignW + gained) : r;
        LogSprite(sprite, "fog", l, r, q[0].y, q[2].y, float(textureWidth));
        for (int i = 0; i < count; ++i) q[i].x = Near(q[i].x, l) ? newL : newR;
        return;
    }
    if (l > 1.0f) return;
    if (r < kDesignW - 1.0f) { // not full width: only thin title and key-guide bars that grow out of the left edge
        // Limits measured from the real bars: the key guide is 64 tall and starts at x -10; the Text
        // Log's title is 128 tall and slides in from about x -130.
        if (mirrored || l < -200.0f || q[0].u > 0.001f || q[1].u <= q[0].u || std::fabs(q[2].y - q[0].y) > 130.0f) return;
        // Left edge of the window, plus a little so the end is never visible.
        const float edge = (kDesignW - kDesignH * TargetAspect()) * 0.5f - 10.0f;
        if (edge >= l || !IsEdgeBar(TextureName(sprite))) return;
        // Texture edges are clamped, so running u below 0 repeats the bar's solid end without stretching it.
        const float u = q[0].u - (l - edge) * (q[1].u - q[0].u) / (r - l);
        for (int i = 0; i < count; ++i) if (Near(q[i].x, l)) { q[i].x = edge; q[i].u = u; }
        LogSprite(sprite, "bar extended", l, r, q[0].y, q[2].y, q[1].u - q[0].u);
        return;
    }
    // Texture pixels across the sprite. Few of them over a wide sprite means a blown-up shade.
    const float texels = std::fabs(q[1].u - q[0].u) * float(textureWidth);
    const std::string name = TextureName(sprite);
    if (q[0].color[3] > 0.99f && IsBackdrop(name)) drawsSinceBackdrop = 0; // only once fully faded in
    const bool shade = (r - l) >= texels * kMinShadeMagnification || IsSoftOverlay(name) || IsWorldCopy(name);
    Fit fit;
    if (shade) fit = name.starts_with("fil_") ? ShadeFit(l, r, std::fabs(q[2].y - q[0].y)) : Fit{TargetAspect() / kDesignAspect};
    const bool changed = fit.k > 1.0f || fit.move != 0.0f;
    LogSprite(sprite, changed ? (mirrored ? "mirrored shade widened" : "shade widened") : (mirrored ? "mirrored art left alone" : "art left alone"), l, r, q[0].y, q[2].y, texels);
    if (changed) for (int i = 0; i < count; ++i) q[i].x = kDesignW * 0.5f + (q[i].x + fit.move - kDesignW * 0.5f) * fit.k;
}

// The game builds sprites in two ways; both hooks run when the corners are final but not yet drawn.
// In both, rdi is the sprite. Sprites with their own mesh are not simple quads and are skipped. Only
// gameplay is changed, because the title and save menus stay 16:9 behind the panel (see 3).
//
// Tiled: a sprite made of several quads, each two triangles (6 corners). rbx is the byte offset of
// the current quad, and the texture width is one of the function's locals.
void OnTiledSprite(SafetyHookContext& ctx) {
    void* sprite = reinterpret_cast<void*>(ctx.rdi);
    if (!inGame || At<void*>(sprite, kSpriteMesh)) return;
    if (auto verts = At<uint8_t*>(sprite, kSpriteVerts)) {
        WidenShade(sprite, reinterpret_cast<SpriteVertex*>(verts + ctx.rbx), 6, At<int>(reinterpret_cast<void*>(ctx.rbp), kLocalTexW));
    }
}
// Single: one quad with 4 corners. The texture width is stored in the sprite.
void OnSingleSprite(SafetyHookContext& ctx) {
    void* sprite = reinterpret_cast<void*>(ctx.rdi);
    if (!inGame || At<void*>(sprite, kSpriteMesh)) return;
    if (auto verts = At<SpriteVertex*>(sprite, kSpriteVerts)) WidenShade(sprite, verts, 4, At<int16_t>(sprite, kSpriteTexW));
}

// 5. Menu backdrops: a blurred copy of the screen, cropped to 16:9 and drawn at 16:9. Handing both
//    steps the full-width rectangle keeps the whole copy at its original scale.
// Returned by reference because the game keeps reading it through a pointer after the hook returns.
const Rect& FullRect() {
    static Rect r;
    const float extra = (kDesignH * TargetAspect() - kDesignW) * 0.5f;
    r = {-extra, 0.0f, kDesignW + extra, kDesignH};
    return r;
}
// Crop: the 16:9 rectangle has just been loaded into xmm0. Place: rax has just been pointed at it.
void OnBackdropCrop(SafetyHookContext& ctx) { if (inGame) std::memcpy(&ctx.xmm0, &FullRect(), sizeof(Rect)); }
void OnBackdropPlace(SafetyHookContext& ctx) { if (inGame) { ctx.rax = reinterpret_cast<uintptr_t>(&FullRect()); } }

// 5b. The dark band behind the word "Pause". Its rectangle has just been finished in xmm6 (left, top,
//    right, bottom) and the text is centred in it, so growing both ends equally keeps the text in place.
void OnPauseBand(SafetyHookContext& ctx) {
    Rect r; std::memcpy(&r, &ctx.xmm6, sizeof r);
    if (!inGame || !Near(r.l, 0.0f) || !Near(r.r, kDesignW, 0.5f)) return;
    r.l = FullRect().l; r.r = FullRect().r;
    std::memcpy(&ctx.xmm6, &r, sizeof r);
}

// 5c. The white flash of a thunderstorm. The game creates it at the left edge of 16:9 at normal size,
//     with its position in xmm3 and its scale in xmm5. It is a plain flash, so it can be scaled to fit.
void OnLightning(SafetyHookContext& ctx) {
    if (!inGame) return;
    const Rect& full = FullRect();
    ctx.xmm3.f32[0] = full.l;
    ctx.xmm5.f32[0] = (full.r - full.l) / kDesignW;
    if (cfg.debug) Log("lightning");
}

// Returns the single match for a signature, or null if it is missing or ambiguous.
// Signatures are hex bytes; "??" matches any byte and stands for addresses that change per build.
uint8_t* Find(const char* name, const char* sig) {
    std::vector<int> pat;
    for (const char* p = sig; *p;) {
        if (*p == ' ') { ++p; continue; }
        if (*p == '?') { pat.push_back(-1); while (*p == '?') ++p; continue; }
        pat.push_back(int(strtoul(p, const_cast<char**>(&p), 16)));
    }
    auto base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    auto sec = IMAGE_FIRST_SECTION(nt);
    uint8_t* hit = nullptr; int hits = 0;
    for (int s = 0; s < nt->FileHeader.NumberOfSections; ++s, ++sec) {
        if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE) || sec->Misc.VirtualSize < pat.size()) continue;
        uint8_t *b = base + sec->VirtualAddress, *e = b + sec->Misc.VirtualSize - pat.size();
        for (; b <= e; ++b) {
            size_t i = 0;
            while (i < pat.size() && (pat[i] < 0 || b[i] == pat[i])) ++i;
            if (i == pat.size()) { hit = b; ++hits; }
        }
    }
    Log("signature %-12s %s (%d match%s) +0x%llX", name, hits == 1 ? "ok" : "FAILED", hits, hits == 1 ? "" : "es",
        hit ? static_cast<unsigned long long>(hit - base) : 0ull);
    return hits == 1 ? hit : nullptr;
}

// Finds a class by its MSVC run-time type name and returns its first virtual function, the destructor.
// Used for the main task because its destructor looks the same as others, so no signature is unique.
// The chain is: type name -> type descriptor (starts 16 bytes before the name) -> "complete object
// locator" that refers to it -> the pointer to that locator, which sits just before the class's
// table of virtual functions -> first entry of the table.
uint8_t* FindDestructor(const char* typeName) {
    auto base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    auto scan = [&](size_t step, auto&& test) -> uint8_t* { // initialised, readable data sections
        auto sec = IMAGE_FIRST_SECTION(nt);
        for (int s = 0; s < nt->FileHeader.NumberOfSections; ++s, ++sec) {
            const size_t size = std::min<size_t>(sec->Misc.VirtualSize, sec->SizeOfRawData);
            if ((sec->Characteristics & IMAGE_SCN_MEM_EXECUTE) || !(sec->Characteristics & IMAGE_SCN_MEM_READ) || size < 64) continue;
            for (uint8_t *p = base + sec->VirtualAddress, *e = p + size - 64; p < e; p += step) if (test(p)) return p;
        }
        return nullptr;
    };
    const size_t len = std::strlen(typeName) + 1;
    uint8_t *name = nullptr, *locator = nullptr, *slot = nullptr, *fn = nullptr;
    name = scan(8, [&](uint8_t* p) { return std::memcmp(p, typeName, len) == 0; });
    if (name) {
        const uint32_t type = uint32_t(name - 16 - base);
        // Locator fields: signature (1 on x64), offset, constructor offset, type, class data, itself.
        locator = scan(4, [&](uint8_t* p) { auto d = reinterpret_cast<uint32_t*>(p); return d[0] == 1 && d[1] == 0 && d[3] == type && d[5] == uint32_t(p - base); });
    }
    if (locator) slot = scan(8, [&](uint8_t* p) { return *reinterpret_cast<uint8_t**>(p) == locator; });
    if (slot) fn = reinterpret_cast<uint8_t**>(slot)[1];
    Log("class     %-12s %s +0x%llX", "main game", fn ? "ok" : "FAILED", fn ? static_cast<unsigned long long>(fn - base) : 0ull);
    return fn;
}

// EXTRA ZOOM LEVELS
// The zoom key steps through modes 0, 1 and 2 (1.2x, 1.35x and 1.5x) and back to 0. We add our levels
// between 2 and 0, farthest first. The game keeps seeing mode 0 for all of them: it indexes a table of
// four values with the mode and scripts can read it, so a new mode number would not be safe.

// HOW FAR OUT IS SAFE
// The game keeps the map around the camera in two stores that wrap around. All sizes are in world
// units; the view is 1080 / zoom high and as wide as the screen's shape makes it.
//   Ground:  4096 wide. A wider view shows the ground repeating at the sides.
//   Objects: 100 x 100 cells of 45, so 4500 wide. The game fills it 512 past each side of the view and
//            only adds cells that come into that area. If the area is wider than the store, new cells
//            overwrite ones that still count as loaded, so crops vanish and stay gone.
// So OnLoadArea makes the margin smaller when needed. It can't go below 6 cells: the game switches
// objects on within 6 cells of the view, and skips any that aren't loaded by then. That limits the view
// to 3870, which fits the ground too. Without the hook the view has to leave room for the full margin.
constexpr float kObjectsUsable = 98 * 45.0f; // two cells less, as the area is rounded outwards to whole cells
constexpr float kLoadMargin = 512.0f, kLeastMargin = 6 * 45.0f;
SafetyHookMid loadAreaHook;
bool ZoomFits(float zoom) {
    const float view = TargetAspect() * 1080.0f / zoom;
    return view <= kObjectsUsable - 2 * (loadAreaHook ? kLeastMargin : kLoadMargin);
}

// Once per frame, before cells are added. xmm6 = area to load, as left, top, right, bottom.
void OnLoadArea(SafetyHookContext& ctx) {
    float* area = ctx.xmm6.f32;
    for (int i = 0; i < 2; ++i) {
        const float excess = area[i + 2] - area[i] - kObjectsUsable;
        if (excess <= 0) continue;
        const float trim = (std::min)(excess / 2, kLoadMargin - kLeastMargin);
        area[i] += trim;
        area[i + 2] -= trim;
    }
}

// The added level the camera is at or moving to, or -1. Read from the camera, because the game also
// changes the zoom itself, for example after cutscenes.
int CurrentZoomLevel(void* cam) {
    if (At<int>(cam, kCamZoomMode) != 0) return -1;
    for (size_t i = 0; i < zoomLevels.size(); ++i)
        if (Near(At<float>(cam, kCamZoomTarget), zoomLevels[i], 0.001f)) return int(i);
    return -1;
}

// Zoom key, just before the new mode (r8d) is stored. rdi = map camera.
void OnZoomKey(SafetyHookContext& ctx) {
    void* cam = reinterpret_cast<void*>(ctx.rdi);
    const int mode = At<int>(cam, kCamZoomMode);
    const float target = At<float>(cam, kCamZoomTarget);
    const int current = CurrentZoomLevel(cam);
    zoomLevel = -1;
    if (current >= 0 || mode == 2) { // on to our next level that fits, or else to the game's 1.2x
        for (size_t i = size_t(current + 1); i < zoomLevels.size() && zoomLevel < 0; ++i)
            if (ZoomFits(zoomLevels[i])) zoomLevel = int(i);
        ctx.r8 = 0;
    }
    zoomChoice = { int(ctx.r8), zoomLevel };
    if (cfg.debug) Log("zoom key: mode %d target %.3f -> mode %d level %d", mode, target, int(ctx.r8), zoomLevel);
}

// Zoom key, just before the camera starts moving. r8 = address of the zoom to move to.
void OnZoomStart(SafetyHookContext& ctx) {
    if (zoomLevel >= 0) ctx.r8 = reinterpret_cast<uintptr_t>(&zoomLevels[zoomLevel]);
}

// A close-up is about to start. rcx = map camera, still with the player's zoom.
void OnCloseUp(SafetyHookContext& ctx) {
    zoomLevel = CurrentZoomLevel(reinterpret_cast<void*>(ctx.rcx));
    if (cfg.debug) Log("close-up: from level %d", zoomLevel);
}

// The game puts the player's zoom back after a close-up. rcx = the camera's zoom value, r8 as above.
void OnZoomRestore(SafetyHookContext& ctx) {
    const int mode = At<int>(reinterpret_cast<void*>(ctx.rcx - kCamZoom), kCamZoomMode);
    if (cfg.debug) Log("zoom restored: mode %d level %d", mode, zoomLevel);
    if (mode == 0 && zoomLevel >= 0) ctx.r8 = reinterpret_cast<uintptr_t>(&zoomLevels[zoomLevel]);
}

// KEEPING THE ZOOM
// Story scenes set the zoom to 1.2x and leave it there. This puts the player's choice back once they
// have control again. It only acts after control was lost: a zoom that a script sets while the player
// walks around is part of the game and stays.

// Runs every frame the camera is active, after the zoom key was looked up. rdi = map camera; rax = the
// key's state, or null while the player's input is blocked.
void OnZoomKeyCheck(SafetyHookContext& ctx) {
    static bool lost = false;
    static int steady = 0;
    static ULONGLONG last = 0;
    void* cam = reinterpret_cast<void*>(ctx.rdi);
    const ULONGLONG now = GetTickCount64();
    const bool gap = now - last > 250; // the camera was switched off for a while
    last = now;
    const bool control = ctx.rax && At<uint8_t>(cam, kCamFollows) && At<uint8_t>(cam, kCamMayZoom);
    if (cfg.debug) {
        static int before = -1;
        const int state = (ctx.rax ? 1 : 0) | (At<uint8_t>(cam, kCamFollows) ? 2 : 0) | (At<uint8_t>(cam, kCamMayZoom) ? 4 : 0) | At<int>(cam, kCamZoomMode) << 4;
        if (state != before || gap) Log("camera: input %d follows %d may zoom %d mode %d target %.3f%s", state & 1, state >> 1 & 1, state >> 2 & 1, state >> 4, At<float>(cam, kCamZoomTarget), gap ? " (after a gap)" : "");
        before = state;
    }
    if (!control || gap) { lost = true; steady = 0; return; }
    if (!lost || ++steady < 10) return; // a few frames, as scenes can hand control back and take it again
    const int mode = At<int>(cam, kCamZoomMode);
    if (mode < 0 || mode > 2 || At<void*>(cam, kCamQueue) != At<void*>(cam, kCamQueueEnd)) return; // close-up or scripted move: wait
    lost = false;
    if (zoomChoice.mode < 0) return;
    static const float own[] = { 1.2f, 1.35f, 1.5f };
    const bool added = zoomChoice.level >= 0 && ZoomFits(zoomLevels[zoomChoice.level]);
    const float* want = added ? &zoomLevels[zoomChoice.level] : &own[zoomChoice.mode];
    if (mode == zoomChoice.mode && Near(At<float>(cam, kCamZoomTarget), *want, 0.001f)) return;
    if (cfg.debug) Log("zoom brought back: %.3f -> %.3f", At<float>(cam, kCamZoomTarget), *want);
    zoomLevel = added ? zoomChoice.level : -1;
    At<int>(cam, kCamZoomMode) = zoomChoice.mode;
    float* zoom = &At<float>(cam, kCamZoom);
    startZoom(zoom, zoom + 1, want, &zoomTiming);
}

// Address used by a 7-byte instruction such as "mov rax, [rip+x]" (3 bytes, then a 32-bit offset).
template <class T> T RipTarget(uint8_t* instr) { return reinterpret_cast<T>(instr + 7 + *reinterpret_cast<int32_t*>(instr + 3)); }

// Finds everything first and only then hooks, so an unsupported game version is left untouched.
//
// A mid hook replaces a few bytes of code at its address. No other code may jump into the middle of
// those bytes, or the game crashes, so check the disassembly for jumps before moving one.
void Install() {
    uint8_t* buffer = Find("buffer", "48 8B C4 48 89 58 10 48 89 70 18 55 57 41 54 41 56 41 57 48 8D 68 A1 48 81 EC D0 00 00 00 "
                                     "0F 29 70 C8 0F 29 78 B8 44 0F 29 40 A8 48 8B DA 48 8B F9 48 89 91 A8 01 00 00");
    uint8_t* resize = Find("resize all", "48 89 5C 24 10 48 89 6C 24 18 48 89 74 24 20 57 41 54 41 55 41 56 41 57 48 81 EC 90 00 00 00 48 8B F1 48 89 4C 24 70 48 8B 05");
    uint8_t* one    = Find("resize one", "40 53 55 56 57 41 54 41 55 41 56 41 57 48 83 EC 48 41 8B E9 45 8B E0 44 8B EA 4C 8B F9 33 FF 89 7C 24 30");
    uint8_t* gfx    = Find("graphics", "48 C7 45 E7 00 00 00 00 48 8B 05 ?? ?? ?? ?? 66 0F 6E 88 E0 00 00 00 0F 5B C9 F3 0F 58 C8 66 0F 6E 90 E4 00 00 00");
    uint8_t* quadA  = Find("quad A", "48 8B 05 ?? ?? ?? ?? 0F 10 80 00 04 00 00 0F 29 45 90 48 C7 44 24 78 02 00 00 00");
    uint8_t* quadB  = Find("quad B", "0F 10 82 00 04 00 00 0F 29 44 24 70 48 C7 45 90 02 00 00 00 48 C7 45 98 13 00 00 00");
    uint8_t* panel  = Find("panel", "40 57 48 81 EC D0 00 00 00 80 B9 49 07 00 00 00 48 8B F9 74 ?? 80 B9 48 07 00 00 00");
    uint8_t* end    = FindDestructor(".?AVCTask_MainGame@@");
    if (!end || !buffer || !resize || !one || !gfx || !quadA || !quadB || !panel) { Log("This game version isn't supported. Nothing was changed."); return; }

    // Offsets step over the instructions in front of the one we want:
    //   gfx + 8     skips "mov qword [rbp-19h], 0" to reach "mov rax, [graphics object]"
    //   quadA + 14  is after "mov rax, [graphics object]" and "movups xmm0, [16:9 rectangle]"
    //   quadB + 7   is after "movups xmm0, [16:9 rectangle]"
    gfxGlobal = RipTarget<uint8_t**>(gfx + 8);
    resizeBuffer = reinterpret_cast<ResizeBufferFn>(one);
    gameEndHook = safetyhook::create_inline(end, EndMainGame);
    quadHooks.push_back(safetyhook::create_mid(quadA + 14, OnQuad));
    quadHooks.push_back(safetyhook::create_mid(quadB + 7, OnMainGameQuad));
    bool ok = gameEndHook && quadHooks[0] && quadHooks[1];
    if (ok && cfg.wideWorld) {
        bufferHook = safetyhook::create_inline(buffer, CreateBuffer);
        resizeHook = safetyhook::create_inline(resize, ResizeBuffers);
        ok = bufferHook && resizeHook;
    }
    if (ok && cfg.removePanel) { panelHook = safetyhook::create_inline(panel, DrawPanel); ok = bool(panelHook); }
    if (!ok) { bufferHook = {}; resizeHook = {}; gameEndHook = {}; panelHook = {}; quadHooks.clear(); Log("Hooking failed. Nothing was changed."); return; }
    Log("hooks installed");
    if (cfg.extendShades) { // optional: the rest works without it
        uint8_t* tiled  = Find("sprite tiled", "4C 8B 55 10 49 83 BA E8 04 00 00 00 0F 84 ?? ?? ?? ?? 48 8B 87 F0 00 00 00 41 B9 04 00 00 00 48 85 C0");
        uint8_t* single = Find("sprite one", "4C 8B 6D 00 4C 8B 55 10 49 83 BA E8 04 00 00 00 74 ?? 48 8B 87 F0 00 00 00 41 B9 04 00 00 00 48 85 C0");
        if (tiled && single) {
            tiledHook = safetyhook::create_mid(tiled, OnTiledSprite);
            singleHook = safetyhook::create_mid(single + 4, OnSingleSprite); // +4: other paths jump straight there, and hooking earlier crashes
        }
        Log("strips and shading: %s", tiledHook && singleHook ? "on" : "off");
        // Two functions make backdrops, each with a crop and a place step. All four hooks are needed:
        // changing only one step of a pair would stretch the picture.
        uint8_t* crop1  = Find("backdrop 1", "0F 10 80 00 04 00 00 0F 29 44 24 70 48 8D 54 24 70 48 8D 4C 24 60");
        uint8_t* place1 = Find("backdrop 2", "48 05 00 04 00 00 48 89 5C 24 58 48 85 DB");
        uint8_t* crop2  = Find("backdrop 3", "0F 10 80 00 04 00 00 0F 29 45 80 48 8D 55 80 48 8D 4C 24 50");
        uint8_t* place2 = Find("backdrop 4", "48 05 00 04 00 00 48 89 5D 80 48 85 DB");
        if (crop1 && place1 && crop2 && place2) {
            // +7 is after "movups xmm0, [16:9 rectangle]", +6 is after "add rax, 400h" (its address).
            backdropHooks.push_back(safetyhook::create_mid(crop1 + 7, OnBackdropCrop));
            backdropHooks.push_back(safetyhook::create_mid(place1 + 6, OnBackdropPlace));
            backdropHooks.push_back(safetyhook::create_mid(crop2 + 7, OnBackdropCrop));
            backdropHooks.push_back(safetyhook::create_mid(place2 + 6, OnBackdropPlace));
        }
        Log("menu backdrops: %s", backdropHooks.empty() ? "off" : "on");
        // +40 is the last step, which stores the finished rectangle.
        if (uint8_t* pause = Find("pause band", "F3 0F 58 DB F3 0F 58 D3 F3 41 0F 58 D2 0F 10 B5 B0 07 00 00 0F C6 F6 D2 F3 0F 10 F4 0F C6 F6 27 F3 0F 10 F2 0F C6 F6 39 0F 11 B5 B0 07 00 00"))
            pauseHook = safetyhook::create_mid(pause + 40, OnPauseBand);
        Log("pause band: %s", pauseHook ? "on" : "off");
        // +7 is before the position and scale are stored. The end of the signature is the flash's own
        // animation (599h, sequence 3Ch), which is what makes this place unique.
        if (uint8_t* flash = Find("lightning", "C7 45 50 02 00 00 00 C7 45 30 FF FF FF FF 0F 29 5C 24 60 0F 29 64 24 70 0F 29 6D 80 0F 28 45 30 0F 29 45 90 0F 29 75 A0 0F 28 45 50 0F 29 45 B0 48 8D 45 C0 48 89 44 24 28 48 8D 44 24 60 48 89 44 24 20 BA 07 00 00 00 41 B9 3C 00 00 00 41 B8 99 05 00 00"))
            lightningHook = safetyhook::create_mid(flash + 7, OnLightning);
        Log("lightning: %s", lightningHook ? "on" : "off");
    }
    if (cfg.wideWorld) { // optional too
        if (uint8_t* load = Find("load area", "66 0F 7F 75 C7 66 0F 7F 7D B7 4C 8D 45 C7 48 8D 55 B7 48 8B CF E8"))
            loadAreaHook = safetyhook::create_mid(load, OnLoadArea);
        Log("load area: %s", loadAreaHook ? "on" : "off");
    }
    if (!zoomLevels.empty() || cfg.keepZoom) { // optional too
        uint8_t* key     = Find("zoom key", "41 FF C0 B8 56 55 55 55 41 F7 E8 8B C2 C1 E8 1F 03 D0 8D 04 52 44 2B C0 44 89 87 70 02 00 00");
        uint8_t* restore = Find("zoom restore", "48 83 EC 38 66 0F 6F 05 ?? ?? ?? ?? 4D 8B C8 89 91 70 02 00 00");
        uint8_t* closeUp = Find("close-up", "C7 81 70 02 00 00 03 00 00 00 48 8B 81 20 03 00 00 48 39 81 18 03 00 00");
        if (key && restore && closeUp) {
            // The same function looks the key up first; the timing of the movement is copied from it too.
            // This comes first, because the hooks below overwrite some of the code it reads.
            uint8_t* check = cfg.keepZoom ? Find("zoom key check", "48 85 C0 74 32 80 B8 80 00 00 00 00 74 29 80 7D 0F 00") : nullptr;
            if (check && key[0x49] == 0xE8 && key[-0x3A] == 0x66 && key[-0x27] == 0x66) {
                startZoom = reinterpret_cast<decltype(startZoom)>(key + 0x4E + *reinterpret_cast<int32_t*>(key + 0x4A));
                memcpy(zoomTiming.time, key - 0x32 + *reinterpret_cast<int32_t*>(key - 0x36), 16);
                memcpy(zoomTiming.curve, key - 0x1F + *reinterpret_cast<int32_t*>(key - 0x23), 16);
                zoomTiming.easing = 0x1B;
                zoomHooks.push_back(safetyhook::create_mid(check, OnZoomKeyCheck));
            }
            // key + 0x18 stores the new mode; key + 0x45 and restore + 0x3D are just before the call
            // that starts the movement, once r8 is set.
            zoomHooks.push_back(safetyhook::create_mid(key + 0x18, OnZoomKey));
            zoomHooks.push_back(safetyhook::create_mid(key + 0x45, OnZoomStart));
            zoomHooks.push_back(safetyhook::create_mid(restore + 0x3D, OnZoomRestore));
            zoomHooks.push_back(safetyhook::create_mid(closeUp, OnCloseUp));
            for (auto& h : zoomHooks) if (!h) { zoomHooks.clear(); break; }
        }
        Log("extra zoom levels: %s, keep zoom: %s", zoomHooks.empty() || zoomLevels.empty() ? "off" : "on", zoomHooks.empty() || !startZoom ? "off" : "on");
    }
}

// Debug=1 only: records where an access violation happened, then lets the game handle it as usual.
LONG CALLBACK LogCrash(EXCEPTION_POINTERS* e) {
    static std::atomic<int> n{0};
    if (e->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && n++ < 3) {
        auto c = e->ContextRecord; auto base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        // 6 = look the module up by an address inside it, without adding a reference to it.
        HMODULE m = nullptr; GetModuleHandleExW(6, reinterpret_cast<LPCWSTR>(c->Rip), &m);
        Log("access violation at %p (game+0x%llX, module+0x%llX) address 0x%llX", reinterpret_cast<void*>(c->Rip), c->Rip - base,
            m ? c->Rip - reinterpret_cast<uintptr_t>(m) : 0ull, e->ExceptionRecord->ExceptionInformation[1]);
        Log("  rax %llX rcx %llX rdx %llX rbx %llX rsi %llX rdi %llX rbp %llX rsp %llX r8 %llX r10 %llX r13 %llX", c->Rax, c->Rcx, c->Rdx, c->Rbx, c->Rsi, c->Rdi, c->Rbp, c->Rsp, c->R8, c->R10, c->R13);
        Log("  module %p, game %p", m, reinterpret_cast<void*>(base));
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

// The .ini and .log sit next to the mod and share its file name, whatever that is.
void Start(HMODULE self) {
    wchar_t path[MAX_PATH]; GetModuleFileNameW(self, path, MAX_PATH);
    std::wstring stem(path); stem.resize(stem.find_last_of(L'.'));
    const std::wstring ini = stem + L".ini";
    auto num = [&](const wchar_t* sec, const wchar_t* key, int def) { return int(GetPrivateProfileIntW(sec, key, def, ini.c_str())); };
    cfg.enabled     = num(L"Ultrawide", L"Enabled", 1) != 0;
    cfg.wideWorld   = num(L"Ultrawide", L"WideWorld", 1) != 0;
    cfg.removePanel = num(L"Ultrawide", L"RemoveBlackPanel", 1) != 0;
    cfg.extendShades = num(L"Ultrawide", L"ExtendShades", 1) != 0;
    cfg.keepZoom = num(L"Ultrawide", L"KeepZoom", 1) != 0;
    cfg.worldHeight = num(L"Ultrawide", L"WorldHeight", 0);
    if (cfg.worldHeight < 0 || cfg.worldHeight > 4320) cfg.worldHeight = 0;
    wchar_t buf[32]; GetPrivateProfileStringW(L"Ultrawide", L"MaxAspect", L"0", buf, 32, ini.c_str());
    cfg.maxAspect = float(_wtof(buf));
    // Added zoom levels, farthest first. Only values below the game's own 1.2 make sense here.
    wchar_t list[128]; GetPrivateProfileStringW(L"Ultrawide", L"ExtraZoom", L"1.0,0.8", list, 128, ini.c_str());
    for (wchar_t *p = list, *next; *p; p = next) {
        const float v = wcstof(p, &next);
        if (next == p) { ++next; continue; }
        if (v >= 0.3f && v < 1.19f) zoomLevels.push_back(v);
    }
    std::sort(zoomLevels.begin(), zoomLevels.end());
    logFile = _wfsopen((stem + L".log").c_str(), L"w", _SH_DENYWR);
    Log("ViS Ultrawide Mod 0.4.2  enabled=%d wideWorld=%d removePanel=%d worldHeight=%d maxAspect=%.3f",
        cfg.enabled, cfg.wideWorld, cfg.removePanel, cfg.worldHeight, cfg.maxAspect);
    cfg.debug = num(L"Ultrawide", L"Debug", 0);
    if (cfg.debug) AddVectoredExceptionHandler(1, LogCrash);
    // Up to 0.3.4 the mod was called ViSWidescreen. Two copies would patch the same code, so leave it to the old one.
    const std::wstring old = stem.substr(0, stem.find_last_of(L'\\') + 1) + L"ViSWidescreen.asi";
    if (GetFileAttributesW(old.c_str()) != INVALID_FILE_ATTRIBUTES) {
        Log("ViSWidescreen.asi, this mod's old name, is still in the folder. Delete it to use this version.");
        return;
    }
    if (cfg.enabled) Install();
}

} // namespace

// The ASI loader (winmm.dll) loads this file as the game starts. The hooks go in right away because
// they must be in place before the game creates its buffers.
BOOL APIENTRY DllMain(HMODULE self, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) { DisableThreadLibraryCalls(self); Start(self); }
    return TRUE;
}
