// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// Creator & Freecam > Replay & Ghost; Vehicle > Convoy & Chase, Stunts & Portals; Settings > Presets & Tools.
// Our own recorder, race ghost, drivers, portals and presets. Everything a switch here makes or changes is remembered and put
// back or removed when it goes off, when you change character or car, or by off(). Arguments marked GUESS follow GTA V / RDR2
// and want a look in game.
#include "kerosene.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <set>
extern "C" int nocatAll(int kind, Entity* out, int cap);  // pools.cpp
namespace nocat::extrasm { bool byRoad(); }  // extras_more.cpp
namespace nocat::portalfx { bool show(int which, const Vector3& at, float heading, float size); void hide(int which); void tick(double now); void off(); }  // portalfx.cpp
namespace nocat::portalgun { bool* on(); bool* any(); void changed(); void clear(); void tick(double now); void off(); }  // portalgun.cpp
namespace nocat::malibu { void enter(); void leave(); void door(); void tick(double now); void off(); bool inside(); }  // malibu.cpp
namespace nocat::modes { int padChords(); }  // the buttons the running game mode uses with LB held
namespace nocat::extrasu {
int buildReplayMenu();
int buildRoadMenu();
int buildTrickMenu();
int buildPresetMenu();
void tick(double now);
void off();
bool check(const char* label, std::string* what);

namespace {
using game::vec;
constexpr float kPi = 3.14159265f, kTurn = 6.28318531f;
constexpr uint64_t kCreateCam = 0x15B993B9A8320786ull, kNode = 0x34DBCCABDC3002B3ull, kSize = 0x2FAB58182347222Aull,
                   kEscort = 0xA0CFDBFFF0591B48ull, kFollow = 0xF9D91C4903ABA560ull, kChase = 0xFC9C4CACC3F7571Cull,
                   kChaseGap = 0x5341B1229C649BD0ull, kAbility = 0xFBD03A3C4E6A0057ull, kAggression = 0x35EFB1C358CE09F7ull,
                   kSirenLook = 0x313396396BBC68B5ull, kWander = 0x62CC82FFB7FEBD6Aull, kTrain = 0x3E120E8B03F73707ull,
                   kHitAny = 0x38B06F0020E78AE1ull;
bool yes(BOOL b) { return (b & 0xFF) != 0; }  // some of the game's answers fill only the low byte
bool need(uint64_t native, const char* what) {
    if (game::nativeOk(native)) return true;
    util::notify("%s isn't available in this game build", what);
    return false;
}
float flat(float x, float y) { return std::sqrt(x * x + y * y); }
float flatDist(const Vector3& a, const Vector3& b) { return flat(a.x - b.x, a.y - b.y); }
Vector3 velocity(const Entity& e) { return vh::invoke<Vector3>(0x95BE623A0D24F67Eull, e, FALSE); }  // GET_ENTITY_SPEED_VECTOR, in the world
bool alive(const Entity& e) { return game::exists(e) && !yes(ENTITY::IS_ENTITY_DEAD(e)); }
bool otherMode() { return noclip::active() || freecam::active() || spooner::active() || teleport::busy(); }  // something else moves you
float unit() { return game::rotIsDegrees() ? kPi / 180.f : 1.f; }  // what one of the game's rotation units is in radians
Vector3 ahead(float h) { return vec(-std::sin(h), std::cos(h), 0.f); }
float headingTo(const Vector3& from, const Vector3& to) { return std::atan2(-(to.x - from.x), to.y - from.y); }
std::string clock(double s) { return util::fmt("%d:%04.1f", int(s) / 60, std::fmod(s, 60.0)); }
Vehicle driven() { return game::driverSeat() ? game::vehicle() : Vehicle{}; }

// ---- drawn by the menu: lines of a panel, and one big line that goes by itself ----
bool hidden() { return ui::hidden() || ui::isOpen(); }
void panel(const std::vector<std::string>& lines, float y, uint32_t first = 0xFFFFFFFF) {
    if (hidden() || lines.empty()) return;
    float w = 0.f;
    for (const std::string& s : lines) w = std::max(w, ui::textWidth(s, 0.0150f));
    w += ui::PX(28);
    const float row = ui::PY(22);
    ui::rect(0.5f - w * 0.5f, y, w, row * float(lines.size()) + ui::PY(8), 0x0A0713C8);
    ui::rect(0.5f - w * 0.5f, y, w, ui::PY(2), ui::accent());
    for (size_t i = 0; i < lines.size(); ++i) ui::text(lines[i], 0.5f, y + row * (float(i) + 0.5f) + ui::PY(5), 0.0150f, i ? 0xE9E4F5FF : first, 1);
}
std::string g_bigText;
double g_bigUntil = 0;
void big(const std::string& s) { g_bigText = s; g_bigUntil = util::now() + 3.0; }
void bigTick(double now) {
    if (g_bigText.empty()) return;
    if (now >= g_bigUntil) { g_bigText.clear(); return; }
    if (hidden()) return;
    ui::text(g_bigText, 0.5f + ui::PX(2), 0.22f + ui::PY(2), 0.032f, 0x000000B0, 1);
    ui::text(g_bigText, 0.5f, 0.22f, 0.032f, 0xFFFFFFFF, 1);
}
void line(float x1, float y1, float x2, float y2, float width, uint32_t rgba) {
    using Line = void (*)(float, float, float, float, float, uint32_t);
    static const Line fn = [] {  // ViceHook 0.11 and later; without it, dots
        HMODULE m = GetModuleHandleW(L"ViceHook.dll");
        return m ? reinterpret_cast<Line>(reinterpret_cast<void*>(GetProcAddress(m, "drawLine"))) : nullptr;
    }();
    if (fn) { fn(x1, y1, x2, y2, width, rgba); ui::noteDrew(); }
    else ui::rect(x1 - ui::PX(2), y1 - ui::PY(2), ui::PX(4), ui::PY(4), rgba);
}

// ---- what is kept between games: best results, start lines, presets, in the menu's own folder ----
std::wstring file(const std::wstring& name) { return util::dataDir() + name; }
util::Ini g_bests;
void keepBest(const char* key, float v) {
    g_bests.setf(key, v);
    g_bests.saveSoon(file(L"stunts.ini"), "# nocat.menu best stunts and chases\n");
}

// ---- who is never touched ----
constexpr uint32_t kJason = 0x072B3FF4u, kLucia = 0xD058819Fu;  // joaat("player_jason"), joaat("player_lucia")
bool friendly(const Ped& p) {
    if (!game::exists(p)) return false;
    if (p == game::me() || p == game::basePed() || yes(PED::IS_PED_A_PLAYER(p)) || bodyguards::isBodyguard(p)) return true;
    const Entity pc = PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX(p);
    if (!pc.valid()) return false;
    const uint32_t who = uint32_t(PERSCHAR::VI_GET_PERSCHAR_CHARACTER_HASH(pc));
    return who == kJason || who == kLucia;
}
bool storys(const Entity& e) { return !game::spawnedByKerosene(e) && uint32_t(ENTITY::GET_ENTITY_POPULATION_TYPE(e)) == 7u; }  // a mission's
bool train(const Vehicle& v) {
    const uint64_t key = game::modelOf(v);
    return key && game::nativeOk(kTrain) && (vh::invoke<uint64_t>(kTrain, key) & 0xFF) != 0;
}
// Vehicles near you, nearest first, never the one you're in. A pool walk: callers ask four times a second at most.
std::vector<Vehicle> carsNear(float radius, size_t most) {
    static Entity all[1024];
    std::vector<std::pair<float, Vehicle>> found;
    const Vehicle mine = game::vehicle();
    const Vector3 here = game::coords(game::me());
    const int n = std::clamp(nocatAll(1, all, 1024), 0, 1024);
    for (int i = 0; i < n; ++i) {
        if (all[i] == mine || !game::exists(all[i])) continue;
        const float d = game::dist(game::coords(all[i]), here);
        if (d <= radius) found.push_back({d, all[i]});
    }
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<Vehicle> out;
    for (const auto& f : found) {
        if (out.size() >= most) break;
        if (!train(f.second)) out.push_back(f.second);
    }
    return out;
}

// ==== Replay & Ghost ====
// ---- the recorder: where you (or the car you drive) were, 40 times a second, for the last half minute ----
struct Shot { double t; Vector3 at, rot, vel; };
constexpr double kStep = 1.0 / 40, kKeep = 30.0;
bool g_record = false;
std::vector<Shot> g_tape;  // oldest first; trimmed in blocks, so it isn't moved every time
Entity g_tapeOf;
Shot look(const Entity& e, double t) { return {t, game::coords(e), ENTITY::GET_ENTITY_ROTATION(e, 2), velocity(e)}; }
Entity recorded() {  // what's recorded now: the car you drive, you on foot, nothing as a passenger
    const Ped me = game::me();
    if (!alive(me)) return Entity{};
    if (!yes(PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE))) return me;
    return driven();
}
Vector3 mixRot(const Vector3& a, const Vector3& b, float k) {
    const float round = game::rotIsDegrees() ? 360.f : kTurn;
    const float d[3] = {std::remainder(b.x - a.x, round), std::remainder(b.y - a.y, round), std::remainder(b.z - a.z, round)};
    for (float x : d) if (std::fabs(x) > round / 5.f) return k < 0.5f ? a : b;  // nose straight up: the angles jump, so no mixing
    return vec(a.x + d[0] * k, a.y + d[1] * k, a.z + d[2] * k);
}
Shot between(const Shot& a, const Shot& b, double t) {
    const float k = b.t > a.t ? float(std::clamp((t - a.t) / (b.t - a.t), 0.0, 1.0)) : 1.f;
    const auto mix = [k](const Vector3& p, const Vector3& q) { return vec(p.x + (q.x - p.x) * k, p.y + (q.y - p.y) * k, p.z + (q.z - p.z) * k); };
    return {t, mix(a.at, b.at), mixRot(a.rot, b.rot, k), mix(a.vel, b.vel)};
}
Shot shotAt(const std::vector<Shot>& tape, double t) {  // never called on an empty one
    const auto it = std::lower_bound(tape.begin(), tape.end(), t, [](const Shot& s, double x) { return s.t < x; });
    if (it == tape.begin()) return tape.front();
    if (it == tape.end()) return tape.back();
    return between(*(it - 1), *it, t);
}
void recordTick(double now) {
    const Entity e = otherMode() ? Entity{} : recorded();
    if (!(e == g_tapeOf)) { g_tape.clear(); g_tapeOf = e; }
    if (!e.valid() || (!g_tape.empty() && now - g_tape.back().t < kStep)) return;
    const Shot s = look(e, now);
    // A teleport, or a pause in the game: what came before doesn't lead here.
    if (!g_tape.empty() && (game::dist(s.at, g_tape.back().at) > 25.f || now - g_tape.back().t > 0.5)) g_tape.clear();
    g_tape.push_back(s);
    if (now - g_tape.front().t > kKeep + 5.0)
        g_tape.erase(g_tape.begin(), std::lower_bound(g_tape.begin(), g_tape.end(), now - kKeep, [](const Shot& x, double t) { return x.t < t; }));
}

// ---- moving you along the tape, the way Noclip does: frozen and without collision ----
enum class Play { None, Rewind, Replay };
Play g_play = Play::None;
Entity g_playOf;
Ped g_playMe;
double g_cursor = 0, g_playFrom = 0, g_playTo = 0, g_playLast = 0, g_playBegan = 0;
Shot g_after{};  // where a replay puts you back
void pose(const Entity& e, const Shot& s) {
    ENTITY::FREEZE_ENTITY_POSITION(e, TRUE);
    ENTITY::SET_ENTITY_COLLISION(e, FALSE, FALSE, FALSE);
    game::teleport(e, s.at);
    ENTITY::SET_ENTITY_ROTATION(e, s.rot, 2, TRUE);
}
void markPlaying(bool on) {  // for a hot reload in the middle of it: the next start lets you go (recover)
    util::Ini ini;
    ini.load(file(L"state.ini"));
    ini.seti("replay_active", on ? 1 : 0);
    ini.saveSoon(file(L"state.ini"), "# nocat.menu runtime state (used to recover after a hot reload)\n");
}
void release(const Entity& e, const Ped& me) {
    if (game::exists(e)) {
        ENTITY::SET_ENTITY_COLLISION(e, TRUE, TRUE, FALSE);
        if (!(e == me && player::state().freeze)) ENTITY::FREEZE_ENTITY_POSITION(e, FALSE);
        if (!(e == me)) ENTITY::SET_ENTITY_INVINCIBLE(e, FALSE);  // Indestructible puts its own back by itself
    }
    if (game::exists(me) && !player::state().god) ENTITY::SET_ENTITY_INVINCIBLE(me, FALSE);
}
void playBegin(Play how, double from, double to) {
    g_play = how;
    g_playOf = g_tapeOf;
    g_playMe = game::me();
    g_playFrom = from;
    g_playTo = to;
    g_playLast = g_playBegan = util::now();
    if (game::isPed(g_playOf) && yes(PED::IS_PED_RAGDOLL(g_playOf))) TASK::CLEAR_PED_TASKS_IMMEDIATELY(g_playOf, FALSE, FALSE);
    ENTITY::SET_ENTITY_INVINCIBLE(g_playOf, TRUE);
    ENTITY::SET_ENTITY_INVINCIBLE(g_playMe, TRUE);
    markPlaying(true);
}

// ---- the replay's camera ----
int g_cam = -1, g_angle = 0;
bool g_camOk = false;
Vector3 g_camAt{}, g_post{};
double g_postUntil = 0;
const char* const kAngles[] = {"Mix", "Behind", "Side", "Low in Front", "Fly Around", "Roadside"};
void camOpen() {
    g_cam = -1;
    g_camOk = false;
    g_postUntil = 0;
    if (!game::nativeOk(kCreateCam)) return;
    util::Ini ini;
    ini.load(file(L"settings.ini"));
    uint32_t h = uint32_t(strtoul(ini.get("freecam_cam_hash", "0").c_str(), nullptr, 0));  // the kind Freecam found works
    if (!h) h = util::joaat("DEFAULT_SCRIPTED_CAMERA");
    g_cam = CAM::CREATE_CAMERA(h, FALSE);
    if (g_cam < 0) return;
    g_camAt = CAM::GET_GAMEPLAY_CAM_COORD();
    CAM::SET_CAM_COORD(g_cam, g_camAt, FALSE);
    CAM::SET_CAM_ROT(g_cam, CAM::GET_GAMEPLAY_CAM_ROT(2), 2, FALSE);
    CAM::SET_CAM_FOV(g_cam, 50.f);
    CAM::SET_CAM_ACTIVE(g_cam, TRUE);
    CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
}
void camClose() {
    if (g_cam < 0) return;
    CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
    CAM::SET_CAM_ACTIVE(g_cam, FALSE);
    CAM::DESTROY_CAM(g_cam, FALSE);
    g_cam = -1;
}
void camTick(const Shot& s, double now, float dt) {
    if (g_cam < 0) return;
    const double run = now - g_playBegan;
    if (!g_camOk && run > 0.4) {
        g_camOk = yes(CAM::IS_CAM_RENDERING(g_cam)) || game::dist(CAM::GET_FINAL_RENDERED_CAM_COORD(), g_camAt) < 2.f;
        if (!g_camOk) return camClose();  // this kind doesn't show: you see it through the game's own camera
    }
    const int angle = g_angle ? g_angle : 1 + int(run / 3.5) % 5;
    const bool car = !(g_playOf == g_playMe);
    const float yaw = s.rot.z * unit(), room = car ? 1.f : 0.6f, spin = float(run) * 0.5f;
    const Vector3 f = ahead(yaw), r = vec(f.y, -f.x, 0.f), eye = vec(s.at.x, s.at.y, s.at.z + (car ? 0.5f : 0.4f));
    const auto from = [&](float side, float front, float up) {
        return vec(s.at.x + (r.x * side + f.x * front) * room, s.at.y + (r.y * side + f.y * front) * room, s.at.z + up);
    };
    Vector3 want = from(0.f, -7.5f, 2.4f);
    if (angle == 2) want = from(6.f, 0.5f, 1.1f);
    else if (angle == 3) want = from(1.2f, 6.f, 0.5f);
    else if (angle == 4) want = vec(s.at.x + std::cos(spin) * 8.f * room, s.at.y + std::sin(spin) * 8.f * room, s.at.z + 2.6f);
    else if (angle == 5) {  // stands by the road ahead and turns as you go past; a new place every few seconds
        if (now >= g_postUntil || game::dist(g_post, s.at) > 70.f) {
            const Shot next = shotAt(g_tape, std::min(g_cursor + 1.5, g_playTo));
            const Vector3 n = ahead(next.rot.z * unit());
            g_post = vec(next.at.x + n.y * 5.5f, next.at.y - n.x * 5.5f, next.at.z + 1.3f);
            g_postUntil = now + 4.0;
        }
        want = g_post;
    }
    engine::Vec3 hit;  // not through a wall
    if (engine::world::probe(toVec3(eye), toVec3(want), toHandle(g_playOf), &hit, nullptr) == engine::world::Probe::Hit)
        want = vec(eye.x + (hit.x - eye.x) * 0.85f, eye.y + (hit.y - eye.y) * 0.85f, eye.z + (hit.z - eye.z) * 0.85f);
    const float k = angle == 5 || game::dist(want, g_camAt) > 12.f ? 1.f : std::min(1.f, 10.f * dt);
    g_camAt = vec(g_camAt.x + (want.x - g_camAt.x) * k, g_camAt.y + (want.y - g_camAt.y) * k, g_camAt.z + (want.z - g_camAt.z) * k);
    const float dx = eye.x - g_camAt.x, dy = eye.y - g_camAt.y, dz = eye.z - g_camAt.z;
    CAM::SET_CAM_COORD(g_cam, g_camAt, FALSE);
    CAM::SET_CAM_ROT(g_cam, vec(std::atan2(dz, std::max(0.01f, flat(dx, dy))) / unit(), 0.f, std::atan2(-dx, dy) / unit()), 2, FALSE);
}

void playEnd() {
    if (g_play == Play::None) return;
    const Play how = g_play;
    g_play = Play::None;
    camClose();
    Shot s = g_after;
    if (how == Play::Rewind && !g_tape.empty()) {
        s = shotAt(g_tape, g_cursor);
        g_tape.erase(std::upper_bound(g_tape.begin(), g_tape.end(), g_cursor, [](double t, const Shot& x) { return t < x.t; }), g_tape.end());
    }
    if (game::exists(g_playOf)) {
        if (!teleport::busy()) pose(g_playOf, s);
        release(g_playOf, g_playMe);
        ENTITY::SET_ENTITY_VELOCITY(g_playOf, s.vel);
    } else {
        release(Entity{}, g_playMe);
    }
    // The tape goes on from now, as if the time in between hadn't been.
    const double shift = util::now() - (how == Play::Rewind ? g_cursor : g_playTo);
    for (Shot& x : g_tape) x.t += shift;
    markPlaying(false);
}
bool playReady(const char* what, double seconds) {
    if (g_play != Play::None) { playEnd(); return false; }
    if (otherMode()) { util::notify("Not while Noclip, Freecam or a teleport has you"); return false; }
    if (!g_record) {
        g_record = true;
        util::notify("Recording from now on. Press %s again in a moment", what);
        return false;
    }
    if (g_tape.size() < 2 || g_tape.back().t - g_tape.front().t < seconds || !(recorded() == g_tapeOf)) {
        util::notify("Nothing recorded yet: move first");
        return false;
    }
    return true;
}
int g_rewindBy = 5, g_rewindKey = 0, g_replayLen = 10, g_replaySpeed = 2;
bool g_rewindHeld = false;
const char* const kRewindKeys[] = {"None", "Z", "X", "N", "K", "Caps Lock", "LB + Down"};
const int kRewindVk[] = {0, 'Z', 'X', 'N', 'K', VK_CAPITAL, 0};
const char* const kSpeeds[] = {"Quarter", "Half", "Normal"};
const float kSpeedOf[] = {0.25f, 0.5f, 1.f};
bool rewindKeyDown() {
    if (!g_rewindKey || ui::isOpen() || ui::textInputActive() || ui::capturingKey()) return false;
    if (g_rewindKey == 6) return !(nocat::modes::padChords() & 2) && ui::padComboHeld(0x0100 | 0x0002);  // XInput's LB and d-pad down
    return ui::keyDown(kRewindVk[std::clamp(g_rewindKey, 0, 6)]);
}
void rewind(bool held) {
    if (!playReady("Rewind", 0.3)) return;
    g_cursor = g_tape.back().t;
    g_rewindHeld = held;
    playBegin(Play::Rewind, held ? g_tape.front().t : std::max(g_tape.front().t, g_cursor - g_rewindBy), g_cursor);
}
void replay() {
    if (!playReady("Replay", 1.0)) return;
    const double end = g_tape.back().t;
    g_after = look(g_tapeOf, end);
    g_cursor = std::max(g_tape.front().t, end - g_replayLen);
    playBegin(Play::Replay, g_cursor, end);
    camOpen();
}
void playTick(double now) {
    if (!game::exists(g_playOf) || !alive(g_playMe) || !(game::me() == g_playMe) || otherMode()) return playEnd();
    if (!(g_playOf == g_playMe) && !(game::vehicle() == g_playOf)) return playEnd();  // you're out of the car
    const double dt = std::clamp(now - g_playLast, 0.0, 0.1);
    g_playLast = now;
    if (g_play == Play::Rewind) {
        g_cursor = std::max(g_playFrom, g_cursor - dt * 2.0);
        if (g_rewindHeld ? !rewindKeyDown() : g_cursor <= g_playFrom) return playEnd();
        pose(g_playOf, shotAt(g_tape, g_cursor));
        panel({util::fmt("REWIND  -%.1f s", g_playTo - g_cursor)}, 0.04f);
        return;
    }
    g_cursor += dt * kSpeedOf[std::clamp(g_replaySpeed, 0, 2)];
    util::Pad pad;
    const bool skip = now - g_playBegan > 0.5 && !ui::isOpen() && (ui::keyPressed(VK_SPACE) || (util::padState(&pad) && (pad.buttons & 0x2000)));  // B
    if (g_cursor >= g_playTo || skip) return playEnd();
    pads::block(VH_BLOCK_KEYBOARD);  // the car you're shown in isn't to be driven
    pads::keepCameraPad(true);
    const Shot s = shotAt(g_tape, g_cursor);
    pose(g_playOf, s);
    camTick(s, now, float(dt));
    panel({util::fmt("REPLAY  %.1f s    Space or B ends it", g_playTo - g_cursor)}, 0.94f);
}
void recover() {  // unloaded in the middle of one: let go of you and the car
    util::Ini ini;
    if (!ini.load(file(L"state.ini")) || !ini.geti("replay_active", 0)) return;
    const Ped me = game::me();
    if (g_play != Play::None || !game::exists(me)) return;
    CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
    const Vehicle v = game::vehicle();
    if (game::exists(v)) release(v, me);
    release(me, me);
    markPlaying(false);
}

// ---- race the ghost of your best lap ----
struct Track { bool line = false; Vector3 at{}; float heading = 0; uint64_t model = 0; std::vector<Shot> best; };
constexpr int kTracks = 5;
constexpr double kLapMost = 600.0, kLapStep = 0.07;
Track g_track;
int g_trackNo = 0, g_loadedNo = -1, g_ghostSee = 55, g_ghostAsk = 0;
bool g_race = false, g_lapping = false, g_ghostMaking = false, g_ghostShown = false;
double g_lap = 0, g_raceLast = 0, g_ghostNext = 0, g_ghostAlpha = 0, g_armed = -100;
Vehicle g_ghost, g_raceCar;
uint64_t g_ghostModel = 0;
Vector3 g_racePrev{};
size_t g_nearest = 0;
std::vector<Shot> g_run;
std::wstring trackFile() { return file(L"ghost_" + std::to_wstring(g_trackNo + 1) + L".txt"); }
void saveTrack() {
    std::string out = "# nocat.menu start line and best lap\n";
    out += util::fmt("line|%.3f|%.3f|%.3f|%.5f|%llu\n", g_track.at.x, g_track.at.y, g_track.at.z, g_track.heading, (unsigned long long)g_track.model);
    for (const Shot& s : g_track.best) out += util::fmt("%.3f|%.3f|%.3f|%.3f|%.4f|%.4f|%.4f\n", s.t, s.at.x, s.at.y, s.at.z, s.rot.x, s.rot.y, s.rot.z);
    util::writeFileSoon(trackFile(), out);
}
void loadTrack() {
    g_trackNo = std::clamp(g_trackNo, 0, kTracks - 1);
    if (g_loadedNo == g_trackNo) return;
    g_loadedNo = g_trackNo;
    g_track = Track{};
    g_lapping = false;
    for (const std::string& l : util::readLines(trackFile())) {
        double t = 0;
        float a[6] = {};
        unsigned long long m = 0;
        if (sscanf(l.c_str(), "line|%f|%f|%f|%f|%llu", &a[0], &a[1], &a[2], &a[3], &m) == 5) {
            g_track.line = std::all_of(a, a + 4, [](float x) { return std::isfinite(x); });
            g_track.at = vec(a[0], a[1], a[2]);
            g_track.heading = a[3];
            g_track.model = m;
        } else if (sscanf(l.c_str(), "%lf|%f|%f|%f|%f|%f|%f", &t, &a[0], &a[1], &a[2], &a[3], &a[4], &a[5]) == 7) {
            const bool fine = std::isfinite(t) && t <= kLapMost + 1.0 && (g_track.best.empty() || t > g_track.best.back().t) &&
                              std::all_of(a, a + 6, [](float x) { return std::isfinite(x); });
            if (fine) g_track.best.push_back({t, vec(a[0], a[1], a[2]), vec(a[3], a[4], a[5]), vec(0, 0, 0)});
        }
    }
    if (!g_track.line || g_track.best.size() < 10) g_track.best.clear();
}
void ghostGone() {
    if (game::exists(g_ghost)) game::deleteEntity(g_ghost);
    g_ghost = Vehicle{};
    g_ghostModel = 0;
    g_ghostShown = false;
}
void ghostShow(bool on) {
    if (g_ghostShown == on || !game::exists(g_ghost)) return;
    ENTITY::SET_ENTITY_VISIBLE(g_ghost, on ? TRUE : FALSE);
    g_ghostShown = on;
    g_ghostAlpha = 0;
}
void ghostMake(double now) {
    if (g_ghostMaking || now < g_ghostNext || !g_track.model || g_track.best.empty()) return;
    if (game::exists(g_ghost) && g_ghostModel == g_track.model) return;
    ghostGone();
    g_ghostNext = now + 10.0;
    const uint64_t key = g_track.model;
    const int ask = ++g_ghostAsk;
    g_ghostMaking = jobs::post("Making the ghost car", [key, ask] {
        Vehicle v;
        const Vector3 c = game::coords(game::me());
        const bool ok = game::modelIsVehicle(key) && game::loadModel(key, 5000) && game::createVehicle(key, vec(c.x, c.y, c.z - 25.f), 0.f, &v) && game::exists(v);
        game::releaseModel(key);
        g_ghostMaking = false;
        if (!ok) return;
        ENTITY::FREEZE_ENTITY_POSITION(v, TRUE);
        ENTITY::SET_ENTITY_COLLISION(v, FALSE, FALSE, FALSE);
        ENTITY::SET_ENTITY_INVINCIBLE(v, TRUE);
        ENTITY::SET_ENTITY_VISIBLE(v, FALSE);
        if (!g_race || ask != g_ghostAsk) { game::deleteEntity(v); return; }
        g_ghost = v;
        g_ghostModel = key;
        g_ghostShown = false;
    });
}
void lapStart() {
    g_lapping = true;
    g_lap = 0;
    g_nearest = 0;
    g_run.clear();
}
void lapStop(const char* why) {
    if (g_lapping) big(why);
    g_lapping = false;
}
void lapDone() {
    const bool first = g_track.best.empty();
    const double was = first ? 0.0 : g_track.best.back().t;
    if (!first && g_lap >= was) return big(util::fmt("LAP  %s  (+%.2f)", clock(g_lap).c_str(), g_lap - was));
    if (g_run.empty() || g_lap > g_run.back().t) g_run.push_back(look(g_raceCar, g_lap));
    g_track.best = g_run;
    g_track.model = game::modelOf(g_raceCar);
    saveTrack();
    big(first ? "FIRST LAP  " + clock(g_lap) : util::fmt("BEST LAP  %s  (-%.2f)", clock(g_lap).c_str(), was - g_lap));
}
void raceOff() {
    g_lapping = false;
    g_run.clear();
    g_raceCar = Vehicle{};
    ++g_ghostAsk;
    ghostGone();
}
void raceTick(double now) {
    loadTrack();
    const float dt = float(std::clamp(now - g_raceLast, 0.0, 0.1));  // the pause menu doesn't count
    g_raceLast = now;
    if (!g_track.line) return;
    const Vehicle car = driven();
    if (!alive(car) || otherMode() || g_play != Play::None) {
        lapStop("LAP STOPPED");
        g_raceCar = Vehicle{};
        ghostShow(false);
        return;
    }
    const Vector3 c = game::coords(car);
    if (!(car == g_raceCar) || game::dist(c, g_racePrev) > 25.f) {  // another car, or a teleport
        lapStop("LAP STOPPED");
        g_raceCar = car;
        g_racePrev = c;
    }
    ghostMake(now);
    const Vector3 f = ahead(g_track.heading);
    const auto past = [&](const Vector3& p) { return (p.x - g_track.at.x) * f.x + (p.y - g_track.at.y) * f.y; };
    const float a = past(g_racePrev), b = past(c), side = (c.x - g_track.at.x) * f.y - (c.y - g_track.at.y) * f.x;
    const bool cross = a < 0.f && b >= 0.f && std::fabs(side) < 12.f && std::fabs(c.z - g_track.at.z) < 6.f;
    g_racePrev = c;
    if (g_lapping) {
        g_lap += dt;
        if (g_lap > kLapMost) lapStop("LAP STOPPED: OVER 10 MINUTES");
        else if (g_run.empty() || g_lap - g_run.back().t >= kLapStep) g_run.push_back(look(car, g_lap));
    }
    if (cross && (!g_lapping || g_lap > 8.0)) {
        if (g_lapping) lapDone();
        else big("GO");
        lapStart();
    }
    for (int i = -1; i <= 1; i += 2) {  // a post at each end of the line
        float x = 0, y = 0, x2 = 0, y2 = 0;
        const Vector3 p = vec(g_track.at.x + f.y * 7.f * float(i), g_track.at.y - f.x * 7.f * float(i), g_track.at.z - 0.6f);
        if (!hidden() && flatDist(c, p) < 150.f && game::worldToScreen(p, &x, &y) && game::worldToScreen(vec(p.x, p.y, p.z + 3.f), &x2, &y2))
            line(x, y, x2, y2, 3.f, ui::accent());
    }
    std::vector<std::string> l = {g_lapping ? "LAP  " + clock(g_lap) : std::string("Drive over the start line")};
    uint32_t colour = 0xFFFFFFFF;
    if (!g_track.best.empty()) {
        std::string second = "BEST  " + clock(g_track.best.back().t);
        if (g_lapping) {  // how far ahead or behind, at the place of the best lap nearest to you
            const size_t to = std::min(g_track.best.size(), g_nearest + 60);
            size_t found = g_nearest;
            float least = 40.f;
            for (size_t i = g_nearest; i < to; ++i)
                if (const float d = game::dist(g_track.best[i].at, c); d < least) { least = d; found = i; }
            g_nearest = found;
            const double gap = g_lap - g_track.best[found].t;
            second += util::fmt("    %+.1f s", gap);
            colour = gap <= 0 ? 0x7CF29CFF : 0xFF8A7AFF;
        }
        l.push_back(second);
    }
    panel(l, 0.03f, colour);
    if (!game::exists(g_ghost)) return;
    const bool show = g_lapping && !g_track.best.empty() && g_lap < g_track.best.back().t;
    if (show) {
        const Shot s = shotAt(g_track.best, g_lap);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g_ghost, s.at, FALSE, FALSE, FALSE, -1.0f);
        ENTITY::SET_ENTITY_ROTATION(g_ghost, s.rot, 2, TRUE);
    }
    ghostShow(show);
    if (show && now >= g_ghostAlpha) {
        g_ghostAlpha = now + 0.5;
        ENTITY::SET_ENTITY_ALPHA(g_ghost, 255 - g_ghostSee * 255 / 100, FALSE);
    }
}
void setLine() {
    loadTrack();
    const Vehicle car = driven();
    if (!alive(car)) return util::notify("Drive to where the lap starts first");
    if (!g_track.best.empty() && util::now() - g_armed > 5.0) {
        g_armed = util::now();
        return util::notify("Track %d has a best lap. Press again to start over with a new line", g_trackNo + 1);
    }
    g_armed = -100;
    g_track = Track{};
    g_track.line = true;
    g_track.at = game::coords(car);
    g_track.heading = game::heading(car);
    saveTrack();
    ++g_ghostAsk;
    ghostGone();
    g_race = true;
    g_racePrev = g_track.at;
    g_raceCar = car;
    g_raceLast = util::now();
    lapStart();
    big("GO");
}

