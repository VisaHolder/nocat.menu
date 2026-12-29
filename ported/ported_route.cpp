// Turn-by-turn directions: a small card over the map says what comes next ("Turn right at NE 2nd St", "500 ft"), with exits, roundabouts, U-turns
// and keeping left or right. Full licence texts: licenses/ported/route.txt.
//   What to say and when: Better Directions 1.5.8, ahhmaggieno, 91d16a1 (MIT)                 ported_route_engine.inl, ported_route_exits.inc, ported_route_roundabouts.inc
//   The signs on the card: the same, redrawn without its tile                                here
// The card lies exactly over the game's own small route card, which can't be switched off: that one says the same with less.
// The arrows on the road, over turns and their braking colours are in ported_drive.cpp (namespace arrows), on the same page.
#include "kerosene.h"
#include "drivetrain.h"
#include "seh.h"
#include <windows.h>
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>
namespace nativeWardrobe { bool nocatShopUp(); }  // native_wardrobe.cpp: one of the game's shop menus is up, nothing of ours over it

namespace nocat::ported_play { void cardIs(bool (*up)()); }  // ported_play.cpp: tells Street Names about the card

namespace nocat::ported_route {
namespace {
bool yes(BOOL b) { return (b & 0xFF) != 0; }  // some of the game's answers fill only the low byte
bool peek(uintptr_t from, void* to, size_t n) {
    if (from < 0x10000 || (from >> 47)) return false;
    NC_TRY { memcpy(to, reinterpret_cast<const void*>(from), n); return true; } NC_EXCEPT(0) { return false; }
    return false;
}
uintptr_t base() {  // 0: not the build these places were found in
    static const uintptr_t b = [] {
        const uintptr_t g = reinterpret_cast<uintptr_t>(getGameBase());
        uint32_t pe = 0, stamp = 0, size = 0;
        return g && peek(g + 0x3C, &pe, 4) && pe < 0x1000 && peek(g + pe + 8, &stamp, 4) && stamp == KEROSENE_GAME_BUILD && peek(g + pe + 0x50, &size, 4) && size >= 0x0B06D000u ? g : uintptr_t(0);
    }();
    return b;
}
uintptr_t g_base = 0;
#include "ported_route_engine.inl"

bool metric() { return drive::settings.units != 0; }  // as the speedometer beside it

bool g_on = false;
bool g_faulted = false;  // the route's memory wasn't as expected: no directions until the game restarts
Ped g_who{};
double g_next = 0, g_drawnAt = -100.0;
int g_drawn = 0;

void forget() {
    g_maneuver = {};
    g_way = {};
    g_instruction = {};
    g_route.clear();
    g_routeDistance.clear();
    g_routeStreet.clear();
    g_roundabouts.clear();
    g_namesTo = 0.0;
    g_rampRoad = 0;
    g_leftRoute = false;
    g_followedSlot = -1;
    g_maneuverMs = g_followedMs = g_routeReadMs = 0;
}

// ======== the card ========
using Line = void (*)(float, float, float, float, float, uint32_t);
using Poly = void (*)(const float*, int, uint32_t);
template <class F> F overlay(const char* name) { HMODULE m = GetModuleHandleW(L"ViceHook.dll"); return m ? reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(m, name))) : nullptr; }
Line g_line = nullptr;
Poly g_poly = nullptr;
float g_aspect = 16.f / 9.f;
uint32_t g_ink = 0;  // the sign's colour
constexpr float kPi = 3.14159265f;

