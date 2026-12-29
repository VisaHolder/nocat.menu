// Kerosene - Noclip: fly your character, or the vehicle you're in, through walls, ground and everything else.
//
// Unlike the detached freecam this really moves you: the gameplay camera keeps following, your character (and
// vehicle) turn see-through, and when you switch it off you're released right where you are.
// Each frame the flown entity is frozen, has no collision, faces the camera and is placed at a position we keep
// ourselves (so the game can't pull it back). If something else moves it (a teleport, a bookmark), noclip
// carries on from there. You stay invincible until you land after switching it off, so a high exit can't kill you.
#include "kerosene.h"
#include "../ported/ported_better_math.inl"
namespace nocat::extrasn2 { bool flyingUfo(); void leaveUfo(); }

namespace nocat::gearhint { void bar(const std::string& title, const std::vector<std::pair<std::string, std::string>>& v); }
namespace noclip {
namespace {
bool g_want = false;          // the toggle / hotkey
bool g_on = false;            // the effect is applied to g_ent
Entity g_ent;                 // what we fly: the vehicle you're using, or you
Ped g_ped;                    // you, when g_ent is a vehicle (made see-through too)
Vector3 g_pos, g_last;        // where we want it / where we last put it
constexpr float kBase = 30.f;  // m/s
float g_speed = 1.0f;         // times that
int g_transp = 60;            // percent
bool g_loaded = false;
double g_nextAlpha = 0;
bool g_logged = false;
// After switching off: keep the last flown entities invincible until they land (or 8 s pass).
Entity g_landEnt;
Ped g_landPed;
double g_landUntil = 0;
const wchar_t* kStateFile = L"state.ini";

Vector3 g_vel{};              // how fast it goes now (m/s)
float g_under = 0.f;          // the game puts a body this much above the place it is given
double g_holdUntil = 0, g_groundSince = -1;  // switched off, still held: the ground is loading

// Where its middle belongs.
void put(const Vector3& p) { game::teleport(g_ent, game::vec(p.x, p.y, p.z - g_under)); }

void loadPrefs() {
    if (g_loaded) return;
    g_loaded = true;
    util::Ini ini;
    ini.load(util::dataDir() + L"settings.ini");
    g_speed = std::max(0.1f, std::min(10.f, ini.getf("noclip_speed", g_speed)));
    g_transp = std::max(0, std::min(100, ini.geti("noclip_transparency", g_transp)));
}
void savePrefs() {
    util::Ini ini;
    ini.load(util::dataDir() + L"settings.ini");
    ini.setf("noclip_speed", g_speed);
    ini.seti("noclip_transparency", g_transp);
    ini.save(util::dataDir() + L"settings.ini", nullptr);
}
void saveState(bool on) {
    util::Ini ini;
    ini.load(util::dataDir() + kStateFile);
    ini.seti("noclip_active", on ? 1 : 0);
    ini.save(util::dataDir() + kStateFile, "# nocat.menu runtime state (used to recover after a hot reload)\n");
}

float toRad(float v) { return game::rotIsDegrees() ? v * 0.01745329252f : v; }

void setAlpha(const Entity& e) {
    if (!game::exists(e)) return;
    if (g_transp <= 0) ENTITY::RESET_ENTITY_ALPHA(e);
    else ENTITY::SET_ENTITY_ALPHA(e, int(255.f * (1.f - float(g_transp) / 100.f) + 0.5f), FALSE);
}

// Undo everything noclip did to one entity. `ped`: it's your character.
void release(const Entity& e, bool ped) {
    if (!game::exists(e)) return;
    ENTITY::RESET_ENTITY_ALPHA(e);
    ENTITY::SET_ENTITY_COLLISION(e, TRUE, TRUE, FALSE);
    if (!ped || !player::state().freeze) ENTITY::FREEZE_ENTITY_POSITION(e, FALSE);
    ENTITY::SET_ENTITY_VELOCITY(e, game::vec(0, 0, 0));
}

void grab(const Entity& e, const Ped& pedInside) {
    g_ent = e;
    g_ped = pedInside;
    g_pos = g_last = game::coords(e);
    ENTITY::SET_ENTITY_COLLISION(e, FALSE, FALSE, FALSE);
    ENTITY::FREEZE_ENTITY_POSITION(e, TRUE);
    ENTITY::SET_ENTITY_INVINCIBLE(e, TRUE);
    g_vel = Vector3{};
    g_holdUntil = 0;
    g_under = 0.f;
    put(g_pos);  // it stands still now: how much higher than asked is it?
    const float up = game::coords(e).z - g_pos.z;
    if (up > 0.3f && up < 3.f) { g_under = up; put(g_pos); }
    setAlpha(e);
    if (pedInside.valid()) {
        ENTITY::SET_ENTITY_INVINCIBLE(pedInside, TRUE);
        setAlpha(pedInside);
    }
    g_nextAlpha = util::now() + 0.5;
}

// Switched off: held where you are until the ground there has loaded (the game says so, or the ground has answered for 0.6 s), 4 s at most.
bool groundReady(double now) {
    if (!game::exists(g_ent)) return true;
    if (!g_holdUntil) { g_holdUntil = now + 4.0; g_groundSince = -1; }
    ENTITY::FREEZE_ENTITY_POSITION(g_ent, TRUE);
    STREAMING::REQUEST_COLLISION_AT_COORD(g_pos);
    float z = 0.f;
    if (!game::groundZ(g_pos, &z)) g_groundSince = -1;
    else if (g_groundSince < 0) g_groundSince = now;
    return now >= g_holdUntil || (ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(g_ent) & 0xFF) || (g_groundSince >= 0 && now - g_groundSince >= 0.6);
}
// A floor between your feet and your head: onto it.
void leaveFloor() {
    if (!game::exists(g_ent)) return;
    const Vector3 at = game::coords(g_ent);
    float below = 1.f, above = 0.85f;
    if (g_ped.valid()) {
        Vector3 lo, hi;
        vehicles::bodyBounds(g_ent, lo, hi);
        below = vehicles::baseHeight(g_ent);
        above = std::max(0.3f, hi.z);
    }
    alignas(16) float found[4] = {}, normal[4] = {};
    if (!(MISC::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD(game::vec(at.x, at.y, at.z + above), reinterpret_cast<Any>(found), reinterpret_cast<Any>(normal)) & 0xFF) || !std::isfinite(found[0])) return;
    const float up = nocat::better::liftOut(at.z, below, above, found[0]);
    if (up <= 0.f) return;
    put(game::vec(at.x, at.y, at.z + up));
    util::log("noclip: lifted %.2f m out of the floor", up);
}

// Let go of the current entity; it keeps invincibility until it lands.
void letGo() {
    bool vehicle = g_ped.valid();
    release(g_ent, !vehicle);
    if (vehicle) ENTITY::RESET_ENTITY_ALPHA(g_ped);
    g_landEnt = g_ent;
    g_landPed = g_ped;
    g_landUntil = util::now() + 8.0;
    g_ent = Entity{};
    g_ped = Ped{};
}

void start() {
    if (nocat::extrasn2::flyingUfo()) nocat::extrasn2::leaveUfo();  // its helicopter is hidden: not one to fly about with
    Ped me = game::me();
    if (!me.valid()) return;
    loadPrefs();
    Vehicle v = game::vehicle();
    if (v.valid()) grab(v, me);
    else grab(me, Ped{});
    g_on = true;
    saveState(true);
}

void stop() {
    if (!g_on) return;
    leaveFloor();
    letGo();
    g_on = false;
    g_holdUntil = 0;
    saveState(false);
}

void endLanding(double now) {
    if (!g_landUntil) return;
    bool airborne = game::exists(g_landEnt) && ENTITY::IS_ENTITY_IN_AIR(g_landEnt);
    if (airborne && now < g_landUntil) return;
    // Back to normal damage. God Mode / Indestructible put theirs back on their next half-second tick.
    if (game::exists(g_landEnt) && !(g_landEnt == game::me() && player::state().god)) ENTITY::SET_ENTITY_INVINCIBLE(g_landEnt, FALSE);
    if (game::exists(g_landPed) && !player::state().god) ENTITY::SET_ENTITY_INVINCIBLE(g_landPed, FALSE);
    g_landEnt = Entity{};
    g_landPed = Ped{};
    g_landUntil = 0;
}

void fly(double now, float dt) {
    // Something else moved it (a teleport, a bookmark, a script): carry on from there.
    Vector3 at = game::coords(g_ent);
    if (game::dist(at, g_last) > 3.0f) { g_pos = at; g_vel = Vector3{}; }

    Vector3 gr = CAM::GET_GAMEPLAY_CAM_ROT(2);
    const float yaw = toRad(gr.z), pitch = toRad(gr.x);
    float fwd = 0, side = 0, up = 0;
    // The menu doesn't use these keys or the sticks, so you can fly with it open (not while typing in it).
    if (!ui::textInputActive()) {
        fwd += (ui::keyDown('W') ? 1.f : 0.f) - (ui::keyDown('S') ? 1.f : 0.f);
        side += (ui::keyDown('D') ? 1.f : 0.f) - (ui::keyDown('A') ? 1.f : 0.f);
        up += ((ui::keyDown(VK_SPACE) || ui::keyDown('E')) ? 1.f : 0.f) - ((ui::keyDown(VK_CONTROL) || ui::keyDown('Q')) ? 1.f : 0.f);
    }
    util::Pad pad{};
    if (util::padState(&pad)) {
        nocat::better::roundStick(pad.lx, pad.ly, &side, &fwd);
        up += float(pad.rightTrigger) / 255.f - float(pad.leftTrigger) / 255.f;
    }
    fwd = std::max(-1.f, std::min(1.f, fwd));
    side = std::max(-1.f, std::min(1.f, side));
    up = std::max(-1.f, std::min(1.f, up));
    const bool menu = ui::isOpen(), fast = ui::keyDown(VK_SHIFT) || (!menu && (pad.buttons & 0x0200)), slow = ui::keyDown(VK_MENU) || (!menu && (pad.buttons & 0x0100));  // RB, LB
    const float mult = (fast ? 4.f : 1.f) * (slow ? 0.25f : 1.f);
    const float v = kBase * g_speed * mult;
    dt = std::clamp(dt, 0.f, 0.1f);
    // Forward follows where the camera looks (pitch included), strafing stays level.
    const Vector3 f = game::vec(-std::sin(yaw) * std::cos(pitch), std::cos(yaw) * std::cos(pitch), std::sin(pitch));
    const Vector3 r = game::vec(std::cos(yaw), std::sin(yaw), 0.f);
    g_pos.x += nocat::better::glide(&g_vel.x, (f.x * fwd + r.x * side) * v, 10.f, dt);  // a short start and stop instead of a jerk
    g_pos.y += nocat::better::glide(&g_vel.y, (f.y * fwd + r.y * side) * v, 10.f, dt);
    g_pos.z += nocat::better::glide(&g_vel.z, (f.z * fwd + up) * v, 10.f, dt);

    ENTITY::FREEZE_ENTITY_POSITION(g_ent, TRUE);
    ENTITY::SET_ENTITY_COLLISION(g_ent, FALSE, FALSE, FALSE);
    // SET_ENTITY_COORDS, as the freecam's no-clip fallback (tested in game); _NO_OFFSET didn't move you.
    put(g_pos);
    ENTITY::SET_ENTITY_HEADING(g_ent, yaw);
    g_last = game::coords(g_ent);  // where the game says it is now, so a pivot offset isn't taken for a teleport
    if (!g_logged && (fwd != 0 || side != 0 || up != 0)) {  // once per session: does moving work?
        g_logged = true;
        util::log("noclip: moving: wanted %.1f %.1f %.1f, now at %.1f %.1f %.1f (was %.1f %.1f %.1f)", g_pos.x, g_pos.y,
                  g_pos.z, g_last.x, g_last.y, g_last.z, at.x, at.y, at.z);
    }
    if (now >= g_nextAlpha) {  // game scripts can reset these; cheap to put back twice a second
        g_nextAlpha = now + 0.5;
        setAlpha(g_ent);
        ENTITY::SET_ENTITY_INVINCIBLE(g_ent, TRUE);
        if (g_ped.valid()) {
            setAlpha(g_ped);
            ENTITY::SET_ENTITY_INVINCIBLE(g_ped, TRUE);
        }
    }
}
}  // namespace

bool active() { return g_on; }

void setActive(bool on) {
    if (on && freecam::active()) {
        g_want = false;
        return util::notify("Turn the freecam off first");
    }
    g_want = on;
}

void off() {
    g_want = false;
    stop();
}

void toggleRow(ui::Menu& m) {
    loadPrefs();
    m.toggle("Noclip", &g_want,
             "Fly through anything, on foot or in a vehicle. The buttons are at the bottom of the screen while you fly. Turn it off to stand where you are.",
             [] { setActive(g_want); })
        .noSave()  // never switched on by itself at a game start (Remember Options)
        .real("Noclip Speed", &g_speed, 0.1f, 10.0f, 0.1f, "%.1fx", "1.0x is 30 metres a second. Four times that with Shift or RB, a quarter with Alt or LB.", [] { savePrefs(); })
        .integer("Noclip Transparency", &g_transp, 0, 100, 10, "%d%%", "How see-through you and your vehicle are while flying. 0: solid.", [] {
            savePrefs();
            if (g_on) g_nextAlpha = 0;
        });
    settingsm::hotkeyRow(m, ui::Hotkey::Noclip, "Noclip Hotkey");
}

void tick(double now, float dt) {
    if (ui::hotkeyPressed(ui::Hotkey::Noclip)) {
        setActive(!g_want);
        if (!freecam::active()) util::notify(g_want ? "Noclip on" : "Noclip off");
    }
    if (g_want && freecam::active()) {  // the freecam (or Ghost Observer) took over
        g_want = false;
        util::notify("Noclip off: the freecam is on");
    }
    {  // B on a controller: out, with the menu closed
        static bool s_was = true;
        util::Pad p{};
        const bool b = g_on && g_want && !ui::isOpen() && util::padState(&p) && (p.buttons & 0x2000);
        if (b && !s_was) { g_want = false; util::notify("Noclip off"); }
        s_was = !g_on || ui::isOpen() || b;
    }
    endLanding(now);
    if (g_want && !g_on) start();
    if (g_want) g_holdUntil = 0;
    if (!g_want && g_on) {
        const Ped you = game::me();
        const Vehicle in = game::vehicle();
        if (!you.valid() || (ENTITY::IS_ENTITY_DEAD(you) & 0xFF) || (in.valid() ? Entity(in) : Entity(you)) != g_ent || groundReady(now)) stop();
        return;
    }
    if (!g_on) return;

    Ped me = game::me();
    if (!me.valid()) return;
    if (ENTITY::IS_ENTITY_DEAD(me)) return off();
    // You got into or out of a vehicle (spawned inside one, switched character): fly the new one.
    Vehicle v = game::vehicle();
    Entity want = v.valid() ? v : me;
    if (want != g_ent || !game::exists(g_ent)) {
        letGo();
        if (v.valid()) grab(v, me);
        else grab(me, Ped{});
    }
    pads::block(VH_BLOCK_KEYBOARD | (ui::isOpen() ? VH_BLOCK_PAD_NAV : 0));  // WASD must not walk or drive
    pads::keepCameraPad(false);  // 0.12.0: nor the left stick and triggers; the right stick still turns the game's camera
    fly(now, dt);
}

void drawHud() {
    if (!g_on || !g_want || ui::hidden() || ui::isOpen()) return;
    util::Pad p{};
    const std::string title = util::fmt("Noclip %.1fx", g_speed);
    if (util::padState(&p) && ui::padHints()) {
        static const char* const k[3][5] = {{"LEFT STICK", "RT / LT", "RB", "LB", "B"}, {"LEFT STICK", "R2 / L2", "R1", "L1", "CIRCLE"}, {"LEFT STICK", "ZR / ZL", "R", "L", "A"}};
        const auto& n = k[std::max(0, std::min(2, util::padFamily()))];
        nocat::gearhint::bar(title, {{n[0], "Fly"}, {n[1], "Up, down"}, {std::string(n[2]) + " / " + n[3], "Speed"}, {n[4], "Exit"}});
    } else nocat::gearhint::bar(title, {{"W A S D", "Fly"}, {"SPACE / CTRL", "Up, down"}, {"SHIFT / ALT", "Speed"}, {ui::keyName(ui::hotkey(ui::Hotkey::Noclip)), "Exit"}});
}


void recoverAfterReload() {
    util::Ini ini;
    if (!ini.load(util::dataDir() + kStateFile) || ini.geti("noclip_active", 0) == 0) return;
    // Unloaded (hot reload or crash) while flying: give back collision, movement and full opacity.
    Ped me = game::me();
    Vehicle v = game::vehicle();
    if (v.valid()) {
        release(v, false);
        ENTITY::SET_ENTITY_INVINCIBLE(v, FALSE);
    }
    if (me.valid()) {
        release(me, true);
        if (!player::state().god) ENTITY::SET_ENTITY_INVINCIBLE(me, FALSE);
    }
    saveState(false);
    util::log("recovered after an unload during noclip");
}
}  // namespace noclip