// ---- ramps: a box from the game's own list, tilted and sunk so its top starts at the road ----
std::vector<Object> g_ramps;
int g_rampTilt = 16, g_rampAsk = 0;
void ramp() {
    const Entity e = game::mover();
    if (!alive(e) || !need(kSize, "Ramp Ahead")) return;
    const float go = std::min(90.f, 25.f + ENTITY::GET_ENTITY_SPEED(e) * 1.5f), tilt = float(g_rampTilt) * kPi / 180.f;
    const Vector3 v = velocity(e);
    const float h = flat(v.x, v.y) > 5.f ? std::atan2(-v.x, v.y) : game::heading(e);
    const Vector3 c = game::coords(e), f = ahead(h), spot = vec(c.x + f.x * go, c.y + f.y * go, c.z + 4.f);
    engine::Vec3 ground;
    if (engine::world::probe(toVec3(spot), engine::Vec3{spot.x, spot.y, spot.z - 25.f}, toHandle(e), &ground, nullptr) != engine::world::Probe::Hit)
        return util::notify("No ground there for a ramp");
    const int ask = g_rampAsk;
    jobs::post("Putting up a ramp", [=] {
        for (const char* name : {"prop_am_con_container_02a", "prop_am_platform_01a"}) {  // from objects.txt
            const uint64_t key = util::modelKey(name);
            if (!game::loadModel(key, 4000)) continue;
            alignas(16) float mn[8] = {}, mx[8] = {};
            vh::invoke<void>(kSize, key, reinterpret_cast<Any>(mn), reinterpret_cast<Any>(mx));
            const float w = mx[0] - mn[0], l = mx[1] - mn[1];
            Object o;
            const bool usable = std::isfinite(w) && std::isfinite(l) && std::isfinite(mx[2]) && std::max(w, l) > 3.f && std::max(w, l) < 40.f && std::min(w, l) > 1.5f;
            const bool ok = usable && game::createObject(key, vec(ground.x, ground.y, ground.z), &o) && game::exists(o);
            game::releaseModel(key);
            if (!ok) continue;
            // Seen from the side: the edge you drive onto is nearEnd along the box and top above its middle.
            const bool longY = l >= w;
            const float nearEnd = longY ? mn[1] : mn[0], top = mx[2], s = std::sin(tilt), k = std::cos(tilt);
            const float along = nearEnd * k - top * s, up = nearEnd * s + top * k;
            ENTITY::FREEZE_ENTITY_POSITION(o, TRUE);
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(o, vec(ground.x - f.x * along, ground.y - f.y * along, ground.z - up - 0.05f), FALSE, FALSE, FALSE, -1.0f);
            ENTITY::SET_ENTITY_ROTATION(o, longY ? vec(tilt / unit(), 0.f, h / unit()) : vec(0.f, -tilt / unit(), (h + kPi / 2) / unit()), 2, TRUE);
            if (ask != g_rampAsk) { game::deleteEntity(o); return; }  // taken away meanwhile
            g_ramps.push_back(o);
            if (g_ramps.size() > 10) {
                if (game::exists(g_ramps.front())) game::deleteEntity(g_ramps.front());
                g_ramps.erase(g_ramps.begin());
            }
            return;
        }
        util::notify("The game wouldn't make a ramp");
    });
}
void rampsGone() {
    ++g_rampAsk;
    for (Object& o : g_ramps) if (game::exists(o)) game::deleteEntity(o);
    g_ramps.clear();
}

