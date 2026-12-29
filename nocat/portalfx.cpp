// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// The game's own Vice City portal, wherever and as big as we like. Its secret at Reactor 2 plays these effects; which ones was read from the
// game's list of running effects while it was open (portal-egg-notes.md, portalscene.cpp). They run by themselves until stopped: nothing is
// drawn per frame. Everything here belongs on the UI fiber; nothing waits.
#include "kerosene.h"
#include <algorithm>
#include <cmath>
namespace nocat::portalscene { int allowTint(); }  // portalscene.cpp
namespace nocat::portalfx {
// which: 0 and 1 the two you place, 2 and 3 the Portal Gun's, 4 the Malibu Club's way out. at: the middle. heading: radians. size: metres across
bool show(int which, const Vector3& at, float heading, float size);
bool oval(int which, const Vector3& at, const Vector3& right, const Vector3& up, float halfWide, float halfHigh);  // any way up: right and up are its own
void hide(int which);  // it closes the way it does in the game, over a few seconds
void tick(double now);
void off();
int alive(int which);  // how many of its two effects are running

namespace {
constexpr uint32_t kAsset = 0x0F7F0725u, kRing = 0x9CEAD385u, kVortex = 0x52E5FEABu, kSize = 0xC052961Eu, kOpen = 0x4C454EABu;
constexpr uint64_t kAsk = 0x43F2B1700D4DCAC4ull, kHave = 0x6EC70A299A448D0Dull, kUse = 0x3DCB22ED5EF24F80ull, kStart = 0x98DF1D7AC33CD18Cull;
constexpr float kBlue[] = {0.12f, 0.55f, 2.2f};  // what the first portal's own colors are multiplied by
constexpr float kPurple[] = {0.6f, 0.3f, 0.7f}, kOwn[] = {1.f, 1.f, 1.f};  // the second one's swirl, less white in the middle; its ring as the game has it
constexpr float kRadius = 2.1f, kNear = 250.f, kFar = 300.f;  // metres at scale 1; started within kNear of you, stopped past kFar
struct Portal { bool on = false; Vector3 at{}, right{}, up{}; float radius = 2.f; int ring = 0, vortex = 0; double born = 0, next = 0; bool tinted = false; } g_portal[5];

bool valid(int which) { return which >= 0 && which < 5; }
bool lives(int fx) { return fx > 0 && (GRAPHICS::DOES_PARTICLE_FX_LOOPED_EXIST(fx) & 0xFF); }
void stop(Portal& p) {
    for (int* fx : {&p.ring, &p.vortex}) {
        if (lives(*fx)) { GRAPHICS::STOP_PARTICLE_FX_LOOPED(*fx, FALSE); GRAPHICS::REMOVE_PARTICLE_FX(*fx, FALSE); }
        *fx = 0;
    }
    p.tinted = false;
}
Vector3 cross(const Vector3& a, const Vector3& b) { return game::vec(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
// The rotation (pitch, roll, yaw; order 2) of something whose x is the portal's right and whose y points out of it.
Vector3 turned(const Vector3& x, const Vector3& y) {
    const Vector3 z = cross(x, y);
    const float s = std::clamp(y.z, -1.f, 1.f), k = game::rotIsDegrees() ? 57.29578f : 1.f;
    if (std::fabs(s) > 0.9995f) return game::vec(std::asin(s) * k, (s > 0 ? 1.f : -1.f) * std::atan2(x.y, x.x) * k, 0.f);  // flat on the floor or ceiling
    return game::vec(std::asin(s) * k, std::atan2(-x.z, z.z) * k, std::atan2(-y.x, y.y) * k);
}
// How strong the effects are drawn: the game's eye opens wide in the dark, where full strength is a white ball; by day anything less is faint.
float strength(float night) {
    if (INTERIOR::GET_INTERIOR_FROM_ENTITY(game::me()) != 0) return std::sqrt(night);
    const float t = float(CLOCK::GET_CLOCK_HOURS()) + float(CLOCK::GET_CLOCK_MINUTES()) / 60.f;
    const float sun = std::clamp(std::min((t - 5.5f) / 2.f, (20.f - t) / 2.f), 0.f, 1.f);
    return std::pow(night, 1.f - sun);
}
int start(uint32_t effect, const Portal& p, float size, float open) {
    vh::invoke<void>(kUse, int(kAsset));
    const int fx = vh::invoke<int>(kStart, int(effect), p.at, turned(p.right, cross(p.up, p.right)), p.radius / kRadius, FALSE, FALSE, FALSE, TRUE, 0);
    if (fx <= 0) return 0;
    GRAPHICS::SET_PARTICLE_FX_LOOPED_EVOLUTION(fx, int(kSize), size, FALSE);
    if (open > 0.f) GRAPHICS::SET_PARTICLE_FX_LOOPED_EVOLUTION(fx, int(kOpen), open, FALSE);
    GRAPHICS::SET_PARTICLE_FX_LOOPED_FAR_CLIP_DIST(fx, kFar);
    return fx;
}
// The ring at once, the vortex half a second later, as it opens in the game. True when both are there.
bool keep(Portal& p, double now) {
    if (!(vh::invoke<BOOL>(kHave, kAsset) & 0xFF)) { vh::invoke<void>(kAsk, kAsset); return false; }
    if (!lives(p.ring)) { p.ring = start(kRing, p, 0.1f, 0.f); p.born = now; }
    if (now > p.born + 0.5 && !lives(p.vortex)) p.vortex = start(kVortex, p, 0.8f, 1.f);
    if (lives(p.ring)) GRAPHICS::SET_PARTICLE_FX_LOOPED_ALPHA(p.ring, strength(0.06f));
    if (lives(p.vortex)) GRAPHICS::SET_PARTICLE_FX_LOOPED_ALPHA(p.vortex, strength(0.0015f));
    const bool both = lives(p.ring) && lives(p.vortex);
    if (both && !p.tinted) p.tinted = nocat::portalscene::allowTint() > 0;
    if (p.tinted) {
        const bool blue = (&p - g_portal) % 2 == 0;
        for (int fx : {p.ring, p.vortex}) {
            const float* c = blue ? kBlue : fx == p.vortex ? kPurple : kOwn;
            GRAPHICS::SET_PARTICLE_FX_LOOPED_COLOUR(fx, c[0], c[1], c[2], FALSE);
        }
    }
    return both;
}
}  // namespace

bool oval(int which, const Vector3& at, const Vector3& right, const Vector3& up, float halfWide, float halfHigh) {
    if (!valid(which) || !std::isfinite(at.x + at.y + at.z + right.x + right.y + right.z + up.x + up.y + up.z + halfWide + halfHigh) || !game::nativeOk(kStart)) return false;
    hide(which);
    Portal& p = g_portal[which];
    p.on = true;
    p.at = at;
    p.right = right;
    p.up = up;
    p.radius = std::clamp((halfWide + halfHigh) * 0.5f, 0.5f, 6.f);  // it's always round
    p.next = 0;
    return true;
}
bool show(int which, const Vector3& at, float heading, float size) {
    return oval(which, at, game::vec(std::cos(heading), std::sin(heading), 0.f), game::vec(0.f, 0.f, 1.f), size * 0.5f, size * 0.5f);
}
void hide(int which) {
    if (!valid(which)) return;
    stop(g_portal[which]);
    g_portal[which].on = false;
}
void tick(double now) {
    if (std::none_of(std::begin(g_portal), std::end(g_portal), [](const Portal& p) { return p.on; })) return;
    const Entity me = game::me();
    if (!game::exists(me)) return;
    const Vector3 c = game::coords(me);
    for (Portal& p : g_portal) {
        if (!p.on || now < p.next) continue;
        const float d = game::dist(c, p.at);
        if (d > kFar) { stop(p); p.next = now + 1.0; }
        else if (d < kNear) p.next = now + (keep(p, now) ? 1.0 : 0.1);
    }
}
void off() {
    hide(0);
    hide(1);
}
bool door(int which, Vector3* at, Vector3* right, Vector3* up, float* radius) {  // powershare.cpp: the ones you made, 0 to 3
    if (!valid(which) || which > 3 || !g_portal[which].on) return false;
    const Portal& p = g_portal[which];
    *at = p.at; *right = p.right; *up = p.up; *radius = p.radius;
    return true;
}
int alive(int which) { return valid(which) ? int(lives(g_portal[which].ring)) + int(lives(g_portal[which].vortex)) : 0; }
}  // namespace nocat::portalfx
