// The skybase: the rack with the parachutes, the open edge, and the jump. Included by ported_skybase.cpp. The parachute is the game's own item, given as the
// Item Spawner gives it; the way down is the game's own free fall and canopy, as with Skydive.
constexpr uint32_t kChuteItem = 0x02874CE7u;  // "Parachute"
constexpr float kOpensBy = 220.f;             // it opens by itself at this height above the ground: it takes a good second, and you fall 55 m in one
bool g_chute = false, g_giving = false, g_warned = false, g_padKept = false, g_mustLift = true, g_atRack = false;
float g_held = 0;
struct Fly { bool on = false, opened = false, gave = false, shield = false; Ped p; double from = 0, next = 0, calm = 0; float top = 0; int last = -9; bool worn = false; int pulls = 0; } g_fly;
struct After { bool on = false; double until = 0; } g_after;  // down there: the way back to your car is kept for a while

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
    if (say) util::notify(g_chute ? "Parachute on. Jump where the railing ends" : "The game did not give the parachute: try again");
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
void padBack() { if (std::exchange(g_padKept, false)) pads::nocatWorldPad(0); }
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
    if (!down) g_held = 0, g_mustLift = false;
    else if (!g_mustLift && (g_held += dt / 0.40f) >= 1.f) { g_held = 0, g_mustLift = true; return true; }
    prompt(i18n::tr(line), g_held);
    return false;
}
bool atEdge(const Vector3& at, float before) { return at.x > kOpenX - 0.3f && at.x < kHalfX + 0.6f && at.y > kHalfY - before; }
void edgeTick(const Vector3& at) {  // told once
    if (g_chute || g_giving || g_warned || !atEdge(at, 2.2f)) return;
    g_warned = true;
    util::notify("You have no parachute on. They hang on the rack beside you");
}
void shield(const Ped& p, bool on) {
    if (g_fly.shield == on) return;
    g_fly.shield = on;
    if (!game::exists(p) || (!on && (player::state().god || noclip::active()))) return;  // God Mode and Noclip keep their own
    ENTITY::SET_ENTITY_INVINCIBLE(p, on);
    ENTITY::SET_ENTITY_CAN_BE_DAMAGED(p, !on);
}
void jump(const Ped& me) {  // off the open edge, on purpose: nothing holds you, nothing takes you back
    padBack();
    g_fly = Fly{};
    g_fly.on = true, g_fly.p = me, g_fly.from = util::now(), g_fly.top = game::coords(me).z, g_fly.gave = !g_chute;
    shield(me, true);
    util::log("skybase: jumped, %s", g_chute ? "with a parachute" : "without one: it is given in the air");
    if (!g_chute) giveChute(false), util::notify("No parachute? Here's one: open it in time, it opens by itself at 200 m");
    else util::notify("It opens by itself at 200 m if you don't");
}
void landed(const char* how);
void sellersGone();
void flyTick(double now, const Ped& me) {
    Fly& f = g_fly;
    if (!(me == f.p) || !alive(me)) return landed(alive(me) ? "another character" : "you went down");
    const double t = now - f.from;
    const Vector3 at = game::coords(me);
    const int s = chuteState(me);
    if (s != f.last) util::log("skybase: parachute state %d after %.1f s at %.0f m", s, t, at.z), f.last = s;
    if (!g_made.empty() && (f.top - at.z > 160.f || t > 12.0)) sellersGone(), roomGone();  // out of sight above you
    if (s == 1 || s == 2) f.opened = true;
    if (noclip::active() || game::vehicle().valid()) return landed("by another way");
    if (loadingScreen() && !teleport::busy() && t > 2.0) return landed("the game loaded");
    const bool air = yes(ENTITY::IS_ENTITY_IN_AIR(me)) || s == 1 || s == 2;
    if (t < 2.0 || air) f.calm = 0;
    else if (f.calm <= 0) f.calm = now;
    else if (now - f.calm > 0.8) {
        if (s < 0 && !yes(PED::IS_PED_SWIMMING(me)) && !yes(PED::IS_PED_RAGDOLL(me)) && !f.opened) TASK::CLEAR_PED_TASKS_IMMEDIATELY(me, FALSE, FALSE);  // a fall task left over
        return landed("landed");
    }
    if (now < f.next || t < 0.4 || g_giving) return;
    f.next = now + 0.5;
    if (s == 1 || s == 2 || !air) return;
    if (f.gave && g_chute && !f.worn) { f.worn = true, f.next = now + 1.0; TASK::TASK_PARACHUTE(me, TRUE, FALSE); return; }  // the fall began before it was there: once more, now with it
    if (s < 0 && t < 5.0) { f.next = now + 1.0; TASK::TASK_PARACHUTE(me, TRUE, FALSE); return; }  // the free fall with it on your back
    const float high = ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(me, TRUE);
    if (high >= kOpensBy) return;
    if (++f.pulls == 3 && s <= 0) TASK::TASK_PARACHUTE(me, TRUE, FALSE);  // it didn't answer twice
    PED::FORCE_PED_TO_OPEN_PARACHUTE(me);
    if (f.pulls < 6) util::log("skybase: the parachute is pulled for you at %.0f m, state %d", high, s);
}
