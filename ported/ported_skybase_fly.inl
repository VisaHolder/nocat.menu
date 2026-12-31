// The skybase: the rack with the parachutes, the open edge, and the jump. Included by ported_skybase.cpp. The parachute is the game's own item, given as the
// Item Spawner gives it; the way down is the game's own free fall and canopy, as with Skydive.
constexpr uint32_t kChuteItem = 0x02874CE7u;  // "Parachute"
constexpr float kOpensBy = 130.f;             // it opens by itself at this height above the ground: it takes a good second, and from the roof you fall 40 m in one by then
bool g_chute = false, g_giving = false, g_warned = false, g_padKept = false, g_mustLift = true, g_atRack = false;
float g_held = 0;
struct Fly { bool on = false, opened = false, gave = false, shield = false; Ped p; double from = 0, next = 0, calm = 0; float top = 0; int last = -9; bool worn = false; int pulls = 0; Vector3 was{}, v{}; double wasAt = 0; bool turned = false, beside = true, asked = false; } g_fly;
bool g_noDrift = false;  // for the test that has to land on the terrace
struct After { bool on = false; double until = 0; bool tower = false; } g_after;  // down there: the way back to your car is kept for a while

const uint32_t kDeploy = util::joaat("INPUT_PARACHUTE_DEPLOY");
int chuteState(const Ped& p) { return PED::GET_PED_PARACHUTE_STATE(p); }  // -1 none, 0 free fall, 1 opening, 2 open, 3 landing
void giveJob(bool say) {
    const Ped me = game::me();
    const int had = items::heldCount(me, kChuteItem);
    std::string how = "you had one";
    if (had <= 0) how = items::giveLab(kChuteItem, false), pause(0.15);  // never a second one: given while you fall it takes both away
    const int now = items::heldCount(me, kChuteItem);
    g_chute = now != 0;  // below 0: can't be read
    g_giving = false;
    util::log("skybase: a parachute: %d held before, %d now (%s)", had, now, how.c_str());
    if (say) util::notify(g_chute ? kRealHall ? "Parachute on. Take a run-up: there are terraces close below the edge" : "Parachute on. Jump off the roof anywhere" : "The game did not give the parachute: try again");
}
// The game opens no parachute close beside a wall, and the tower gets wider further down: until you are clear of it you keep drifting away from it.
bool drift(const Ped& me, float least) {  // true while still too close
    const Vector3 at = game::coords(me), mid = toWorld(v3(-9.f, -1.f, 0)), r = toRoom(at);
    if (std::hypot(at.x - mid.x, at.y - mid.y) > 90.f || (!kRealHall && r.z < -15.f)) return false;  // nothing under the floating one
    const float dx = at.x - mid.x, dy = at.y - mid.y, d = std::max(1.f, std::hypot(dx, dy)), out = (g_fly.v.x * dx + g_fly.v.y * dy) / d;
    if (out < least) ENTITY::SET_ENTITY_VELOCITY(me, v3(g_fly.v.x + dx / d * (least - out), g_fly.v.y + dy / d * (least - out), g_fly.v.z));
    return -rimAway(r) < 20.f;
}
void openChute(const Ped& me) {  // out of the free fall, looking away from the tower
    if (g_fly.pulls > 0) {  // something of an earlier landing can hang on, and then the game never opens it: a clean fall first
        const Vector3 v = g_fly.v;
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(me, FALSE, FALSE);
        ENTITY::SET_ENTITY_VELOCITY(me, v);
    }
    const Vector3 at = game::coords(me), mid = toWorld(v3(-9.f, -1.f, 0));
    if (std::hypot(at.x - mid.x, at.y - mid.y) < 90.f) ENTITY::SET_ENTITY_HEADING(me, std::atan2(-(at.x - mid.x), at.y - mid.y));
    TASK::TASK_PARACHUTE(me, TRUE, FALSE);
}
bool giveChute(bool say) {
    if (std::exchange(g_giving, true)) return true;
    if (jobs::post("Parachute", [say] { giveJob(say); })) return true;
    return g_giving = false;
}
bool keyDown() {
    if (ui::textInputActive()) return false;
    util::Pad p{};
    if (util::padFollow(&p) && (p.buttons & 0x4000)) return true;  // by where the button is, whatever the pad calls it
    if (gameprompt::key()) return true;
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId() && (GetAsyncKeyState('E') & 0x8000) != 0;
}
uint32_t fade(uint32_t c, float a) { return (c & 0xFFFFFF00u) | uint32_t(float(c & 0xFFu) * std::clamp(a, 0.f, 1.f) + 0.5f); }
float big() { return std::clamp(0.70f + 0.55f * ui::settings.menuSize, 0.85f, 1.3f); }  // as large as in Survival: pixels of a screen 1080 high, along with the menu's size
float pxOf(float v) { return v / 1080.f / std::max(0.5f, ui::winAspect()); }
void tell(int face, const std::string& s, float x, float cy, float size, uint32_t c, int align) {  // with a dark edge of its own, to be read on anything; size in such pixels
    const float d = std::max(1.2f, size * 0.055f);
    ui::nocatFace(face, s, x + pxOf(d), cy + d / 1080.f, size / 1080.f, fade(0x000000C0u, float(c & 0xFFu) / 255.f), align), ui::nocatFace(face, s, x, cy, size / 1080.f, c, align);
}
void prompt(const std::string& line, float held) {  // low in the middle: what is here, the button to hold, and a thin line that fills while it is held
    if (ui::hidden()) return;
    const bool pad = ui::usingPad();
    const std::string key = pad ? util::upper(ui::padButtonName(0x4000)) : "E", word = i18n::tr("Hold");
    const float k = big(), y = 0.665f, cy = y + 40.f * k / 1080.f, h = 28.f * k / 1080.f, size = 21.f * k;
    tell(2, line, 0.5f, y, 36.f * k, 0xF2F2F0FFu, 1);
    float bw = ui::nocatSkyButton(key.c_str(), pad, 0.f, cy, h, 0.f);
    const bool named = bw <= 0.f;
    if (named) bw = ui::textWidth(key, size / 1080.f);
    const float gap = pxOf(10.f * k), tw = ui::textWidth(word, size / 1080.f), x = 0.5f - (bw + gap + tw) / 2;
    if (named) tell(1, key, x, cy, size, 0xF2F2F0FFu, 0);
    else ui::nocatSkyButton(key.c_str(), pad, x, cy, h, 1.f);
    tell(1, word, x + bw + gap, cy, size, 0xF2F2F0FFu, 0);
    if (held > 0.f) ui::rect(x, cy + 22.f * k / 1080.f, (bw + gap + tw) * std::min(1.f, held), 3.f / 1080.f, 0xF2F2F0FFu);
}
void padBack() { gameprompt::gone(); if (std::exchange(g_padKept, false)) pads::nocatWorldPad(0); }
// Somewhere the button does something: the rack, and the two counters. One at a time; true when it was held long enough.
bool spotTick(double now, int spot, const char* line) {
    static double s_was = 0;
    static int s_spot = 0;
    const float dt = float(std::clamp(now - std::exchange(s_was, now), 0.0, 0.1));
    if (std::exchange(s_spot, spot) != spot) g_held = 0, g_mustLift = true;
    if (!spot || ui::isOpen()) { padBack(); g_held = 0, g_mustLift = true; return false; }
    g_padKept = true;
    pads::nocatWorldPad(0x4000u), pads::blockKey('E');  // here the button does this and nothing else
    const bool down = keyDown();
    if (!down) g_mustLift = false;
    const gameprompt::Answer game_ = gameprompt::hold(now, i18n::tr(line), down && !g_mustLift, 0.40f);  // the game's own, where it is there
    if (game_ != gameprompt::kOurs) { g_held = 0; if (game_ == gameprompt::kDone) g_mustLift = true; return game_ == gameprompt::kDone; }
    if (!down) g_held = 0;
    else if (!g_mustLift && (g_held += dt / 0.40f) >= 1.f) { g_held = 0, g_mustLift = true; return true; }
    prompt(i18n::tr(line), g_held);
    return false;
}
bool atEdge(const Vector3& at) { return at.z > kRoofZ - 1.f && std::fabs(rimAway(at)) < 2.4f; }  // up on the roof, near where it ends
void edgeTick(const Vector3& at) {  // told once
    if (g_chute || g_giving || g_warned || !atEdge(at)) return;
    g_warned = true;
    util::notify("You have no parachute on. They hang on the rack beside the lift");
}
void shield(const Ped& p, bool on) {
    if (g_fly.shield == on) return;
    g_fly.shield = on;
    if (!game::exists(p) || (!on && player::state().god)) return;  // God Mode keeps its own
    if (!on && noclip::active()) return ENTITY::SET_ENTITY_CAN_BE_DAMAGED(p, TRUE);  // Noclip takes back only the other one when it ends
    ENTITY::SET_ENTITY_INVINCIBLE(p, on);
    ENTITY::SET_ENTITY_CAN_BE_DAMAGED(p, !on);
}
void jump(const Ped& me) {  // off the open edge, on purpose: nothing holds you, nothing takes you back
    padBack();
    g_fly = Fly{};
    g_fly.on = true, g_fly.p = me, g_fly.from = util::now(), g_fly.top = game::coords(me).z, g_fly.gave = !g_chute;
    shield(me, true);
    if (yes(ENTITY::IS_ENTITY_IN_AIR(me))) {  // as above
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(me, FALSE, FALSE);
        ENTITY::SET_ENTITY_VELOCITY(me, v3(0, 0, -9.f));
    }
    util::log("skybase: jumped, %s", g_chute ? "with a parachute" : "without one: it is given in the air");
    if (!g_chute) giveChute(false), util::notify("No parachute? Here's one, already open");
    else util::notify("It opens by itself at 100 m if you don't");
}
void landed(const char* how);
void sellersGone();
void flyTick(double now, const Ped& me) {
    Fly& f = g_fly;
    if (!(me == f.p) || !alive(me)) return landed(alive(me) ? "another character" : "you went down");
    const double t = now - f.from;
    const Vector3 at = game::coords(me);
    const int s = chuteState(me);
    if (const double dt = now - f.wasAt; dt > 0.01) {  // how fast you go
        if (dt < 0.5) f.v = v3(float((at.x - f.was.x) / dt), float((at.y - f.was.y) / dt), float((at.z - f.was.z) / dt));
        f.was = at, f.wasAt = now;
    }
    if (s != f.last) util::log("skybase: parachute state %d after %.1f s at %.0f m", s, t, at.z), f.last = s;
    if (t > 2.5 && g_hall.hidden) hallBack();
    if (!g_made.empty() && (f.top - at.z > 160.f || t > 12.0)) parkedTake(), sellersGone(), roomGone();  // out of sight above you
    if (s == 1 || s == 2) f.opened = true;
    if (noclip::active() || game::vehicle().valid()) return landed("by another way");
    if (loadingScreen() && !teleport::busy() && t > 2.0) return landed("the game loaded");
    const bool air = yes(ENTITY::IS_ENTITY_IN_AIR(me)) || s == 1 || s == 2;
    if (t < 2.0 || air) f.calm = 0;
    else if (f.calm <= 0) f.calm = now;
    else if (now - f.calm > 0.8) {
        if (s < 0 && !yes(PED::IS_PED_SWIMMING(me)) && !yes(PED::IS_PED_RAGDOLL(me)) && !f.opened) TASK::CLEAR_PED_TASKS_IMMEDIATELY(me, FALSE, FALSE);  // a fall task left over
        if (const Vector3 r = toRoom(at); !g_made.empty() && r.z > -3.f && std::hypot(r.x, r.y) < 60.f) {  // on our own ramp or roof: you are simply back, and it stays under you
            util::log("skybase: down again on the base itself");
            shield(me, false), g_fly = Fly{};
            return;
        }
        return landed("landed");
    }
    if (!std::exchange(f.turned, true)) { const Vector3 mid = toWorld(v3(-9.f, -1.f, 0)); if (std::hypot(at.x - mid.x, at.y - mid.y) < 90.f) ENTITY::SET_ENTITY_HEADING(me, std::atan2(-(at.x - mid.x), at.y - mid.y)); }
    f.beside = t < 6.0 && s < 3 && air && !g_noDrift && drift(me, 13.f);  // beside the wall it only costs you the parachute: a press is kept until you are clear
    if (s == 0 && air) {  // the game's own button for it: its own answer to that is none when the parachute was only put into your inventory
        if (yes(PAD::IS_CONTROL_JUST_PRESSED(0, kDeploy))) f.asked = true;
        if (t > 0.6 && !g_giving && !f.beside && std::exchange(f.asked, false)) { ++f.pulls, f.next = now + 1.5, openChute(me); util::log("skybase: you open the parachute at %.0f m, %d on you", at.z, items::heldCount(me, kChuteItem)); return; }
    }
    if (f.pulls == 0 && s == 0 && t > 0.8 && air && ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(me, TRUE) < kOpensBy) f.next = now;  // no waiting for the next half second
    if (now < f.next || t < 0.4 || g_giving) return;
    f.next = now + 0.5;
    if (s == 1 || s == 2 || !air) return;
    if (f.gave && g_chute && !f.worn) { f.worn = true, f.next = now + 1.0; TASK::TASK_PARACHUTE(me, TRUE, FALSE); return; }  // the fall began before it was there: once more, now with it
    if (s < 0 && t < 5.0) { f.next = now + 1.0; TASK::TASK_PARACHUTE(me, TRUE, FALSE); return; }  // the free fall with it on your back
    const float high = ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(me, TRUE);
    if (high >= kOpensBy || (f.opened && high < 25.f)) return;
    f.next = now + 1.0;  // asked twice within half a second it starts all over
    const int on = items::heldCount(me, kChuteItem);
    if (f.pulls >= 1 && on == 0) { giveChute(false), f.next = now + 0.3; if (++f.pulls < 8) return; }  // spent at a wall: another one first
    if (++f.pulls % 2) openChute(me);  // this opens it at once out of the free fall; the other alone was not answered in 2 s
    else PED::FORCE_PED_TO_OPEN_PARACHUTE(me);
    if (f.pulls < 6) util::log("skybase: the parachute is pulled for you at %.0f m, state %d, %d on you", high, s, on);
}
