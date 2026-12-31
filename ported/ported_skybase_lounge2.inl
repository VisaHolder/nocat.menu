// The skybase: the lounge as a place to be: somebody behind the bar, five guests, a drink at the bar, a jukebox with the game's radio, a TV with a game console
// and a pool table. Included by ported_skybase.cpp after the shops. What stands there is in _plan and _parts, each thing to do in a file of its own.
// Nothing here writes saves, money or statistics. Everything ends at once when you leave, fall, go down, switch or jump: loungeOut().
//   loungeTick(now)         every frame, wherever you are
//   loungeSpots(now, at)    in the room, when none of the shop's own spots has you: true, it has the prompt (or something is running)
//   loungeIn()               on the way there, behind the black: the guests take their places
//   loungeGone()            all of it away, at once
}  // namespace
}  // namespace nocat::skybase
namespace pads { void keepCameraPad(bool rightStick); }
#include <random>
namespace nocat::radio { void set(bool on); std::string probe(); }
namespace ui { void nocatDot(float x, float cy, float r, uint32_t c); }
namespace nocat::skybase {
namespace {
#include "ported_skybase_lounge2_plan.inl"
enum Busy { kNothing, kDrinking, kGames, kPool };
struct Lounge2 { Busy busy = kNothing; double since = 0; bool frozen = false, hushed = false; } g_l2;
bool jukeOnNow();
bool inRoom(const Vector3& r);
bool loungeBusy() { return g_l2.busy == kGames || g_l2.busy == kPool; }  // the pad and the picture are its own

// ---- the picture, while something has it ----
struct LoungeCam {
    int id = 0;
    Vector3 from{}, to{};
    void look(const Vector3& f, const Vector3& t, float fov, float glide = 1.f) {  // room's measure; glide: how much of the way in this frame
        if (id <= 0) {
            id = CAM::CREATE_CAMERA_WITH_PARAMS(util::joaat("DEFAULT_SCRIPTED_CAMERA"), toWorld(f), CAM::GET_GAMEPLAY_CAM_ROT(2), fov, TRUE, 2);
            if (id <= 0) return;
            CAM::SET_CAM_ACTIVE(id, TRUE);
            CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
            glide = 1.f;
        }
        const auto mix = [glide](const Vector3& a, const Vector3& b) { return v3(a.x + (b.x - a.x) * glide, a.y + (b.y - a.y) * glide, a.z + (b.z - a.z) * glide); };
        from = mix(from, f), to = mix(to, t);
        CAM::SET_CAM_FOV(id, fov);
        CAM::SET_CAM_COORD(id, toWorld(from), FALSE);
        CAM::POINT_CAM_AT_COORD(id, toWorld(to));
    }
    void off() {
        if (id <= 0) return;
        CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
        CAM::SET_CAM_ACTIVE(id, FALSE);
        CAM::DESTROY_CAM(id, FALSE);
        *this = LoungeCam{};
    }
} g_l2cam;

// ---- what you press, while the game has none of it ----
struct Press { float x = 0, y = 0; bool left = false, right = false, up = false, down = false, ok = false, okHeld = false, back = false, view = false, fine = false; };
constexpr int kOkBit = 0x1000, kBackBit = 0x2000, kViewBit = 0x8000;  // the lower, right and upper face button, whatever they are called
Press pressed() {
    Press p;
    pads::keepCameraPad(false);
    static constexpr int kKeys[] = {'W', 'A', 'S', 'D', 'E', 'Q', 'V', 'F', 'R', VK_SPACE, VK_RETURN, VK_BACK, VK_LEFT, VK_RIGHT, VK_UP, VK_DOWN, VK_SHIFT, VK_LSHIFT};
    for (const int k : kKeys) pads::blockKey(k);
    if (ui::textInputActive()) return p;
    static float s_x = 0, s_y = 0;
    util::Pad pad{};
    if (util::padFollow(&pad)) {
        const auto stick = [](SHORT v) { const float f = float(v) / 32767.f, a = std::fabs(f); return a < 0.22f ? 0.f : std::copysign(std::min(1.f, (a - 0.22f) / 0.74f), f); };
        p.x = stick(pad.lx), p.y = stick(pad.ly);
        p.fine = pad.leftTrigger > 60;
    }
    const int is = ui::padBitsNow(), went = is & ~ui::padBitsPrev();
    const auto key = [](int a, int b) { return ui::keyDown(a) || ui::keyDown(b); };
    const auto hit = [](int a, int b) { return ui::keyPressed(a) || ui::keyPressed(b); };
    if ((is & 4) || key(VK_LEFT, 'A')) p.x = -1.f;
    if ((is & 8) || key(VK_RIGHT, 'D')) p.x = 1.f;
    if ((is & 1) || key(VK_UP, 'W')) p.y = 1.f;
    if ((is & 2) || key(VK_DOWN, 'S')) p.y = -1.f;
    p.fine = p.fine || ui::keyDown(VK_SHIFT) || ui::keyDown(VK_LSHIFT);
    p.left = p.x < -0.55f && s_x >= -0.55f, p.right = p.x > 0.55f && s_x <= 0.55f, p.up = p.y > 0.55f && s_y <= 0.55f, p.down = p.y < -0.55f && s_y >= -0.55f;
    s_x = p.x, s_y = p.y;
    p.ok = (went & kOkBit) || hit(VK_SPACE, VK_RETURN), p.okHeld = (is & kOkBit) || key(VK_SPACE, VK_RETURN);
    p.back = (went & kBackBit) || hit('Q', VK_BACK), p.view = (went & kViewBit) || ui::keyPressed('V');
    return p;
}
// A row of buttons with what they do, in the middle; the pad's own pictures. bit 0: the left stick
struct Hint { int bit; const char* key; const char* word; };
void hints(std::initializer_list<Hint> all, float cy, float size) {
    const bool pad = ui::usingPad();
    const float h = size * 1.35f / 1080.f, gap = pxOf(size * 0.45f), between = pxOf(size * 1.6f);
    const auto name = [pad](const Hint& q) { return !pad ? std::string(q.key) : q.bit ? util::upper(ui::padButtonName(q.bit)) : std::string("LEFT STICK"); };
    const auto wide = [&](const Hint& q) { const std::string k = name(q); const float w = ui::nocatSkyButton(k.c_str(), pad, 0.f, cy, h, 0.f); return w > 0.f ? w : ui::textWidth(k, size / 1080.f); };
    float full = -between;
    for (const Hint& q : all) full += wide(q) + gap + ui::textWidth(i18n::tr(q.word), size / 1080.f) + between;
    float x = 0.5f - full / 2;
    for (const Hint& q : all) {
        const std::string k = name(q), word = i18n::tr(q.word);
        const float w = wide(q);
        if (ui::nocatSkyButton(k.c_str(), pad, x, cy, h, 0.f) > 0.f) ui::nocatSkyButton(k.c_str(), pad, x, cy, h, 1.f);
        else tell(1, k, x, cy, size, 0xF2F2F0FFu, 0);
        tell(1, word, x + w + gap, cy, size, 0xF2F2F0FFu, 0);
        x += w + gap + ui::textWidth(word, size / 1080.f) + between;
    }
}
void loungeEnd();
void holdYou(bool on) {
    if (g_l2.frozen == on) return;
    g_l2.frozen = on;
    if (const Ped me = game::me(); game::exists(me)) ENTITY::FREEZE_ENTITY_POSITION(me, on);
}
#include "ported_skybase_lounge2_people.inl"
#include "ported_skybase_lounge2_juke.inl"
#include "ported_skybase_lounge2_games.inl"
#include "ported_skybase_lounge2_cal.inl"
#include "ported_skybase_lounge2_pool.inl"

void loungeEnd() {  // whatever runs, over: you are free, the picture is the game's
    const Busy was = std::exchange(g_l2.busy, kNothing);
    if (was == kDrinking) drinkEnd();
    if (was == kGames) gamesEnd();
    if (was == kPool) poolEnd();
    holdYou(false);
    g_l2cam.off();
}
void loungeOut() { loungeEnd(), canAway(), sober(), ownSeats(false), jukeOff(); }
void loungeGone() {
    loungeOut();
    calGone();
    guestsGone();
    g_table = Table{};
    g_drunkBefore = -1.f;
}
void noFists() {  // every frame: no click, wheel or trigger hits, aims, fires or takes a weapon out. Looking round with the mouse stays
    blockGameInput(VH_BLOCK_MOUSE);  // clicks and wheel (ViceHook 0.12 and later); what follows is the game's own way, for pads too
    PLAYER::DISABLE_PLAYER_FIRING(static_cast<Any>(game::player()), TRUE);
    static const std::vector<uint32_t> s_all = [] {
        std::vector<uint32_t> v;
        for (const char* c : {"INPUT_ATTACK", "INPUT_ATTACK2", "INPUT_AIM", "INPUT_ACCURATE_AIM", "INPUT_MELEE_ATTACK", "INPUT_MELEE_ATTACK_LIGHT", "INPUT_MELEE_ATTACK_HEAVY", "INPUT_MELEE_BLOCK", "INPUT_MELEE_GRAPPLE", "INPUT_THROW_GRENADE", "INPUT_DETONATE",
                              "INPUT_RELOAD", "INPUT_SELECT_WEAPON", "INPUT_NEXT_WEAPON", "INPUT_PREV_WEAPON", "INPUT_SELECT_NEXT_WEAPON", "INPUT_SELECT_PREV_WEAPON", "INPUT_WEAPON_SPECIAL", "INPUT_WEAPON_SPECIAL_TWO"}) v.push_back(util::joaat(c));
        return v;
    }();
    for (const uint32_t c : s_all) for (const int group : {0, 2}) PAD::DISABLE_CONTROL_ACTION(group, c, TRUE);
}
void loungeTick(double now) {
    const Ped me = game::me();
    const bool here = g_on && !g_going && !g_leaving && !g_fly.on && !g_down.on && game::exists(me) && alive(me) && !loadingScreen() && !cutscene() && !teleport::busy()
        && !yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) && !noclip::active() && !freecam::active() && !spooner::active();
    const Vector3 r = here ? toRoom(game::coords(me)) : v3(0, 0, 99);
    if (!here || !inRoom(r)) {
        if (g_l2.busy != kNothing || g_juke.on || g_can || g_tipsy > 0.f || !g_ownSeats.empty()) loungeOut();
        if (g_fly.on && g_made.empty()) guestsGone();
        standingTick(now);
        return;
    }
    standingTick(now), tipsyTick(now);
    static double s_seats = 0;
    if (now > s_seats || s_seats - now > 2.0) s_seats = now + 1.0, ownSeats(true);
    static double s_quiet = 0;
    if (g_l2.busy != kNothing || g_upUntil > 0) s_quiet = now + 0.4;  // a little longer: the button may still be down
    if (now < s_quiet && s_quiet - now < 1.0) noFists();
    guestTick(now, r);
    calTick(now);
    jukeTick(now, r);
    static double s_menu = -9;
    if (ui::isOpen()) s_menu = now;
    if (now - s_menu < 0.25) return;  // the menu is over it: it waits. A moment longer: the button that closed the menu is not "leave the table" too
    if (g_l2.busy == kDrinking) drinkTick(now);
    if (g_l2.busy == kGames) gamesTick(now);
    if (g_l2.busy == kPool) poolTick(now);
}
enum { kSpotSit = 20, kSpotUp, kSpotJuke, kSpotTv, kSpotPool };
bool loungeSpots(double now, const Vector3& at) {
    if (loungeBusy()) return true;
    if (g_l2.busy == kDrinking) {
        if (!g_seatedAt || now - g_seatedAt < 1.5) { padBack(); return true; }
        if (spotTick(now, kSpotUp, "Get up")) loungeEnd();
        return true;
    }
    if (const int s = stoolBy(at); s >= 0) {
        if (g_upUntil > 0 || holdsCan()) { padBack(); return true; }  // the game's own buttons for what you hold: drink, put down
        if (spotTick(now, kSpotSit, "Sit down for a drink")) padBack(), drinkBegin(s, now);
        return true;
    }
    if (const Vector3 q = into(kAtJuke, at); std::hypot(q.x, q.y + 0.88f) < 0.95f && there2(kJukebox)) {
        const std::string line = jukeLine();
        const bool done = spotTick(now, kSpotJuke, line.c_str());
        jukeHere();
        if (done) g_juke.on ? jukeOff() : jukeOn();
        return true;
    }
    if (const Vector3 q = into(kAtTv, at); q.y > -5.6f && q.y < -0.5f && std::fabs(q.x) < 1.45f && there2(kTv) && there2(kConsole)) {
        if (spotTick(now, kSpotTv, "Play a game")) padBack(), gamesBegin(now);
        return true;
    }
    if (const Vector3 q = into(kAtPool, at); std::fabs(q.x) < 1.75f && std::fabs(q.y) < 2.4f && poolReady()) {
        if (spotTick(now, kSpotPool, "Play pool")) padBack(), poolBegin(now);
        return true;
    }
    return false;
}
