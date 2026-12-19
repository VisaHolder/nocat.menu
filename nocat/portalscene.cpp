// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// The game's own Vice City portal: the scene its secret plays at Reactor 2 (portal-egg-notes.md, last section). Test builds look at it first.
// The scene functions aren't natives: they're called by address, on 1.0.2.1 only, each one's first bytes checked, under our guard.
#include "seh.h"
#include "fastmem.h"
#include <algorithm>
#include <cmath>
#include <cstring>
namespace nocat::portalscene {
struct Fx { uint32_t effect = 0, asset = 0; Vector3 at{}, off{}; float scale = 0; float rgba[4] = {}; float m[12] = {}; std::string evo; };
int listFx(const Vector3& near_, float within, Fx* out, int cap);
void tint(const Vector3& near_, float within, float r, float g, float b);
int allowTint();
bool supported();
uint64_t make(uint32_t scene, uint64_t flags);  // its id; 0: the game didn't make it
bool place(uint64_t id, const Vector3& at, const Vector3& rot);
bool whereIs(uint64_t id, Vector3* at, Vector3* rot);
bool load(uint64_t id);
bool start(uint64_t id);
bool loaded(uint64_t id);
bool running(uint64_t id);
float phase(uint64_t id);
void stop(uint64_t id);
bool setBool(uint64_t id, uint32_t name, bool on);
bool setString(uint64_t id, uint32_t name, uint32_t value);

namespace {
constexpr uint64_t kMake = 0x6E60C14FB1196778ull, kCan = 0xEE566962A01B2640ull;
struct Fn { uint64_t rva; };
constexpr Fn kOrigin{0x4BFF300}, kLoad{0x19AB8D0}, kLoaded{0x4BFD720}, kRunning{0x4BFE690}, kStart{0x4BFE420}, kAbort{0x4BFE4E0}, kGetOrigin{0x4BFF410},
             kPhase{0x4BFF160}, kBool{0x4C003D0}, kString{0x1DBC6B0};
uint64_t base() {
    static const uint64_t b = getGameVersion() == KEROSENE_GAME_BUILD ? reinterpret_cast<uint64_t>(getGameBase()) : 0;
    return b;
}
template <typename T> T as(const Fn& f) { return reinterpret_cast<T>(base() + f.rva); }
}  // namespace

bool supported() {  // every function starts like one: a push, a sub rsp or a move of its arguments
    static int s_ok = 0;
    if (s_ok) return s_ok > 0;
    s_ok = base() && game::nativeOk(kMake) && game::nativeOk(kCan) ? 1 : -1;
    for (const Fn& f : {kOrigin, kLoad, kLoaded, kRunning, kStart, kAbort, kGetOrigin, kPhase, kBool, kString}) {
        uint8_t b[16] = {};
        if (s_ok < 0 || !memRead(reinterpret_cast<const void*>(base() + f.rva), b, sizeof b)) { s_ok = -1; break; }
        std::string t;
        for (uint8_t x : b) t += util::fmt("%02X ", x);
        util::log("portalscene: %llX: %s", (unsigned long long)f.rva, t.c_str());
        static const uint8_t kSame[16] = {0x56, 0x48, 0x83, 0xEC, 0x40, 0x48, 0x8D, 0x74, 0x24, 0x28, 0x48, 0x89, 0xCA, 0x48, 0x89, 0xF1};
        const bool simple = f.rva == kLoad.rva || f.rva == kLoaded.rva || f.rva == kStart.rva || f.rva == kRunning.rva || f.rva == kPhase.rva;
        if (b[0] == 0xCC || b[0] == 0x00 || (simple && std::memcmp(b, kSame, sizeof kSame))) s_ok = -1;
    }
    return s_ok > 0;
}
uint64_t make(uint32_t scene, uint64_t flags) {
    if (!supported() || !(vh::invoke<BOOL>(kCan, scene) & 0xFF)) return 0;
    const uint64_t o = vh::invoke<uint64_t>(kMake, scene, flags, 0, FALSE, TRUE);
    uint64_t id = 0;
    if (o < 0x10000 || o >> 47 || !memRead(reinterpret_cast<const void*>(o + 0x10), &id, 8)) return 0;
    // The object belongs to the scripts' collector, which ends the scene when it clears the object away (after a second or two, as no script
    // holds it). Without its id it has nothing to end: the scene is ours then, until stop().
    const uint64_t none = 0;
    if (!memWrite(reinterpret_cast<void*>(o + 0x10), &none, 8)) return 0;
    return id;
}
bool place(uint64_t id, const Vector3& at, const Vector3& rot) {
    alignas(16) float p[4] = {at.x, at.y, at.z, 0.f}, r[4] = {rot.x, rot.y, rot.z, 0.f};
    NC_TRY { as<void (*)(uint64_t, const float*, const float*, int)>(kOrigin)(id, p, r, 2); return true; } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { return false; }
    return false;
}
bool whereIs(uint64_t id, Vector3* at, Vector3* rot) {
    alignas(16) float p[4] = {}, r[4] = {};
    NC_TRY { as<void (*)(uint64_t, float*, float*, int)>(kGetOrigin)(id, p, r, 2); } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { return false; }
    *at = game::vec(p[0], p[1], p[2]);
    *rot = game::vec(r[0], r[1], r[2]);
    return true;
}
bool load(uint64_t id) { NC_TRY { as<void (*)(uint64_t)>(kLoad)(id); return true; } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { return false; } return false; }
bool start(uint64_t id) { NC_TRY { as<void (*)(uint64_t)>(kStart)(id); return true; } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { return false; } return false; }
bool loaded(uint64_t id) { bool b = false; NC_TRY { b = as<bool (*)(uint64_t)>(kLoaded)(id); } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { b = false; } return b; }
bool running(uint64_t id) { bool b = false; NC_TRY { b = as<bool (*)(uint64_t)>(kRunning)(id); } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { b = false; } return b; }
float phase(uint64_t id) { float f = -1.f; NC_TRY { f = as<float (*)(uint64_t)>(kPhase)(id); } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { f = -1.f; } return f; }
void stop(uint64_t id) { NC_TRY { as<void (*)(uint64_t, bool, bool, bool)>(kAbort)(id, true, true, true); } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { } }
bool setBool(uint64_t id, uint32_t name, bool on) { NC_TRY { as<void (*)(uint64_t, uint32_t, int, int)>(kBool)(id, name, on, 0); return true; } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { return false; } return false; }
bool setString(uint64_t id, uint32_t name, uint32_t value) { NC_TRY { as<void (*)(uint64_t, uint32_t, uint32_t)>(kString)(id, name, value); return true; } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { return false; } return false; }
// Every particle effect running near a place, as the game's own list has it (512 at most), with the asset it comes from. Only reads.
namespace {
template <typename T> bool get(uint64_t at, T* out) { return at >= 0x10000 && !(at >> 47) && memRead(reinterpret_cast<const void*>(at), out, sizeof(T)); }
uint32_t assetOf(uint32_t effect) {
    const uint64_t b = base();
    for (int s = 0; s < 256; ++s) {
        uint64_t used = 0, gone = 0, def = 0, list = 0, names = 0;
        uint32_t asset = 0;
        uint16_t n = 0;
        if (!get(b + 0x7BBBC00 + 8 * (s / 64), &used) || !get(b + 0x7BBBC20 + 8 * (s / 64), &gone) || !((used & ~gone) >> (s % 64) & 1)) continue;
        if (!get(b + 0x7BBBC48 + 4 * s, &asset) || !get(b + 0x7BBC050 + 8 * s, &def) || !get(def + 0x28, &list) || !get(list + 0x28, &n) || !get(list + 0x20, &names) || n > 4096) continue;
        std::vector<uint32_t> all(n);
        if (n && memRead(reinterpret_cast<const void*>(names), all.data(), n * 4u) && std::find(all.begin(), all.end(), effect) != all.end()) return asset;
    }
    return 0;
}
}  // namespace
int listFx(const Vector3& near_, float within, Fx* out, int cap) {
    const uint64_t b = base();
    uint64_t pool = 0, bits = 0;
    int n = 0;
    if (!b || !get(b + 0xA92EA38, &pool) || !get(b + 0xA92EA20, &bits)) return 0;
    for (int i = 0; i < 512 && n < cap; ++i) {
        uint64_t in = 0, not_ = 0, rule = 0;
        const uint64_t m = 1ull << (i % 64), at = pool + uint64_t(i) * 0x10A0;
        if (!get(bits + 0x440 + 8 * (i / 64), &in) || !get(bits + 0x480 + 8 * (i / 64), &not_) || !(in & m) || (not_ & m) || !get(at, &rule) || !rule) continue;
        Fx f;
        float where[3] = {}, off[3] = {};
        if (!get(rule + 0x230, &f.effect) || !get(at + 0x1C0, &where) || !get(at + 0x200, &off)) continue;
        f.at = game::vec(where[0], where[1], where[2]);
        f.off = game::vec(off[0], off[1], off[2]);
        if (!std::isfinite(where[0] + where[1] + where[2]) || game::dist(f.at, near_) > within) continue;
        get(at + 0x35C, &f.scale);
        get(at + 0x300, &f.rgba);
        get(at + 0x190, &f.m);
        uint64_t e = 0, names = 0;
        uint16_t count = 0;
        if (get(rule + 0x48, &e) && e && get(e + 8, &count) && get(e, &names)) for (int k = 0; k < count && k < 8; ++k) {
            uint32_t h = 0;
            uint8_t v = 0;
            if (get(names + 0x18ull * k + 8, &h) && get(at + 0x3B0 + k, &v)) f.evo += util::fmt(" %08X=%.2f", h, v / 255.0);
        }
        f.asset = assetOf(f.effect);
        out[n++] = f;
    }
    return n;
}
void tint(const Vector3& near_, float within, float r, float g, float b) {  // the color of the portal's effects there, in the running effects themselves
    const uint64_t b0 = base();
    uint64_t pool = 0, bits = 0;
    if (!b0 || !get(b0 + 0xA92EA38, &pool) || !get(b0 + 0xA92EA20, &bits)) return;
    for (int i = 0; i < 512; ++i) {
        uint64_t in = 0, not_ = 0, rule = 0;
        const uint64_t m = 1ull << (i % 64), at = pool + uint64_t(i) * 0x10A0;
        uint32_t effect = 0;
        float where[3] = {};
        if (!get(bits + 0x440 + 8 * (i / 64), &in) || !get(bits + 0x480 + 8 * (i / 64), &not_) || !(in & m) || (not_ & m) || !get(at, &rule) || !rule || !get(rule + 0x230, &effect)) continue;
        if ((effect != 0x9CEAD385u && effect != 0x52E5FEABu) || !get(at + 0x1C0, &where) || game::dist(game::vec(where[0], where[1], where[2]), near_) > within) continue;
        const float c[3] = {r, g, b};
        memWrite(reinterpret_cast<void*>(at + 0x300), c, sizeof c);
    }
}
// The portal's particles multiply their color by the effect's own only as far as a switch in their color rule says, and it's at 0. To 1: each
// running portal can have its own color, and one left at 1,1,1 looks as ever. Found from a live effect each time, so nothing stale is written.
// Returns how many rules were switched on now or before; 0: no portal runs yet.
int allowTint() {
    const uint64_t b = base();
    uint64_t pool = 0, bits = 0;
    int n = 0;
    static int s_said = 0;
    if (!b || !get(b + 0xA92EA38, &pool) || !get(b + 0xA92EA20, &bits)) return 0;
    uint64_t done[2] = {};
    for (int i = 0; i < 512; ++i) {
        uint64_t in = 0, not_ = 0, rule = 0, events = 0;
        const uint64_t m = 1ull << (i % 64), at = pool + uint64_t(i) * 0x10A0;
        uint32_t effect = 0;
        uint16_t count = 0;
        if (!get(bits + 0x440 + 8 * (i / 64), &in) || !get(bits + 0x480 + 8 * (i / 64), &not_) || !(in & m) || (not_ & m) || !get(at, &rule) || !rule || !get(rule + 0x230, &effect)) continue;
        const int which = effect == 0x9CEAD385u ? 0 : effect == 0x52E5FEABu ? 1 : -1;
        if (which < 0 || done[which] == rule || !get(rule + 0x38, &events) || !get(rule + 0x40, &count) || count > 64) continue;
        done[which] = rule;
        for (int k = 0; k < count; ++k) {
            uint64_t e = 0, part = 0, has = 0, list = 0, c = 0, kind = 0;
            uint32_t type = 1;
            float amount = 0;
            if (!get(events + 8ull * k, &e) || !e || !get(e + 0xC, &type) || type || !get(e + 0x58, &part) || !part || !get(part + 0x180, &has) || !(has & 0x80000) || !get(part + 0x188, &list)) continue;
            if (!get(list + 8ull * uint64_t(__builtin_popcountll(has & 0x7FFFF)), &c) || !c || !get(c, &kind) || kind != b + 0x66D1DF0 || !get(c + 0x1BC, &amount)) continue;
            if (s_said < 15) { ++s_said; util::log("portalscene: effect %08X, part %d: tint switch %.2f", effect, k, amount); }
            if (!std::isfinite(amount) || amount < 0.f || amount > 1.f) continue;
            const float one = 1.f;
            if (amount == 1.f || memWrite(reinterpret_cast<void*>(c + 0x1BC), &one, 4)) ++n;
        }
    }
    return done[0] && done[1] ? n : 0;
}
}  // namespace nocat::portalscene