// In parts of the window's height, both ways.
struct ArrowPoint { float x, y; };
void poly(const ArrowPoint* p, int n) {
    float xy[128];
    if (!g_poly || n < 3 || n > 64) return;
    for (int i = 0; i < n; ++i) xy[i * 2] = p[i].x / g_aspect, xy[i * 2 + 1] = p[i].y;
    g_poly(xy, n, g_ink);
    ui::noteDrew();
}
void stroke(ArrowPoint a, ArrowPoint b, float w) { if (g_line) { g_line(a.x / g_aspect, a.y, b.x / g_aspect, b.y, w, g_ink); ui::noteDrew(); } }
void dot(ArrowPoint c, float r) {
    ArrowPoint p[20];
    for (int i = 0; i < 20; ++i) { const float a = 2.f * kPi * float(i) / 20.f; p[i] = {c.x + r * std::cos(a), c.y + r * std::sin(a)}; }
    poly(p, 20);
}
// A convex shape with its corners rounded.
int rounded(const ArrowPoint* corners, int count, float radius, ArrowPoint* out) {
    constexpr int arcSteps = 6;
    int points = 0;
    for (int i = 0; i < count; ++i) {
        const ArrowPoint c = corners[i], before = corners[(i + count - 1) % count], after = corners[(i + 1) % count];
        float inX = before.x - c.x, inY = before.y - c.y, outX = after.x - c.x, outY = after.y - c.y;
        const float inLength = std::hypot(inX, inY), outLength = std::hypot(outX, outY);
        if (inLength < 1e-5f || outLength < 1e-5f) { out[points++] = c; continue; }
        inX /= inLength; inY /= inLength; outX /= outLength; outY /= outLength;
        const float angle = std::atan2(std::fabs(inX * outY - inY * outX), inX * outX + inY * outY), half = angle * 0.5f, tangent = std::tan(half);
        const float bx = inX + outX, by = inY + outY, bl = std::hypot(bx, by);
        if (tangent < 1e-4f || angle > 3.1f || bl < 1e-5f) { out[points++] = c; continue; }
        const float cut = radius / tangent, far_ = radius / std::sin(half);
        const ArrowPoint m{c.x + bx / bl * far_, c.y + by / bl * far_};
        const float from = std::atan2(c.y + inY * cut - m.y, c.x + inX * cut - m.x);
        float sweep = std::atan2(c.y + outY * cut - m.y, c.x + outX * cut - m.x) - from;
        while (sweep > kPi) sweep -= 2.f * kPi;
        while (sweep < -kPi) sweep += 2.f * kPi;
        for (int s = 0; s <= arcSteps; ++s) { const float at = from + sweep * (float(s) / arcSteps); out[points++] = {m.x + radius * std::cos(at), m.y + radius * std::sin(at)}; }
    }
    return points;
}
// Every sign is made of these, for a square of side h: strokes h * .070 wide and one head.
void head(ArrowPoint base_, float x, float y, float length, float h) {  // the middle of its base, and the way it points
    const float half = h * 0.165f;
    const ArrowPoint corners[3] = {{base_.x + x * length, base_.y + y * length}, {base_.x - y * half, base_.y + x * half}, {base_.x + y * half, base_.y - x * half}};
    ArrowPoint p[3 * 7];
    poly(p, rounded(corners, 3, h * 0.040f, p));
}
void arc(ArrowPoint c, float radius, float w, float from, float to) {  // degrees, counterclockwise from the right
    constexpr int steps = 31;  // both its edges are then 64 points, the most there may be
    ArrowPoint p[2 * (steps + 1)];
    for (int i = 0; i < 2 * (steps + 1); ++i) {
        const bool outside = i <= steps;
        const float a = (from + (to - from) * float(outside ? i : 2 * steps + 1 - i) / steps) * kPi / 180.f, r = radius + (outside ? w : -w) * 0.5f;
        p[i] = {c.x + r * std::cos(a), c.y - r * std::sin(a)};
    }
    poly(p, 2 * (steps + 1));
}
void turnSign(ArrowPoint c, float h, int way) {
    const float dir = way < 0 ? -1.f : 1.f, w = h * 0.070f, half = w * 0.5f, run = h * 0.165f, length = h * 0.26f, stem = h * 0.34f;
    const float minY = -h * 0.165f, maxY = stem + half, x = c.x - dir * (run - half + length - half) * 0.5f, y = c.y - (minY + maxY) * 0.5f;  // the ink in the middle
    stroke({x, y + stem}, {x, y}, w);
    stroke({x, y}, {x + dir * run, y}, w);
    dot({x, y}, half);
    dot({x, y + stem}, half);
    head({x + dir * (run - half), y}, dir, 0.f, length, h);
}
void aheadSign(ArrowPoint c, float h, int lean) {  // straight up, or for an exit leaning to its side as on the exit signs
    const float w = h * 0.070f, length = h * 0.26f, stem = h * 0.26f, from = (length - stem) * 0.5f, side = std::sin(float(lean) * 0.785398f), up = std::cos(float(lean) * 0.785398f);
    const auto turned = [&](float y) { return ArrowPoint{c.x - y * side, c.y + y * up}; };
    stroke(turned(from + stem), turned(from - w * 0.5f), w);
    dot(turned(from + stem), w * 0.5f);
    head(turned(from), side, -up, length, h);
}
void backSign(ArrowPoint c, float h, int way) {  // up, over and down again
    const float side = way < 0 ? -1.f : 1.f, w = h * 0.070f, half = w * 0.5f, r = h * 0.150f, from = h * 0.050f, length = h * 0.26f, tip = from + length;
    const float x = c.x - side * h * 0.050f, y = c.y + (r + half - tip) * 0.5f, stemX = x - side * r, headX = x + side * r, end = y + tip - half;
    arc({x, y}, r, w, 0.f, 180.f);
    stroke({stemX, y - w * 0.1f}, {stemX, end}, w);
    dot({stemX, end}, half);
    stroke({headX, y - w * 0.1f}, {headX, y + from + half}, w);
    head({headX, y + from}, 0.f, 1.f, length, h);
}
void ringSign(ArrowPoint c, float h, int way) {  // in from below, round the ring and out: left, ahead or right. The part not driven is fainter
    const float w = h * 0.070f, half = w * 0.5f, r = h * 0.125f, stemEnd = r + h * 0.130f, length = h * 0.24f, from = r + h * 0.060f;
    const float x = float(way), y = way == 0 ? -1.f : 0.f, tip = from + length, edge = r + half;
    const ArrowPoint m{c.x - x * (tip - edge) * 0.5f, c.y - (stemEnd + half - (way == 0 ? tip : edge)) * 0.5f};
    const float out = 90.f - 90.f * x;
    const uint32_t ink = g_ink;
    g_ink = (ink & 0xFFFFFF00u) | 0x55u;
    arc(m, r, w, out, 270.f);
    g_ink = ink;
    arc(m, r, w, -90.f, out);
    stroke({m.x, m.y + r - half}, {m.x, m.y + stemEnd}, w);
    dot({m.x, m.y + stemEnd}, half);
    stroke({m.x + x * (r - half), m.y + y * (r - half)}, {m.x + x * (from + half), m.y + y * (from + half)}, w);
    head({m.x + x * from, m.y + y * from}, x, y, length, h);
}