// ==== Convoy & Chase ====
struct Crew { Vehicle v; Ped driver, gunner; Entity after; int how = -1; double tasked = 0, still = 0, apart = 0, shot = 0; bool parked = false; };
std::vector<Crew> g_convoy, g_cops;
int g_convoyAsk = 0, g_copAsk = 0;
void crewGone(Crew& c) {
    for (Ped* p : {&c.driver, &c.gunner}) if (game::exists(*p) && !friendly(*p)) game::deleteEntity(*p);
    if (!game::exists(c.v) || c.v == game::vehicle()) return;
    for (int s = -1; s < 6; ++s) if (friendly(VEHICLE::GET_PED_IN_VEHICLE_SEAT(c.v, s))) return;  // Jason, Lucia or a bodyguard sits in it
    game::deleteEntity(c.v);
}
void crewsGone(std::vector<Crew>& l) {
    for (Crew& c : l) crewGone(c);
    l.clear();
}
bool ourCar(const Vehicle& v) {
    if (v == g_ghost) return true;
    for (const auto* l : {&g_convoy, &g_cops}) for (const Crew& c : *l) if (c.v == v) return true;
    return false;
}
// A place on a road about that far behind you, facing you. Either fiber.
bool roadBehind(float back, Vector3* out, float* heading) {
    if (!game::nativeOk(kNode)) return false;
    const Entity e = game::mover();
    alignas(16) float pos[8] = {}, h[4] = {};
    const Vector3 want = game::offset(e, 0.f, -back, 0.f), c = game::coords(e);
    if (!yes(PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING(want, reinterpret_cast<Any>(pos), reinterpret_cast<Any>(h), 1, 3.0f, FALSE))) return false;
    const Vector3 n = vec(pos[0], pos[1], pos[2]);
    if (!std::isfinite(n.x) || !std::isfinite(n.y) || !std::isfinite(n.z) || game::dist(n, want) > 30.f || game::dist(n, c) < 12.f) return false;
    for (const Vehicle& v : carsNear(160.f, 64)) if (game::dist(game::coords(v), n) < 6.f) return false;  // taken
    *out = vec(n.x, n.y, n.z + 0.6f);
    *heading = headingTo(n, c);
    return true;
}
void place(int i, float first, Vector3* out, float* heading) {
    for (int t = 0; t < 4; ++t) if (roadBehind(first + 11.f * float(i + t * 3), out, heading)) return;
    const Entity e = game::mover();
    *out = game::offset(e, 0.f, -(12.f + 9.f * float(i)), 1.f);
    *heading = game::heading(e);
}
// Someone of ours in a seat; nobody if the game won't make one. Worker fiber.
Ped seat(const Vehicle& v, int where, bool yours) {
    uint64_t key = 0;
    for (const char* n : {"s_m_x_aa_privatesecurityhighend_00", "s_f_x_aa_privatesecurityhighend_00", "s_m_x_aa_securityguard_00"}) {
        const uint64_t k = util::modelKey(n);
        if (game::modelIsPed(k) && game::loadModel(k, 4000)) { key = k; break; }
    }
    if (!key || !game::exists(v)) return Ped{};
    const Vector3 c = game::coords(v);
    Ped p;
    const bool ok = game::createPed(key, vec(c.x, c.y, c.z + 2.f), 0.f, &p) && game::exists(p);
    game::releaseModel(key);
    if (!ok) return Ped{};
    const engine::Handle h = toHandle(p);
    engine::entity::keep(h);
    engine::ped::ignoreEvents(h);
    engine::ped::stripLaw(h);
    if (yours) {
        const uint32_t side = engine::ped::side(toHandle(game::me()));
        engine::ped::setSide(h, side);
        engine::ped::setHomeSide(h, side);
        engine::entity::shieldFrom(h, side);
    }
    if (game::nativeOk(kAbility)) PED::SET_DRIVER_ABILITY(p, 1.f);
    PED::SET_PED_INTO_VEHICLE(p, v, where);
    return p;
}
constexpr uint32_t kFast = 786468, kCalm = 786603;  // Auto Drive's driving styles (GTA V's bits): round the traffic; by the rules
void follow(const Ped& driver, const Vehicle& v, const Entity& who, float speed, int gap) {
    // GUESS: (driver, car, who, speed, style, metres behind, ?), GTA V's order.
    TASK::TASK_VEHICLE_FOLLOW(driver, v, who, speed, kFast, gap, FALSE);
}

