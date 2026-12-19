// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// The hidden Malibu Club of 2002: the place the game's own Vice City portal leads to. It's always in the world, 300 m up, but the game
// only shows it while its world state is "active". Where that comes from: portal-egg-notes.md; seen in game: pics-egg. No story flag is touched.
#include "kerosene.h"
#include <atomic>
#include <cmath>
namespace nocat::portalfx { bool oval(int which, const Vector3& at, const Vector3& right, const Vector3& up, float halfWide, float halfHigh); void hide(int which); void tick(double now); }
namespace nocat::malibu {
void enter();
void leave();
void door();
void tick(double now);
void off();
bool inside();

namespace {
constexpr uint32_t kWorld = 0x98F7E1AFu, kLook = 0x29F64A90u;
constexpr uint64_t kOwner = 0xA3D9B69F43D36D80ull, kAskFor = 0xE52EA7D1124F58AFull, kSet = 0xEB259A73699446F5ull, kRead = 0xD27A19DCD53DA5DBull,
                   kPlay = 0x4750A74C6472A2B3ull, kStop = 0x0A91EC79125A3413ull;
constexpr int kRing = 4;
std::atomic<bool> g_busy{false}, g_cancel{false};  // busy: the club is opening or closing; cancel: Turn Everything Off meanwhile
bool g_in = false, g_leaving = false;
Vector3 g_back{};
const Vector3 kSpot{1304.5f, 1605.8f, 299.6f}, kExit{1300.0f, 1605.8f, 300.0f};

void show(bool on) {
    const uint32_t owner = vh::invoke<uint32_t>(kOwner);
    vh::invoke<void>(kAskFor, int(owner), int(kWorld), TRUE);
    vh::invoke<void>(kSet, int(owner), int(kWorld), int(util::joaat(on ? "active" : "inactive")), on ? 2000 : 0, TRUE, FALSE, 0.f, 0);
    if (on) vh::invoke<void>(kPlay, kLook);
    else vh::invoke<void>(kStop, kLook);
}
bool ready() {
    for (uint64_t n : {kOwner, kAskFor, kSet, kRead, kPlay, kStop}) if (!game::nativeOk(n)) return false;
    return true;
}
bool free_(const Ped& me) {
    if (!game::exists(me) || (ENTITY::IS_ENTITY_DEAD(me) & 0xFF) || noclip::active() || freecam::active() || spooner::active() || teleport::busy() || g_busy) { util::notify("Not right now"); return false; }
    if (ENTITY::IS_ENTITY_IN_AIR(me) & 0xFF) { util::notify("Stand on something first"); return false; }
    if (!(PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE) & 0xFF)) return true;
    util::notify("Get out of the vehicle first");
    return false;
}
void goBack() {  // a job: where you came from, held until the ground there is loaded
    teleport::Request r;
    r.to = g_back;
    r.mode = teleport::Mode::Exact;
    r.remember = false;
    r.quiet = true;
    teleport::land(r);
}
void closeUp() {  // the club goes away again
    portalfx::hide(kRing);
    show(false);
    g_in = g_leaving = false;
    if (game::exists(game::me())) ENTITY::FREEZE_ENTITY_POSITION(game::me(), FALSE);
}
}  // namespace

bool inside() { return g_in; }
void enter() {
    if (g_in) return util::notify("You're in it. The portal takes you back");
    if (!ready()) return util::notify("The Malibu Club isn't available in this game build");
    const Ped me = game::me();
    if (!free_(me)) return;
    g_back = game::coords(me);
    g_busy = true;
    g_cancel = false;
    g_busy = jobs::post("Opening the Malibu Club", [me] {
        ENTITY::FREEZE_ENTITY_POSITION(me, TRUE);
        show(true);
        bool floor = false;
        const double start = util::now();
        while (!floor && !g_cancel && util::now() - start < 15.0 && game::exists(me)) {  // held in place until there's a floor: it's 300 m up
            game::teleport(me, kSpot);
            STREAMING::REQUEST_COLLISION_AT_COORD(kSpot);
            float z = 0.f;
            floor = util::now() - start > 2.0 && game::groundZ(game::vec(kSpot.x, kSpot.y, kSpot.z + 1.5f), &z) && z > 295.f;
            WAIT(0);
        }
        if (game::exists(me)) {
            if (floor && !g_cancel) {
                WAIT(1000);
                g_in = true;
                portalfx::oval(kRing, kExit, game::vec(0.f, 1.f, 0.f), game::vec(0.f, 0.f, 1.f), 1.35f, 1.45f);
                util::notify("The Malibu Club, 2002. The portal takes you back");
            } else {
                goBack();
                show(false);
                if (!g_cancel) util::notify("The Malibu Club didn't load. You're back where you were");
            }
            ENTITY::FREEZE_ENTITY_POSITION(me, FALSE);
        } else show(false);
        g_busy = false;
    });
}
void leave() {
    if (!g_in) return util::notify("You're not in the Malibu Club");
    teleport::Request r;
    r.to = g_back;
    r.mode = teleport::Mode::Exact;
    r.remember = false;
    r.quiet = true;
    ENTITY::FREEZE_ENTITY_POSITION(game::me(), TRUE);  // nothing to fall through on the way; let go again in closeUp()
    g_leaving = teleport::go(r);                        // the club is put away once you're out of it: tick()
    if (!g_leaving) ENTITY::FREEZE_ENTITY_POSITION(game::me(), FALSE);
}
void door() {  // the real place: Reactor 2's round hatch
    teleport::Request r;
    r.to = game::vec(-1587.6f, -3590.0f, 7.4f);
    r.mode = teleport::Mode::Exact;
    teleport::go(r);
}
void tick(double now) {
    if (!g_in) return;
    const Ped me = game::me();
    if (!game::exists(me)) return;
    portalfx::tick(now);
    const Vector3 c = game::coords(me);
    if (teleport::busy()) return;
    if (game::dist(c, kSpot) > 60.f) return closeUp();  // gone, however
    if (g_leaving) { g_leaving = false; ENTITY::FREEZE_ENTITY_POSITION(me, FALSE); }  // it put you back here: try again
    if (game::dist(c, kExit) < 1.3f || c.z < 293.f) leave();
}
void off() {
    g_cancel = true;
    if (!g_in) return;
    const Ped me = game::me();
    if (!game::exists(me) || game::dist(game::coords(me), kSpot) > 60.f) return closeUp();
    portalfx::hide(kRing);
    g_in = g_leaving = false;
    ENTITY::FREEZE_ENTITY_POSITION(me, TRUE);
    g_busy = true;
    g_busy = jobs::post("Leaving the Malibu Club", [me] {
        goBack();
        show(false);
        if (game::exists(me)) ENTITY::FREEZE_ENTITY_POSITION(me, FALSE);
        g_busy = false;
    });
    if (!g_busy) {  // no job could start
        game::teleport(me, g_back);
        closeUp();
    }
}
}  // namespace nocat::malibu