// Rows of our own on other pages: the switch behind a row by its name, looked up once.
const bool* rowOf(const char* label) {
    for (int i = 0, n = ui::menuCount(); i < n; ++i)
        for (const ui::Item& it : ui::get(i).items)
            if (it.type == ui::Type::Toggle && it.b && it.key == label) return it.b;
    return nullptr;
}
bool isOn(const char* label, const bool** at, bool* looked) {
    if (!*looked) { *looked = true; *at = rowOf(label); if (!*at) util::log("route: no row called %s", label); }
    return *at && **at;
}
bool noHud() { static const bool* s_at = nullptr; static bool s_looked = false; return isOn("Hide the Whole HUD", &s_at, &s_looked); }
bool bigMap() { static const bool* s_at = nullptr; static bool s_looked = false; return isOn("Big Minimap", &s_at, &s_looked); }

bool mayShow() {
    if (ui::hidden() || noHud() || spooner::hudHidden() || nativeWardrobe::nocatShopUp()) return false;
    if (noclip::active() || freecam::active() || spooner::active()) return false;
    if (ui::isOpen() && ui::settings.menuSide != 1) return false;  // the menu is on that side of the screen
    if (!yes(CAM::IS_GAMEPLAY_CAM_RENDERING()) && !firstperson::on()) return false;  // not over a cutscene
    return !yes(CAM::IS_SCREEN_FADING_OUT()) && !yes(CAM::IS_SCREEN_FADED_OUT());
}
// Heights are parts of the window's height. The game's own route card is .0299 to .3094 across and .7556 to .8111 down: all of it is covered.
void card(const Instruction& s) {
    constexpr float kLeft = 0.0292f, kTop = 0.7535f, kFoot = 0.8112f, kWide = 0.2810f, kWidest = 0.3580f;  // the speedometer starts beside and just under it
    constexpr float kPad = 0.0130f, kSign = 0.0500f, kText = 0.0210f, kSmall = 0.0160f;
    constexpr uint32_t kBody = 0x141418FFu, kInk = 0xE8E8EEFFu, kDim = 0x9696A2FFu;
    static const bool s_known = [] { g_line = overlay<Line>("drawLine"); g_poly = overlay<Poly>("drawPoly"); return true; }();
    (void)s_known;
    g_aspect = std::max(0.5f, ui::winAspect());
    const bool sign = s.kind != 2 && g_poly && g_line;  // words alone: no one way to go
    const float height = kFoot - kTop, top = bigMap() ? 0.0300f : kTop, room = kPad * 2.f + (sign ? kSign : 0.f);
    // A long name first gets smaller, then it is cut.
    std::string say = s.text;
    float size = kText;
    float wide = ui::textWidth(say, size) * g_aspect;
    if (wide > kWidest - room) { size = std::max(kText * 0.76f, size * (kWidest - room) / wide); say = ui::fitText(say, (kWidest - room) / g_aspect, size); wide = ui::textWidth(say, size) * g_aspect; }
    const float width = std::clamp(std::max(wide, s.distance[0] ? ui::textWidth(s.distance, kSmall) * g_aspect : 0.f) + room, kWide, kWidest);
    const float left = bigMap() ? (g_aspect - width) * 0.5f : kLeft;  // the bigger map has that corner: then at the top, in the middle
    ui::rect(left / g_aspect, top, width / g_aspect, height, kBody);
    if (sign) {
        g_ink = ui::accent() | 0xFFu;
        const ArrowPoint c{left + kPad * 0.55f + kSign * 0.5f, top + height * 0.5f};
        const float h = height * 1.12f;
        if (s.kind == 1) backSign(c, h, s.turnDirection);
        else if (s.kind == 3) ringSign(c, h, s.turnDirection);
        else if (s.kind == 5 || s.turnDirection == 0) aheadSign(c, h, s.turnDirection);
        else turnSign(c, h, s.turnDirection);
    }
    const float x = (left + kPad + (sign ? kSign : 0.f)) / g_aspect;
    if (!s.distance[0]) { ui::text(say, x, top + height * 0.5f, size, kInk, 0); return; }  // how far a highway goes on isn't always known
    ui::text(say, x, top + height * 0.34f, size, kInk, 0);
    ui::text(s.distance, x, top + height * 0.72f, kSmall, s.stage >= 1 ? ui::accent() | 0xFFu : kDim, 0);  // in the menu's colour once it's close
}