// ---- Convoy ----
const char* const kConvoyNames[] = {"Same as Yours", "Granger 3600LX", "Baller ST-D", "Kamacho", "Police Riot"};
const char* const kConvoyModels[] = {"", "granger3600lx", "baller8", "kamacho", "riot"};
int g_convoyCars = 3, g_convoyKind = 1, g_convoyShape = 0;
bool g_convoyArmed = true;
double g_convoyNext = 0, g_foeNext = 0;
Ped g_foe;
void arm(const Ped& p) {
    using F = engine::combat::Flag;
    const engine::Handle h = toHandle(p);
    engine::ped::giveWeaponSet(h, 2);
    engine::ped::setAim(h, 60, 200);
    engine::combat::Style s;
    s.on = {F::AlwaysFight, F::DisableFleeFromCombat, F::DoDrivebys, F::UseVehicle, F::UseSweptSphereFriendlyBlockingDetection};  // no firing through you
    s.off = {F::AlwaysFlee, F::LeaveVehicles, F::FleeWhilstInVehicle, F::FleeIfVehicleDamaged, F::CanArrest};
    engine::combat::apply(h, s);
}
void convoyCall() {
    if (!alive(game::me()) || !need(kFollow, "Call Convoy")) return;
    if (!nocat::extrasm::byRoad()) return util::notify("Get on a road first");
    g_convoyKind = std::clamp(g_convoyKind, 0, 4);
    const uint64_t key = g_convoyKind ? util::modelKey(kConvoyModels[g_convoyKind]) : game::modelOf(game::vehicle());
    if (!key) return util::notify("Get in a car first, or pick one for the convoy");
    if (!game::modelIsVehicle(key) || game::modelIsBoat(key)) return util::notify("That can't drive in a convoy");
    const int ask = ++g_convoyAsk, n = std::clamp(g_convoyCars, 1, 4);
    const bool armed = g_convoyArmed;
    crewsGone(g_convoy);
    jobs::post("Calling your convoy", [=] {
        for (int i = 0; i < n && ask == g_convoyAsk; ++i) {
            Vector3 p;
            float h = 0;
            place(i, 15.f, &p, &h);
            Crew c;
            const bool ok = game::loadModel(key, 6000) && game::createVehicle(key, p, h, &c.v) && game::exists(c.v);
            game::releaseModel(key);
            if (!ok) continue;
            VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(c.v, FALSE, 0, FALSE);
            c.driver = seat(c.v, -1, true);
            if (armed && yes(VEHICLE::IS_VEHICLE_SEAT_FREE(c.v, 0))) c.gunner = seat(c.v, 0, true);
            if (game::exists(c.gunner)) arm(c.gunner);
            if (ask != g_convoyAsk || !game::exists(c.driver)) { crewGone(c); continue; }
            VEHICLE::SET_VEHICLE_ENGINE_ON(c.v, TRUE, TRUE, FALSE);
            g_convoy.push_back(c);
        }
        if (ask == g_convoyAsk) util::notify(g_convoy.empty() ? "The convoy couldn't be made" : "Your convoy is here");
    });
}
Ped foe() {  // whoever is fighting you, for the convoy's passengers. Never one of yours.
    const Ped me = game::me();
    for (const Ped& p : game::nearbyPeds(80.f, 16))
        if (yes(PED::IS_PED_IN_COMBAT(p, me)) && !friendly(p) && !engine::ped::isKilled(toHandle(p))) return p;
    return Ped{};
}
// True: this car is out of the convoy.
bool escort(Crew& c, size_t i, const Entity& lead, const Entity& next, bool riding, double now) {
    const Vector3 you = game::coords(lead);
    if (!alive(c.v) || !alive(c.driver)) {  // lost: taken away once you don't see it happen
        if (game::exists(c.v) && game::dist(game::coords(c.v), you) < 80.f) return false;
        crewGone(c);
        return true;
    }
    const float d = game::dist(game::coords(c.v), you), speed = ENTITY::GET_ENTITY_SPEED(c.v);
    c.parked = !riding && d < 35.f;  // you're on foot: they stop, so nobody is run over
    if (c.parked) {
        if (c.how >= 0) TASK::CLEAR_PED_TASKS(c.driver, FALSE, FALSE);
        c.how = -1;
        c.still = now;
        return false;
    }
    if (speed > 1.f || d < 25.f) c.still = now;
    const bool stuck = now - c.still > 6.0, around = g_convoyShape == 1 && riding && game::nativeOk(kEscort);
    const Entity& who = around ? lead : next;
    if (c.how != int(around) || !(c.after == who) || stuck) {
        static const int kWhere[] = {0, -1, 1, 2};
        // GUESS: (driver, car, who, where, speed, style, metres). GTA V's places: -1 behind, 0 ahead, 1 left, 2 right.
        if (around) TASK::TASK_VEHICLE_ESCORT(c.driver, c.v, lead, kWhere[i % 4], 55.f, kFast, 9.f);
        else follow(c.driver, c.v, next, 55.f, 8);
        c.how = int(around);
        c.after = who;
        c.still = now;
    }
    // Their own cars can't keep up with a tuned one: more power the further back they are, and a push along the road they're already on.
    const float yours = ENTITY::GET_ENTITY_SPEED(lead), slot = 14.f + 11.f * float(i);  // (The game adds the value to 1: 0 is stock.)
    if (riding && d > slot) {
        VEHICLE::SET_VEHICLE_CHEAT_POWER_INCREASE(c.v, std::min(5.f, .5f + d / 25.f));
        const float ha = game::heading(c.v), hb = game::heading(lead), same = std::cos(ha - hb);
        if (same > 0.85f && speed > 3.f && d > slot + 8.f && speed < yours + 7.f) VEHICLE::SET_VEHICLE_FORWARD_SPEED(c.v, std::min(speed + 2.2f, yours + 7.f), FALSE);
    } else VEHICLE::SET_VEHICLE_CHEAT_POWER_INCREASE(c.v, 0.f);
    const float lost = yours > 12.f ? 75.f + 10.f * float(i) : 130.f;
    if (d < lost || c.apart == 0) c.apart = now;
    else if (now - c.apart > 1.5) {  // left far behind: back on the road behind you
        Vector3 p;
        float h = 0;
        c.apart = now;
        if (roadBehind(yours > 12.f ? 34.f + 11.f * float(i) : 45.f + 11.f * float(i), &p, &h)) {
            game::teleport(c.v, p);
            ENTITY::SET_ENTITY_HEADING(c.v, h);
            VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(c.v, FALSE, 0, FALSE);
            VEHICLE::SET_VEHICLE_FORWARD_SPEED(c.v, std::min(55.f, yours + 3.f), FALSE);
            c.how = -1;
        }
    }
    if (!alive(c.gunner)) return false;
    if (game::exists(g_foe)) {
        if (now - c.shot > 4.0) { c.shot = now; engine::ped::fight(toHandle(c.gunner), toHandle(g_foe)); }
    } else if (c.shot > 0) {
        c.shot = 0;
        engine::ped::clearTasks(toHandle(c.gunner), false);
    }
    return false;
}
void convoyTick(double now) {
    const Vehicle mine = game::vehicle();
    const bool riding = game::exists(mine);
    for (Crew& c : g_convoy) {  // every frame: the ones that should stand still roll to a stop
        if (!c.parked || !alive(c.v)) continue;
        if (const float speed = ENTITY::GET_ENTITY_SPEED(c.v); speed > 0.5f) VEHICLE::SET_VEHICLE_FORWARD_SPEED(c.v, speed * 0.9f, FALSE);
    }
    if (now < g_convoyNext) return;
    g_convoyNext = now + 0.25;
    if (now >= g_foeNext) { g_foeNext = now + 0.5; g_foe = foe(); }
    const Entity lead = riding ? mine : game::me();
    Entity next = lead;
    for (size_t i = 0; i < g_convoy.size();) {
        Crew& c = g_convoy[i];
        bool out = false;
        if (riding && c.v == mine) {  // you're in this one: yours if you drive it
            out = game::driverSeat();
            if (out) for (Ped* p : {&c.driver, &c.gunner}) if (game::exists(*p)) game::deleteEntity(*p);
        } else {
            out = escort(c, i, lead, next, riding, now);
            if (!out && alive(c.v)) next = c.v;
        }
        if (out) g_convoy.erase(g_convoy.begin() + long(i));
        else ++i;
    }
}