bool ask(const Ped& me, Instruction* next) {
    const Vector3 at = game::coords(me);
    if (!(std::fabs(at.x) < 1e5f && std::fabs(at.y) < 1e5f)) return false;
    return findInstruction({at.x, at.y, at.z}, ENTITY::GET_ENTITY_SPEED(me), GetTickCount64(), next);
}
void look(const Ped& me) {
    Instruction next;
    bool ok = false;
    NC_TRY { ok = ask(me, &next); } NC_EXCEPT(0) { g_faulted = true; }
    if (g_faulted) { util::log("route: a fault in the route's memory: no directions until the game restarts"); g_instruction = {}; return; }
    if (ok) g_instruction = next; else g_instruction = {};
}
}  // namespace

void install() {
    static bool s_done = false;
    if (s_done) return;
    s_done = true;
    ported_play::cardIs([] { return g_on && util::now() - g_drawnAt < 3.0; });  // up, or a moment ago: After Every Turn then keeps quiet
    int page = -1;
    for (int i = 0, n = ui::menuCount(); i < n && page < 0; ++i) if (ui::get(i).title == "Route") page = i;  // ported_drive.cpp makes it
    if (page < 0) { util::log("route: no page called Route: Directions is left out"); return; }
    ui::Menu& m = ui::get(page);
    m.toggle("Directions", &g_on, "A card over the map says the next turn, its street and how far it is.", [] { forget(); g_next = 0; });
    std::rotate(m.items.begin(), m.items.end() - 1, m.items.end());  // the first row
    util::log("route: installed");
}
void tick(double now) {
    static bool s_live = false;
    if (!g_on || g_faulted) { if (s_live) { forget(); s_live = false; } return; }
    g_base = base();
    const Ped me = game::me();
    if (!g_base || !me.valid() || !game::exists(me) || !yes(PED::IS_PED_SITTING_IN_ANY_VEHICLE(me)) || yes(ENTITY::IS_ENTITY_DEAD(me))) {
        if (s_live) { forget(); s_live = false; }
        return;
    }
    if (!(me == g_who)) { g_who = me; forget(); g_next = 0; }  // a load, or the other character
    s_live = true;
    if (now >= g_next || now < g_next - 1.0) { g_next = now + kRefreshSeconds; look(me); }
    if (!g_instruction.text[0] || !mayShow()) return;
    card(g_instruction);
    g_drawnAt = now;
    ++g_drawn;
}
void off() { g_on = false; forget(); }

}  // namespace nocat::ported_route