// ---- Chase Me: police cars after you, with no wanted level and no guns ----
int g_level = 1, g_levelNow = 0;
bool g_chase = false, g_chaseUp = true, g_copsMaking = false;
double g_chaseTime = 0, g_chaseLast = 0, g_chaseNext = 0, g_lost = 0, g_caught = 0;
float g_gap = 0;
struct CopCar { uint64_t key; uint32_t preset; };
std::vector<CopCar> copCars() {  // the menu's own police versions, cars only
    static const std::set<std::string> kCars = {"Police Buffalo", "Police Gauntlet", "Police Stanier", "Police Granger", "Police Bison 1800",
                                                "Police Landstalker", "Police Montagne", "Police Coquette", "Valiant Tempesta (Police)"};
    std::vector<CopCar> out;
    for (const models::Model& m : models::list(models::VEHICLES)) {
        if (m.setup.empty() || m.state < 0) continue;
        const vpresets::Setup s = vpresets::decode(m.setup);
        if (kCars.count(s.name)) out.push_back({m.key, s.presets.empty() ? s.preset : s.presets.front()});
    }
    return out;
}
void chaseStop() {
    g_chase = false;
    ++g_copAsk;
    crewsGone(g_cops);
    g_levelNow = 0;
}
void copsCome(int level) {
    const int ask = ++g_copAsk;
    crewsGone(g_cops);
    g_levelNow = level;
    g_lost = g_caught = 0;
    g_gap = 0;
    g_copsMaking = jobs::post("Calling the chase", [ask, level] {
        const std::vector<CopCar> cars = copCars();
        for (int i = 0; i < level && ask == g_copAsk && !cars.empty(); ++i) {
            const CopCar pick = cars[size_t(rand()) % cars.size()];
            Vector3 p;
            float h = 0;
            place(i, 55.f, &p, &h);
            Crew c;
            const bool ok = game::loadModel(pick.key, 6000) && game::createVehicle(pick.key, p, h, &c.v) && game::exists(c.v);
            game::releaseModel(pick.key);
            if (!ok) continue;
            VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(c.v, FALSE, 0, FALSE);
            if (pick.preset && vpresets::supported()) vpresets::applyKeepingBody(c.v, pick.preset);
            c.driver = seat(c.v, -1, false);
            if (ask != g_copAsk || !game::exists(c.driver)) { crewGone(c); continue; }
            if (game::nativeOk(kAggression)) PED::SET_DRIVER_AGGRESSIVENESS(c.driver, std::min(1.f, 0.2f * float(level)));
            VEHICLE::SET_VEHICLE_ENGINE_ON(c.v, TRUE, TRUE, FALSE);
            if (game::nativeOk(kSirenLook)) VEHICLE::SET_VEHICLE_ACT_AS_IF_HAS_SIREN_ON(c.v, TRUE);
            g_cops.push_back(c);
        }
        if (ask != g_copAsk) return;  // stopped, or a newer level has its own
        g_copsMaking = false;
        if (g_cops.empty()) util::notify("No police car could be made");
    });
}
void chaseStart() {
    if (g_chase) return chaseStop();
    if (!alive(driven())) return util::notify("Get behind the wheel first");
    if (!need(kChase, "Chase Me")) return;
    if (!nocat::extrasm::byRoad()) return util::notify("Get on a road first");
    g_chase = true;
    g_chaseTime = 0;
    g_chaseLast = util::now();
    big("THEY'RE COMING");
    copsCome(std::clamp(g_level, 1, 5));
}
void chaseEnd(const char* how) {
    const double t = g_chaseTime;
    chaseStop();
    big(std::string(how) + "  " + clock(t));
    if (t > g_bests.getf("chase_longest", 0.f)) keepBest("chase_longest", float(t));
}
// The car is out of the chase for good.
bool hunt(Crew& c, const Entity& lead, double now) {
    if (c.v == game::vehicle()) {  // you took a police car
        if (game::exists(c.driver)) game::deleteEntity(c.driver);
        return true;
    }
    if (!game::exists(c.v)) { crewGone(c); return true; }
    if (!alive(c.v) || !alive(c.driver) || !(VEHICLE::GET_PED_IN_VEHICLE_SEAT(c.v, -1) == c.driver)) return false;  // a wreck: gone with the rest
    const float d = game::dist(game::coords(c.v), game::coords(lead));
    g_gap = std::min(g_gap, d);
    if (ENTITY::GET_ENTITY_SPEED(c.v) > 1.f || d < 12.f) c.still = now;
    const bool stuck = c.tasked > 0 && now - c.still > 5.0;
    if (c.after == lead && !stuck) return false;
    if (stuck && c.how == 0) {  // the chase order did nothing: follow instead
        follow(c.driver, c.v, lead, 60.f, 2);
        c.how = 1;
    } else {
        TASK::TASK_VEHICLE_CHASE(c.driver, game::me(), 0);  // GUESS: (driver, who, ?)
        if (game::nativeOk(kChaseGap)) TASK::SET_TASK_VEHICLE_CHASE_IDEAL_PURSUIT_DISTANCE(c.driver, g_levelNow >= 3 ? 0.f : 8.f);
        c.how = 0;
    }
    c.after = lead;
    c.tasked = c.still = now;
    return false;
}
void chaseTick(double now) {
    const double dt = std::clamp(now - g_chaseLast, 0.0, 0.1);
    g_chaseLast = now;
    if (!alive(game::me())) return chaseEnd("WRECKED AFTER");
    if (otherMode()) return chaseEnd("CALLED OFF AFTER");
    if (g_cops.empty()) { if (!g_copsMaking) chaseStop(); return; }
    g_chaseTime += dt;
    const Entity lead = game::mover();
    if (now >= g_chaseNext) {
        g_chaseNext = now + 0.25;
        g_gap = 1e9f;
        for (size_t i = 0; i < g_cops.size();) {
            if (hunt(g_cops[i], lead, now)) g_cops.erase(g_cops.begin() + long(i));
            else ++i;
        }
        if (g_gap > 1e8f) { if (g_copsMaking) { g_gap = 0; return; } return chaseEnd("NOBODY LEFT AFTER"); }
        g_lost = g_gap > 220.f && !g_copsMaking ? g_lost + 0.25 : 0.0;
        g_caught = g_gap < 9.f && ENTITY::GET_ENTITY_SPEED(lead) < 1.5f ? g_caught + 0.25 : 0.0;
        if (g_caught > 5.0) return chaseEnd("CAUGHT AFTER");
        if (g_lost > 6.0) {
            if (!g_chaseUp || g_levelNow >= 5) return chaseEnd("YOU LOST THEM IN");
            big(util::fmt("LEVEL %d", g_levelNow + 1));
            return copsCome(g_levelNow + 1);
        }
    }
    std::vector<std::string> l = {util::fmt("CHASE %d    %s", g_levelNow, clock(g_chaseTime).c_str())};
    if (g_caught > 0) l.push_back(util::fmt("Move! %.0f", std::ceil(5.0 - g_caught)));
    else if (g_lost > 0) l.push_back(util::fmt("Nearly gone: %.0f", std::ceil(6.0 - g_lost)));
    else l.push_back(util::fmt("%.0f m behind you", g_gap));
    panel(l, 0.03f, g_caught > 0 ? 0xFF8A7AFF : 0xFFFFFFFF);
}

// ---- traffic: out of your way, or after you ----
bool g_part = false, g_piper = false;
std::vector<Vehicle> g_parting;
double g_partNext = 0, g_partLast = 0, g_piperNext = 0;
struct Tail { Vehicle v; Ped driver; Entity after; };
std::vector<Tail> g_tail;
bool mayMove(const Vehicle& v) {  // not one of ours, a mission's, or with a friend in it
    if (ourCar(v) || storys(v) || yes(ENTITY::IS_ENTITY_ATTACHED(v))) return false;
    for (int s = -1; s < 4; ++s) if (friendly(VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, s))) return false;
    return true;
}
void partTick(double now) {
    const float dt = float(std::clamp(now - g_partLast, 0.0, 0.1));
    g_partLast = now;
    const Vehicle mine = driven();
    if (!alive(mine) || otherMode() || g_play != Play::None) { g_parting.clear(); return; }
    const Vector3 v = velocity(mine), c = game::coords(mine);
    const float speed = flat(v.x, v.y);
    if (speed < 5.f) { g_parting.clear(); return; }
    const float fx = v.x / speed, fy = v.y / speed, reach = std::clamp(speed * 2.5f, 25.f, 80.f);
    if (now >= g_partNext) {
        g_partNext = now + 0.25;
        g_parting.clear();
        for (const Vehicle& o : carsNear(reach + 10.f, 40)) if (g_parting.size() < 12 && mayMove(o)) g_parting.push_back(o);
    }
    for (const Vehicle& o : g_parting) {
        if (!game::exists(o)) continue;
        const Vector3 p = game::coords(o);
        const float x = p.x - c.x, y = p.y - c.y, front = x * fx + y * fy, side = x * fy - y * fx;
        if (front < 3.f || front > reach || std::fabs(side) > 4.5f || std::fabs(p.z - c.z) > 5.f) continue;
        const Vector3 w = velocity(o);  // pushed to the side it's already on
        const float has = w.x * fy - w.y * fx, push = ((side >= 0.f ? 7.f : -7.f) - has) * std::min(1.f, 5.f * dt);
        ENTITY::SET_ENTITY_VELOCITY(o, vec(w.x + fy * push, w.y - fx * push, w.z));
    }
}
void sendOff(const Tail& t) {  // back to driving around, by the rules
    if (alive(t.driver) && game::exists(t.v)) TASK::TASK_VEHICLE_DRIVE_WANDER(t.driver, t.v, 14.f, kCalm, FALSE);
}
void piperOff() {
    for (const Tail& t : g_tail) sendOff(t);
    g_tail.clear();
}
void piperTick(double now) {
    if (now < g_piperNext) return;
    g_piperNext = now + 1.0;
    const Entity lead = game::mover();
    if (!alive(lead)) return piperOff();
    const Vector3 c = game::coords(lead);
    for (size_t i = 0; i < g_tail.size();) {
        Tail& t = g_tail[i];
        const bool gone = !alive(t.v) || !alive(t.driver) || t.v == game::vehicle() || !(VEHICLE::GET_PED_IN_VEHICLE_SEAT(t.v, -1) == t.driver);
        if (gone || game::dist(game::coords(t.v), c) > 200.f) {
            if (!gone) sendOff(t);
            g_tail.erase(g_tail.begin() + long(i));
            continue;
        }
        if (!(t.after == lead)) { follow(t.driver, t.v, lead, 40.f, 12); t.after = lead; }
        ++i;
    }
    if (g_tail.size() >= 8) return;
    for (const Vehicle& v : carsNear(70.f, 40)) {
        if (g_tail.size() >= 8) break;
        if (std::any_of(g_tail.begin(), g_tail.end(), [&](const Tail& t) { return t.v == v; })) continue;
        const Ped d = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1);
        if (!alive(d) || !alive(v) || !mayMove(v) || storys(d)) continue;
        follow(d, v, lead, 40.f, 12);
        g_tail.push_back({v, d, lead});
    }
}

// ==== Stunts & Portals ====
// ---- near misses, jumps and 0-100, and the moments time slows for ----
bool g_missSlow = false, g_airSlow = false, g_meter = false, g_slowed = false;
float g_slowTo = 0.35f;
double g_slowUntil = 0;
struct Passing { Vehicle v; float front = 0; double said = -100; bool seen = false; };
std::vector<Passing> g_passing;
double g_passNext = 0, g_crash = -100, g_streakEnd = 0;
int g_streak = 0;
void missed(double now) {
    g_streak = now < g_streakEnd ? g_streak + 1 : 1;
    g_streakEnd = now + 6.0;
    if (g_missSlow) g_slowUntil = std::max(g_slowUntil, now + 0.9);
    if (!g_meter) return;
    big(g_streak > 1 ? util::fmt("NEAR MISS x%d", g_streak) : std::string("NEAR MISS"));
    if (float(g_streak) > g_bests.getf("misses", 0.f)) keepBest("misses", float(g_streak));
}
void passTick(double now, const Vehicle& car, const Vector3& c, const Vector3& v) {
    const float speed = flat(v.x, v.y);
    if (game::nativeOk(kHitAny) && yes(ENTITY::HAS_ENTITY_COLLIDED_WITH_ANYTHING(car))) { g_crash = now; g_streakEnd = 0; }
    if (now >= g_passNext) {
        g_passNext = now + 0.25;
        std::vector<Passing> next;
        if (speed > 12.f)
            for (const Vehicle& o : carsNear(55.f, 12)) {
                Passing p;
                p.v = o;
                for (const Passing& q : g_passing) if (q.v == o) p = q;
                if (!(o == g_ghost)) next.push_back(p);
            }
        g_passing.swap(next);
    }
    if (speed <= 12.f) return;
    const float fx = v.x / speed, fy = v.y / speed;
    for (Passing& p : g_passing) {
        if (!game::exists(p.v)) continue;
        const Vector3 o = game::coords(p.v), w = velocity(p.v);
        const float x = o.x - c.x, y = o.y - c.y, front = x * fx + y * fy, side = x * fy - y * fx, closing = speed - (w.x * fx + w.y * fy);
        const bool passed = p.seen && p.front > 0.f && front <= 0.f;
        p.seen = true;
        p.front = front;
        if (!passed || closing < 8.f || std::fabs(side) > 3.1f || std::fabs(o.z - c.z) > 2.5f) continue;
        if (now - p.said < 5.0 || now - g_crash < 0.5) continue;
        p.said = now;
        missed(now);
    }
}
struct Jump { bool on = false, over = false; Vector3 from{}; float top = 0; int flips = 0; double at = 0; } g_jump;
double g_zero = -1;
void landed(double now, const Vector3& c) {
    g_jump.on = false;
    const float length = flatDist(c, g_jump.from), high = g_jump.top - std::min(c.z, g_jump.from.z);
    if (!g_meter || now - g_jump.at < 0.8 || length < 8.f) return;
    std::string s = util::fmt("%.0f m JUMP  %.1f m high", length, high);
    if (g_jump.flips) s += util::fmt("  %d FLIP%s", g_jump.flips, g_jump.flips > 1 ? "S" : "");
    big(s);
    if (length > g_bests.getf("jump", 0.f)) keepBest("jump", length);
}
void jumpTick(double now, const Vehicle& car, const Vector3& c, const Vector3& v) {
    const bool air = yes(ENTITY::IS_ENTITY_IN_AIR(car));
    if (air && !g_jump.on) { g_jump = Jump{}; g_jump.on = true; g_jump.from = c; g_jump.top = c.z; g_jump.at = now; }
    if (g_jump.on) {
        g_jump.top = std::max(g_jump.top, c.z);
        const Vector3 r = ENTITY::GET_ENTITY_ROTATION(car, 2);
        const float up = std::cos(r.x * unit()) * std::cos(r.y * unit());  // 1 on its wheels, -1 on its roof
        if (up < -0.3f) g_jump.over = true;
        if (up > 0.3f && g_jump.over) { g_jump.over = false; ++g_jump.flips; }
        if (air && g_airSlow && now - g_jump.at > 0.5 && ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(car, TRUE) > 3.5f && flat(v.x, v.y) > 8.f)
            g_slowUntil = std::max(g_slowUntil, now + 0.15);
        if (!air) landed(now, c);
    }
    if (!g_meter) return;
    const float speed = flat(v.x, v.y);
    if (speed < 0.5f) g_zero = now;
    else if (air) g_zero = -1;
    else if (g_zero > 0 && speed >= 27.78f) {
        const float t = float(now - g_zero), was = g_bests.getf("to100", 0.f);
        g_zero = -1;
        if (t > 60.f) return;
        big(util::fmt("0-100 km/h  %.1f s", t));
        if (was <= 0.f || t < was) keepBest("to100", t);
    }
}
void slowTick(double now) {
    if (now < g_slowUntil) { MISC::SET_TIME_SCALE(g_slowTo); g_slowed = true; }
    else if (g_slowed) { MISC::SET_TIME_SCALE(1.0f); g_slowed = false; }  // World > Game Speed sets its own again next frame
}
void stuntTick(double now) {
    const Vehicle car = driven();
    if (!alive(car) || otherMode() || g_play != Play::None) {
        g_passing.clear();
        g_jump.on = false;
        g_zero = -1;
        g_slowUntil = 0;
        return;
    }
    const Vector3 c = game::coords(car), v = velocity(car);
    if (g_missSlow || g_meter) passTick(now, car, c, v);
    if (g_airSlow || g_meter) jumpTick(now, car, c, v);
}

// ---- two portals: in through one, out of the other, as fast as you went in ----
struct Portal { bool on = false; Vector3 at{}; float heading = 0; } g_door[2];
Vector3 g_doorPrev{};
Entity g_doorOf;
double g_doorWait = 0;
constexpr float kDoorSize = 2.6f;  // half as wide as the ring
void portal(int i) {
    const Entity e = game::mover();
    if (!alive(e)) return;
    const Vector3 c = game::coords(e);
    if (g_door[1 - i].on && game::dist(c, g_door[1 - i].at) < 12.f) return util::notify("Too close to the other one: 12 m at least");
    g_door[i] = {true, vec(c.x, c.y, c.z + 0.5f), game::heading(e)};
    portalfx::show(i, vec(c.x, c.y, c.z + 1.0f), g_door[i].heading, kDoorSize * 2.f);
    g_doorWait = util::now() + 1.0;
    g_doorPrev = c;
    util::notify(g_door[1 - i].on ? "Both are open: go through" : "Now put the other one somewhere");
}
void through(const Entity& e, const Vector3& c, const Portal& in, const Portal& out, float way) {
    const float turn = out.heading - in.heading, cs = std::cos(turn), sn = std::sin(turn);
    const auto round = [&](const Vector3& q) { return vec(q.x * cs - q.y * sn, q.x * sn + q.y * cs, q.z); };
    const Vector3 off = round(vec(c.x - in.at.x, c.y - in.at.y, c.z - in.at.z)), g = ahead(out.heading);
    const Vector3 to = vec(out.at.x + off.x + g.x * way, out.at.y + off.y + g.y * way, out.at.z + off.z + 0.15f);
    const float h = game::heading(e) + turn;
    if (game::dist(to, c) > 200.f) {  // nothing is loaded there yet: the menu's own teleport holds you until it is
        teleport::Request r;
        r.to = to;
        r.mode = teleport::Mode::Exact;
        r.heading = true;
        r.headingRad = h;
        r.remember = false;
        r.quiet = true;
        teleport::go(r);
        return;
    }
    const Vector3 v = round(velocity(e));
    Vector3 rot = ENTITY::GET_ENTITY_ROTATION(e, 2);
    rot.z += turn / unit();
    game::teleport(e, to);
    if (e == game::me()) ENTITY::SET_ENTITY_HEADING(e, h);
    else ENTITY::SET_ENTITY_ROTATION(e, rot, 2, TRUE);
    ENTITY::SET_ENTITY_VELOCITY(e, v);
    g_doorPrev = to;
}
void portalTick(double now) {
    const Entity e = game::mover();
    if (!alive(e)) { g_doorOf = Entity{}; return; }
    const Vector3 c = game::coords(e), was = g_doorPrev;
    portalfx::tick(now);
    g_doorPrev = c;
    if (!(e == g_doorOf)) { g_doorOf = e; return; }
    if (!g_door[0].on || !g_door[1].on || now < g_doorWait || otherMode() || g_play != Play::None || game::dist(c, was) > 25.f) return;
    for (int i = 0; i < 2; ++i) {
        const Portal& in = g_door[i];
        const Vector3 f = ahead(in.heading);
        const float a = (was.x - in.at.x) * f.x + (was.y - in.at.y) * f.y, b = (c.x - in.at.x) * f.x + (c.y - in.at.y) * f.y;
        if ((a < 0.f) == (b < 0.f)) continue;  // didn't cross it this frame
        const float k = a / (a - b);
        const Vector3 hit = vec(was.x + (c.x - was.x) * k, was.y + (c.y - was.y) * k, was.z + (c.z - was.z) * k);
        if (game::dist(hit, in.at) > kDoorSize + 1.4f) continue;
        g_doorWait = now + 0.8;
        return through(e, c, in, g_door[1 - i], b > a ? 1.f : -1.f);
    }
}

// ==== Presets & Tools ====
struct Row { std::string page, key; int nth = 0; char type = 'b'; std::string value; };
struct Preset { std::string name; std::vector<Row> rows; };
constexpr int kPresets = 8;
Preset g_presets[kPresets];
std::map<std::string, std::string> g_stock;  // every row as the menu starts with it, before Remember Options puts yours back
int g_slot = 1;
bool g_presetOnly = false;
std::vector<Row> g_queue, g_before;
size_t g_queueAt = 0;
std::string cleaned(std::string s) {
    for (char& c : s) if (c == '|' || c == '\n' || c == '\r') c = ' ';
    return util::trim(s);
}
std::string idOf(const Row& r) { return r.page + "|" + r.key + "|" + std::to_string(r.nth); }
std::string valueOf(const ui::Item& it) {
    if (it.type == ui::Type::Toggle) return *it.b ? "1" : "0";
    if (it.type == ui::Type::Float) return util::fmt("%.4f", *it.f);
    return std::to_string(*it.i);
}
// The rows a preset can hold: what Remember Options would keep, and switches that don't come back by themselves. Never ones that
// take over the camera or you, or that would keep deleting things.
bool presetRow(const ui::Menu& m, const ui::Item& it) {
    static const std::set<std::string> kNever = {"Noclip", "Detached Freecam", "Ghost Observer Mode", "Spooner Mode", "Freeze Player", "Keep Area Clear",
                                                 "Clean Recording Mode", "Hold Saves While a Model", "Race Your Ghost", "Everything Else Off"};
    if (!m.remember || m.copies || m.rebuild || it.key.empty() || it.ref || it.badge == ui::Badge::NA || kNever.count(it.key)) return false;
    if (it.type == ui::Type::Toggle) return it.b != nullptr;
    if (!it.remember) return false;
    return it.type == ui::Type::Float ? it.f != nullptr : (it.type == ui::Type::Int || it.type == ui::Type::List) && it.i != nullptr;
}
template <class F> void rowsOf(int id, F&& fn) {
    ui::Menu& m = ui::get(id);
    Row r;
    r.page = cleaned(ui::pageName(id));
    std::map<std::string, int> seen;
    for (ui::Item& it : m.items) {
        if (!presetRow(m, it)) continue;
        r.key = cleaned(it.key);
        r.nth = seen[r.key]++;
        r.type = it.type == ui::Type::Toggle ? 'b' : it.type == ui::Type::Float ? 'f' : it.type == ui::Type::List ? 'l' : 'i';
        r.value = valueOf(it);
        if (!fn(r, it)) return;  // it may have built its page again: no row is looked at after that
    }
}
template <class F> void everyRow(F&& fn) {
    for (int id = 0; id < ui::menuCount(); ++id) rowsOf(id, [&](const Row& r, ui::Item&) { fn(r); return true; });
}
void loadPresets() {
    for (Preset& p : g_presets) p = Preset{};
    for (const std::string& l : util::readLines(file(L"presets.txt"))) {
        const std::vector<std::string> a = util::split(l, '|');
        const int slot = a.size() > 1 ? atoi(a[1].c_str()) : 0;
        if (slot < 1 || slot > kPresets) continue;
        Preset& p = g_presets[slot - 1];
        if (a[0] == "preset" && a.size() >= 3) p.name = a[2];
        else if (a[0] == "row" && a.size() >= 7 && !a[5].empty()) p.rows.push_back({a[2], a[3], atoi(a[4].c_str()), a[5][0], a[6]});
    }
}
void savePresets() {
    std::string out = "# nocat.menu presets: preset|number|name, then row|number|page|row|which|type|value\n";
    for (int i = 0; i < kPresets; ++i) {
        if (g_presets[i].rows.empty()) continue;
        out += util::fmt("preset|%d|", i + 1) + g_presets[i].name + "\n";
        for (const Row& r : g_presets[i].rows) out += util::fmt("row|%d|", i + 1) + idOf(r) + "|" + r.type + "|" + r.value + "\n";
    }
    util::writeFileSoon(file(L"presets.txt"), out);
}
void presetSave(int slot) {
    Preset& p = g_presets[slot];
    std::vector<Row> rows;
    everyRow([&](const Row& r) {
        const auto s = g_stock.find(idOf(r));
        // A switch that's on always counts: pages that load their own settings (Visuals) may have started with it on.
        if ((s != g_stock.end() && s->second != r.value) || (r.type == 'b' && r.value == "1")) rows.push_back(r);
    });
    if (rows.empty()) return util::notify("Nothing is on: switch something on first");
    p.rows.swap(rows);
    if (p.name.empty()) p.name = util::fmt("Preset %d", slot + 1);
    savePresets();
    util::notify("%s saved: %d settings", p.name.c_str(), int(p.rows.size()));
}
void apply(std::vector<Row> rows) {
    g_queue.swap(rows);
    g_queueAt = 0;
}
void presetUse(int slot) {
    const Preset& p = g_presets[slot];
    if (p.rows.empty()) return util::notify("Preset %d is empty. Right saves what's on now in it", slot + 1);
    if (!g_queue.empty()) return util::notify("One moment: the last one is still going on");
    std::set<std::string> in;
    std::vector<Row> rows, was;
    for (const Row& r : p.rows) in.insert(idOf(r));
    everyRow([&](const Row& r) {
        const std::string id = idOf(r);
        if (in.count(id)) { was.push_back(r); return; }
        const auto s = g_stock.find(id);
        if (!g_presetOnly || r.type != 'b' || r.value != "1" || s == g_stock.end() || s->second != "0") return;
        was.push_back(r);
        Row gone = r;
        gone.value = "0";
        rows.push_back(gone);  // off first, then the preset's own
    });
    // Numbers before switches, so a switch starts with the right ones.
    for (const Row& r : p.rows) if (r.type != 'b') rows.push_back(r);
    for (const Row& r : p.rows) if (r.type == 'b') rows.push_back(r);
    g_before.swap(was);
    apply(std::move(rows));
    util::notify("%s is on", p.name.c_str());
}
void presetUndo() {
    if (g_before.empty() || !g_queue.empty()) return util::notify("No preset to undo");
    std::vector<Row> rows;
    rows.swap(g_before);
    apply(std::move(rows));
    util::notify("Back as it was before the preset");
}
void setRow(const Row& want) {
    bool done = false;
    for (int id = 0; id < ui::menuCount() && !done; ++id) {
        if (cleaned(ui::pageName(id)) != want.page) continue;
        rowsOf(id, [&](const Row& r, ui::Item& it) {
            if (r.key != want.key || r.nth != want.nth) return true;
            done = true;
            if (r.type != want.type || r.value == want.value) return false;
            if (it.badge == ui::Badge::Exp && !ui::settings.experimental) return false;
            const float f = strtof(want.value.c_str(), nullptr);
            const int i = atoi(want.value.c_str());
            if (r.type == 'b') *it.b = want.value == "1";
            else if (r.type == 'f' && std::isfinite(f)) *it.f = std::clamp(f, it.fmin, it.fmax);
            else if (r.type == 'i') *it.i = std::clamp(i, it.imin, it.imax);
            else if (r.type == 'l' && i >= 0 && i < int(it.opts.size())) *it.i = i;
            else return false;
            const std::function<void()> fn = it.fn;  // a copy: it may build its page again
            if (fn) fn();
            return false;
        });
    }
}
void presetTick() {
    for (int n = 0; n < 4 && g_queueAt < g_queue.size(); ++n) { const Row r = g_queue[g_queueAt++]; setRow(r); }  // a few a frame
    if (g_queueAt < g_queue.size()) return;
    g_queue.clear();
    g_queueAt = 0;
    remember::changed();
}

// ---- What's This ----
bool g_what = false;
Entity g_whatIs;
double g_whatNext = 0;
std::vector<std::string> g_whatText;
void toClipboard(const std::string& text) {
    if (!OpenClipboard(nullptr)) return util::notify("Another program has the clipboard. Try again");
    EmptyClipboard();
    const std::wstring w = util::toWide(text);
    bool ok = false;
    if (HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, (w.size() + 1) * sizeof(wchar_t))) {
        if (void* p = GlobalLock(g)) {
            std::memcpy(p, w.c_str(), (w.size() + 1) * sizeof(wchar_t));
            GlobalUnlock(g);
            ok = SetClipboardData(CF_UNICODETEXT, g) != nullptr;
        }
        if (!ok) GlobalFree(g);
    }
    CloseClipboard();
    util::notify(ok ? "Copied" : "Couldn't copy");
}
bool lookedAt(Entity* out, Vector3* where) {  // from beside you on, through you and your car
    const Ped me = game::me();
    const Vehicle mine = game::vehicle();
    const Vector3 cam = CAM::GET_GAMEPLAY_CAM_COORD(), d = game::rotToDir(CAM::GET_GAMEPLAY_CAM_ROT(2)), c = game::coords(me);
    float t = std::max(0.f, (c.x - cam.x) * d.x + (c.y - cam.y) * d.y + (c.z - cam.z) * d.z);
    const float end = t + 200.f;
    const auto on = [&](float s) { return engine::Vec3{cam.x + d.x * s, cam.y + d.y * s, cam.z + d.z * s}; };
    for (int i = 0; i < 4 && t < end; ++i) {
        engine::Vec3 hit;
        engine::Handle e;
        if (engine::world::probe(on(t), on(end), toHandle(mine.valid() ? mine : me), &hit, &e) != engine::world::Probe::Hit) return false;
        Entity x;
        x.a = e.a;
        x.b = e.b;
        *where = vec(hit.x, hit.y, hit.z);
        if (!(x == me) && !(mine.valid() && x == mine)) { *out = x; return true; }
        t = game::dist(cam, *where) + 0.3f;
    }
    return false;
}
std::vector<std::string> describe() {
    Entity e;
    Vector3 p{};
    g_whatIs = Entity{};
    if (!lookedAt(&e, &p)) return {"Nothing within 200 m"};
    const Vector3 you = game::coords(game::me());
    if (!game::exists(e)) return {"Ground or a building", util::fmt("%.2f, %.2f, %.2f    %.0f m", p.x, p.y, p.z, game::dist(p, you))};
    g_whatIs = e;
    const uint64_t key = game::modelOf(e);
    const bool ped = game::isPed(e), car = !ped && yes(ENTITY::IS_ENTITY_A_VEHICLE(e));
    std::string name = ped ? peds::nameOf(key) : car ? models::vehicleName(key) : std::string("Object");
    if (name.empty()) name = "Unknown model";
    const Vector3 c = game::coords(e);
    std::vector<std::string> l = {name, util::fmt("%s  0x%016llX", ped ? "Person or animal" : car ? "Vehicle" : "Object", (unsigned long long)key)};
    std::string third = util::fmt("Health %d of %d    %.0f m", ENTITY::GET_ENTITY_HEALTH(e), ENTITY::GET_ENTITY_MAX_HEALTH(e, FALSE), game::dist(c, you));
    if (car) third += util::fmt("    %.0f km/h    engine %.0f", ENTITY::GET_ENTITY_SPEED(e) * 3.6f, VEHICLE::GET_VEHICLE_ENGINE_HEALTH(e));
    l.push_back(third);
    l.push_back(util::fmt("%.2f, %.2f, %.2f    heading %.2f", c.x, c.y, c.z, game::heading(e)));
    return l;
}
void whatTick(double now) {
    if (now >= g_whatNext) { g_whatNext = now + 0.15; g_whatText = describe(); }
    panel(g_whatText, 0.80f);
}

std::vector<std::string> names(const char* const* first, size_t n) { return std::vector<std::string>(first, first + n); }
std::string record(const char* key, const char* fmt) {
    const float v = g_bests.getf(key, 0.f);
    return v > 0.f ? util::fmt(fmt, v) : std::string("-");
}
std::string whereNow(const Entity& e) {  // for check()
    const Vector3 c = game::coords(e), v = velocity(e);
    return util::fmt("at %.1f %.1f %.1f, %.1f m/s", c.x, c.y, c.z, flat(v.x, v.y));
}
std::string crewNow(const std::vector<Crew>& l) {
    int cars = 0, drivers = 0;
    float nearest = 1e9f, fastest = 0.f;
    for (const Crew& c : l) {
        if (!game::exists(c.v)) continue;
        ++cars;
        if (alive(c.driver) && VEHICLE::GET_PED_IN_VEHICLE_SEAT(c.v, -1) == c.driver) ++drivers;
        nearest = std::min(nearest, game::dist(game::coords(c.v), game::coords(game::me())));
        fastest = std::max(fastest, ENTITY::GET_ENTITY_SPEED(c.v));
    }
    if (!cars) return "no cars there";
    return util::fmt("%d cars there, %d with their driver, nearest %.0f m, fastest %.1f m/s", cars, drivers, nearest, fastest);
}
}  // namespace
void eachPresetRow(const std::function<void(std::string& page, std::string& key, int& nth)>& fn) { for (Preset& p : g_presets) for (Row& r : p.rows) fn(r.page, r.key, r.nth); }  // ported/ported_tidy.cpp

int buildReplayMenu() {
    const int id = ui::create("Replay & Ghost");
    ui::get(id)
        .toggle("Record Your Moves", &g_record, "Keeps the last 30 seconds of you, or the car you drive. Rewind and Replay need it.",
                [] { if (!g_record) { playEnd(); g_tape.clear(); g_tapeOf = Entity{}; } })
        .action("Rewind", "Takes you, or your car, back along the way you came. Damage stays.", [] { rewind(false); })
        .integer("Rewind By", &g_rewindBy, 1, 30, 1, "%d s", "How far back Rewind takes you.")
        .list("Hold to Rewind", &g_rewindKey, names(kRewindKeys, 7), "Hold this key to run time back, and let go where you want to be.",
              [] { if (g_rewindKey) g_record = true; })
        .action("Replay", "Shows your last seconds again from outside. Then you go on from where you are.", [] { replay(); })
        .integer("Replay Length", &g_replayLen, 3, 30, 1, "%d s", "How much of the recording Replay shows.")
        .list("Replay Camera", &g_angle, names(kAngles, 6), "Where Replay is filmed from. Mix changes every few seconds.")
        .list("Replay Speed", &g_replaySpeed, names(kSpeeds, 3), "How fast Replay runs.")
        .list("Track", &g_trackNo, {"1", "2", "3", "4", "5"}, "Each track keeps its own start line and best lap.", [] { raceOff(); loadTrack(); })
        .action("Start Line Here", "Puts the start line where your car is and starts the first lap. Come back over it to finish.", [] { setLine(); })
        .toggle("Race Your Ghost", &g_race, "A see-through car drives your best lap beside you. It starts when you cross the line.",
                [] {
                    if (!g_race) return raceOff();
                    loadTrack();
                    if (!g_track.line) { g_race = false; util::notify("Put a start line down first"); }
                })
        .noSave()
        .integer("Ghost See-Through", &g_ghostSee, 20, 90, 10, "%d%%", "How see-through the ghost car is.")
        .info("Best Lap", "On the track picked above.", [] { loadTrack(); return g_track.best.empty() ? std::string("-") : clock(g_track.best.back().t); })
        .action("Forget Best Lap", "Clears the best lap of this track. The start line stays.", [] {
            loadTrack();
            g_track.best.clear();
            g_track.model = 0;
            if (g_track.line) saveTrack();
            ++g_ghostAsk;
            ghostGone();
            util::notify("Best lap forgotten");
        });
    return id;
}

int buildRoadMenu() {
    g_bests.load(file(L"stunts.ini"));
    const int id = ui::create("Convoy & Chase");
    ui::get(id)
        .action("Call Convoy", "Cars with drivers that follow you wherever you drive. They stop when you get out.", [] { convoyCall(); })
        .exp()
        .integer("Convoy Cars", &g_convoyCars, 1, 4, 1, "%d", "How many cars come.")
        .list("Convoy Car", &g_convoyKind, names(kConvoyNames, 5), "What they drive.")
        .list("Convoy Shape", &g_convoyShape, {"In a Line", "Around You"}, "One behind the other, or ahead, behind and beside you.")
        .toggle("Armed Passengers", &g_convoyArmed, "Each car brings a guard who shoots at anyone who fights you. For the next convoy you call.")
        .action("Send Convoy Away", "Every convoy car and everyone in it is gone.", [] { ++g_convoyAsk; crewsGone(g_convoy); })
        .action("Chase Me", "Police cars come after you. No guns, and your wanted level stays as it is. Press again to stop.", [] { chaseStart(); })
        .exp()
        .integer("Chase Level", &g_level, 1, 5, 1, "%d", "How many cars, and how hard they push.")
        .toggle("Levels Go Up", &g_chaseUp, "Lose them and the next level comes.")
        .info("Longest Chase", "How long your longest one went on.", [] {
            const float t = g_bests.getf("chase_longest", 0.f);
            return t > 0.f ? clock(t) : std::string("-");
        })
        .toggle("Part Traffic", &g_part, "Cars ahead of you slide out of the way while you drive.", [] { g_parting.clear(); })
        .noSave()
        .toggle("Traffic Follows You", &g_piper, "Up to eight drivers near you follow you around. Off, they go their own way again.",
                [] { if (!g_piper) piperOff(); else if (!need(kFollow, "Traffic Follows You") || !need(kWander, "Traffic Follows You")) g_piper = false; })
        .noSave()
        .exp();
    return id;
}

int buildTrickMenu() {
    g_bests.load(file(L"stunts.ini"));
    const int id = ui::create("Stunts & Portals");
    ui::get(id)
        .toggle("Stunt Meter", &g_meter, "Shows your jumps, flips, near misses and 0-100 time as you drive.")
        .toggle("Slow on Near Misses", &g_missSlow, "Time slows for a moment when you just miss another car.")
        .toggle("Slow on Big Jumps", &g_airSlow, "Time slows while your car is high in the air.")
        .real("How Slow", &g_slowTo, 0.1f, 0.8f, 0.05f, "%.2fx", "How fast time runs in those moments.")
        .info("Longest Jump", "Counted while Stunt Meter is on.", [] { return record("jump", "%.0f m"); })
        .info("Best 0-100", "Counted while Stunt Meter is on.", [] { return record("to100", "%.1f s"); })
        .info("Most Near Misses", "In a row, while Stunt Meter is on.", [] { return record("misses", "%.0f"); })
        .toggle("Portal Gun", portalgun::on(), "Gives you a Portal Gun. Aim and shoot: one portal, then a second one, then each shot moves the older one. Walls, floors and ceilings.", [] { portalgun::changed(); })
        .noSave()
        .toggle("Portals From Any Gun", portalgun::any(), "With the Portal Gun on: every gun you hold shoots portals too.")
        .action("First Portal Here", "Opens a portal where you are, facing your way. The real one from the game's Vice City secret.", [] { portal(0); })
        .action("Second Portal Here", "Opens the other end. Go into one and you come out of the other just as fast.", [] { portal(1); })
        .action("Close Portals", "All of them are gone.", [] { g_door[0] = g_door[1] = Portal{}; portalfx::off(); portalgun::clear(); })
        .action("Into the Malibu Club", "The real one from 2002, hidden in this game behind its secret Vice City portal. No puzzle needed.", [] { malibu::enter(); })
        .action("Leave the Malibu Club", "Back to where you were. The portal in there does the same.", [] { malibu::leave(); })
        .action("The Secret Portal's Door", "Reactor 2, where the game hides it.", [] { malibu::door(); })
        .action("Ramp Ahead", "Puts a ramp on the road in front of you. Ten at most.", [] { ramp(); })
        .exp()
        .integer("Ramp Steepness", &g_rampTilt, 6, 40, 2, "%d\xC2\xB0", "How steep the next ramp is.")
        .action("Remove Ramps", "Takes every ramp away.", [] { rampsGone(); });
    return id;
}

int buildPresetMenu() {
    loadPresets();
    const int id = ui::create("Presets & Tools");
    ui::Menu& m = ui::get(id);
    for (int i = 0; i < kPresets; ++i)
        m.action(util::fmt("Preset %d", i + 1), "Turns on everything saved in it. Right saves what's on in the menu now.", [i] { presetUse(i); })
            .val([i] { return g_presets[i].rows.empty() ? std::string("-") : g_presets[i].name + util::fmt(" (%d)", int(g_presets[i].rows.size())); })
            .right([i] { presetSave(i); }, "Save Here");
    m.toggle("Everything Else Off", &g_presetOnly, "A preset also switches off what isn't in it. Otherwise it adds to what's on.")
        .action("Undo Preset", "Back to how it was before the last one.", [] { presetUndo(); })
        .integer("Which Preset", &g_slot, 1, kPresets, 1, "%d", "The one the next two rows are about.")
        .noSave()
        .action("Name It...", "Gives that preset a name.", [] {
            const int i = std::clamp(g_slot, 1, kPresets) - 1;
            if (g_presets[i].rows.empty()) return util::notify("Preset %d is empty", i + 1);
            ui::textInput("Name of this preset:", g_presets[i].name, [i](const std::string& s) {
                if (cleaned(s).empty()) return;
                g_presets[i].name = cleaned(s);
                savePresets();
            });
        })
        .action("Empty It", "Clears that preset. What's on stays on.", [] {
            static double s_asked = -100;
            static int s_which = -1;
            const int i = std::clamp(g_slot, 1, kPresets) - 1;
            if (g_presets[i].rows.empty()) return util::notify("Preset %d is empty already", i + 1);
            if (s_which != i || util::now() - s_asked > 5.0) {
                s_which = i;
                s_asked = util::now();
                return util::notify("Press again to empty %s", g_presets[i].name.c_str());
            }
            s_which = -1;
            g_presets[i] = Preset{};
            savePresets();
            util::notify("Preset %d is empty", i + 1);
        })
        .toggle("What's This?", &g_what, "Tells you about whatever is in the middle of the screen: name, model, health and place.")
        .noSave()
        .action("Copy What's This", "Copies those lines, to paste anywhere.", [] {
            if (!game::exists(game::me())) return;
            std::string all;
            for (const std::string& s : describe()) all += (all.empty() ? "" : "\r\n") + s;
            toClipboard(all);
        })
        .action("Copy Your Position", "Copies where you stand, the way Go to Coordinates takes it.", [] {
            const Entity e = game::mover();
            if (!game::exists(e)) return;
            const Vector3 c = game::coords(e);
            toClipboard(util::fmt("%.2f %.2f %.2f", c.x, c.y, c.z));
        });
    return id;
}

void tick(double now) {
    static bool s_first = true, s_recovered = false;
    if (s_first) {  // before Remember Options puts anything back: how each row starts
        s_first = false;
        everyRow([](const Row& r) { g_stock[idOf(r)] = r.value; });
    }
    if (!g_queue.empty()) presetTick();
    bigTick(now);
    if (*portalgun::on()) portalgun::tick(now);
    if (malibu::inside()) malibu::tick(now);
    const bool stunts = g_meter || g_missSlow || g_airSlow, doors = g_door[0].on || g_door[1].on;
    if (s_recovered && !g_record && g_play == Play::None && !g_race && g_convoy.empty() && !g_chase && !g_part && !g_piper && !stunts && !g_slowed && !doors && !g_what)
        return;  // everything off: not one native
    const Ped me = game::me();
    if (!me.valid()) return;
    if (!s_recovered) { s_recovered = true; recover(); }
    if (g_play != Play::None) playTick(now);
    else if (g_record) {
        recordTick(now);
        if (g_tape.size() > 14 && rewindKeyDown() && !otherMode()) rewind(true);
    }
    if (g_race) raceTick(now);
    if (!g_convoy.empty()) convoyTick(now);
    if (g_chase) chaseTick(now);
    if (g_part) partTick(now);
    if (g_piper) piperTick(now);
    if (stunts) stuntTick(now);
    else g_slowUntil = 0;
    if (stunts || g_slowed) slowTick(now);
    if (doors) portalTick(now);
    if (g_what) whatTick(now);
}

void off() {
    playEnd();
    g_record = false;
    g_tape.clear();
    g_tapeOf = Entity{};
    g_race = false;
    raceOff();
    rampsGone();
    ++g_convoyAsk;
    crewsGone(g_convoy);
    chaseStop();
    g_part = g_piper = false;
    g_parting.clear();
    piperOff();
    g_meter = g_missSlow = g_airSlow = g_what = false;
    g_passing.clear();
    g_jump = Jump{};
    g_slowUntil = 0;
    if (g_slowed) { MISC::SET_TIME_SCALE(1.0f); g_slowed = false; }
    g_door[0] = g_door[1] = Portal{};
    portalfx::off();
    portalgun::off();
    malibu::off();
    g_queue.clear();
    g_queueAt = 0;
    g_bigText.clear();
}

// What the game itself says about the thing a row changes. Records, presets, the clipboard and the drawing are ours: false.
bool check(const char* label, std::string* what) {
    const std::string s = label ? label : "";
    const Ped me = game::me();
    if (!what || !game::exists(me)) return false;
    const auto any = [&](std::initializer_list<const char*> l) { for (const char* c : l) if (s == c) return true; return false; };
    if (any({"Rewind", "Hold to Rewind", "Replay", "Replay Camera", "First Portal Here", "Second Portal Here"})) {
        *what = whereNow(game::mover());
        if (g_cam >= 0) *what += yes(CAM::IS_CAM_RENDERING(g_cam)) ? ", a script camera shows" : ", no script camera shows";
        return true;
    }
    if (any({"Race Your Ghost", "Ghost See-Through"})) {
        if (!game::exists(g_ghost)) *what = "no ghost car there";
        else *what = util::fmt("ghost car %s, alpha %d, ", yes(ENTITY::IS_ENTITY_VISIBLE(g_ghost)) ? "visible" : "hidden", ENTITY::GET_ENTITY_ALPHA(g_ghost)) + whereNow(g_ghost);
        return true;
    }
    if (any({"Call Convoy", "Send Convoy Away", "Convoy Shape"})) { *what = crewNow(g_convoy); return true; }
    if (any({"Chase Me", "Chase Level"})) { *what = crewNow(g_cops) + util::fmt(", wanted level %d", engine::world::wantedLevel()); return true; }
    if (s == "Traffic Follows You") {
        float sum = 0;
        int n = 0;
        for (const Tail& t : g_tail) if (game::exists(t.v)) { sum += game::dist(game::coords(t.v), game::coords(me)); ++n; }
        *what = n ? util::fmt("%d cars, %.0f m away on average", n, sum / float(n)) : std::string("nobody follows");
        return true;
    }
    if (s == "Part Traffic") {
        const Vehicle mine = driven();
        if (!mine.valid()) return false;
        const Vector3 f = ahead(game::heading(mine)), c = game::coords(mine);
        int n = 0;
        for (const Vehicle& v : carsNear(60.f, 40)) {
            const Vector3 p = game::coords(v);
            const float x = p.x - c.x, y = p.y - c.y;
            if (x * f.x + y * f.y > 3.f && std::fabs(x * f.y - y * f.x) < 3.f) ++n;
        }
        *what = util::fmt("%d cars in your lane ahead", n);
        return true;
    }
    if (any({"Ramp Ahead", "Remove Ramps"})) {
        *what = util::fmt("%d ramps there", int(std::count_if(g_ramps.begin(), g_ramps.end(), [](const Object& o) { return game::exists(o); })));
        return true;
    }
    if (s == "What's This?") {
        if (!game::exists(g_whatIs)) return false;
        *what = util::fmt("model 0x%016llX, health %d", (unsigned long long)game::modelOf(g_whatIs), ENTITY::GET_ENTITY_HEALTH(g_whatIs));
        return true;
    }
    return false;
}
}  // namespace nocat::extrasu
