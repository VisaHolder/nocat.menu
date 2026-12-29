// The camera drone: XS-GTA6-PS5 (XyraL, 41f57da, MIT), menu/pages/misc/drone.cpp; the flight itself is sums::Drone. It starts where the camera is, you stay where you
// stand (frozen and unhurt), the streets around it stay loaded, and it bounces off what it flies into. Left out: bombs, acro flight, going there, the hum (we know no sound for it).
namespace drone {
bool g_want = false, g_boom = false;
int g_top = 20;
bool g_on = false;
int g_cam = 0;
sums::Drone g_d;
sums::Sticks g_s;
Ped g_me;
double g_away = 0, g_unhurt = 0, g_padTill = 0;
int g_hits = 0;
bool g_pad = true;  // the hints: what it was flown with last
float g_ahead = 99, g_least = 99;  // how far the nearest thing right ahead is, and was at its nearest
Vector3 at3(Vec v) { return game::vec(v.x, v.y, v.z); }
Vec of(const Vector3& v) { return {v.x, v.y, v.z}; }
bool bHeld() { util::Pad p{}; return (util::padState(&p) && (p.buttons & 0x2000)) || (!ui::textInputActive() && ui::keyDown(VK_BACK)); }
void place() {
    const sums::Eye e = g_d.eye();
    const float k = game::rotIsDegrees() ? sums::kDeg : 1.f;
    CAM::SET_CAM_COORD(g_cam, at3(e.at), FALSE);
    CAM::SET_CAM_ROT(g_cam, game::vec(e.pitch * k, e.roll * k, std::remainder(e.yaw, 6.2831853f) * k), 2, FALSE);
    STREAMING::SET_FOCUS_POS_AND_VEL(at3(e.at), at3(g_d.speed));
}
void stop() {
    g_want = false;
    if (!g_on) return;
    g_on = false;
    pic::g_cutBack = true;
    CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
    CAM::SET_CAM_ACTIVE(g_cam, FALSE);
    CAM::DESTROY_CAM(g_cam, FALSE);
    STREAMING::CLEAR_FOCUS();
    if (game::exists(g_me)) {
        if (!::player::state().freeze) ENTITY::FREEZE_ENTITY_POSITION(g_me, FALSE);
        if (!::player::state().god) ENTITY::SET_ENTITY_INVINCIBLE(g_me, FALSE);
    }
    g_cam = 0;
    g_me = Ped{};
    g_padTill = util::now() + 1.0;  // the button that ended it isn't the game's
}
bool start() {
    const Ped me = game::me();
    const char* why = modes::blocked();
    if (!why && modes::current()) why = "Not during a game mode";
    if (!why && yes(PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE))) why = "Get out of the vehicle first";
    if (!why && (yes(PED::IS_PED_SWIMMING(me)) || yes(ENTITY::IS_ENTITY_IN_AIR(me)) || yes(PED::IS_PED_RAGDOLL(me)))) why = "Stand on the ground first";
    if (!why && !gameCamera()) why = "Not while another camera has the picture";
    if (why) { util::notify("%s", why); return false; }
    const Vector3 c = CAM::GET_GAMEPLAY_CAM_COORD(), r = CAM::GET_GAMEPLAY_CAM_ROT(2), p = game::coords(me);
    const float k = game::rotIsDegrees() ? 1.f / sums::kDeg : 1.f;
    const int cam = CAM::CREATE_CAMERA_WITH_PARAMS(util::joaat("DEFAULT_SCRIPTED_CAMERA"), c, r, 60.f, TRUE, 2);
    if (!cam || cam == -1) { util::notify("The game gives no camera right now"); return false; }
    g_cam = cam;
    g_d.start(of(p), of(c), r.z * k, r.x * k, float(g_top));
    g_s = {};
    g_me = me;
    g_away = 0; g_hits = 0; g_unhurt = 0; g_ahead = g_least = 99;
    g_pad = ui::usingPad();
    CAM::SET_CAM_ACTIVE(cam, TRUE);
    CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
    ENTITY::FREEZE_ENTITY_POSITION(me, TRUE);
    g_on = true;
    place();
    ui::close();
    return true;
}
float stick(SHORT v) {  // past the dead zone and softer near the middle
    const float f = std::clamp(float(v) / 32767.f, -1.f, 1.f), a = std::max(0.f, (std::fabs(f) - 0.12f) / 0.88f);
    return std::copysign(a * (0.45f + 0.55f * a), f);
}
float key(int less, int more) { return (ui::keyDown(more) ? 1.f : 0.f) - (ui::keyDown(less) ? 1.f : 0.f); }
void hands() {
    g_s = {};  // the menu is open: it hovers
    if (ui::isOpen() || ui::textInputActive()) return;
    pads::block(VH_BLOCK_KEYBOARD);
    pads::keepCameraPad(true);
    util::Pad p{};
    if (util::padState(&p)) {
        g_s = {stick(p.lx), stick(p.ly), stick(p.rx), stick(p.ry), 0};
        g_s.up = float(p.rightTrigger > 20 ? p.rightTrigger : 0) / 255.f - float(p.leftTrigger > 20 ? p.leftTrigger : 0) / 255.f;
    }
    if (g_s.side || g_s.ahead || g_s.turn || g_s.look || g_s.up) g_pad = true;
    const auto add = [](float& v, float by) { if (by) g_pad = false; v = std::clamp(v + by, -1.f, 1.f); };
    add(g_s.side, key('A', 'D')); add(g_s.ahead, key('S', 'W')); add(g_s.turn, key(VK_LEFT, VK_RIGHT)); add(g_s.look, key(VK_DOWN, VK_UP)); add(g_s.up, key(VK_CONTROL, VK_SPACE));
}
// Moves it, and looks for what is in the way. False: it blew up.
bool fly(float dt) {
    const Vec from = g_d.at;
    g_d.top = float(g_top);
    if (!g_boom) {  // (one that explodes has to be able to hit something)
        sums::Drone::Feeler f[sums::Drone::kFeelers];
        const int n = g_d.feel(f);
        for (int i = 0; i < n; ++i) {
            Vector3 there, faces;
            const bool is = ray(at3(from), at3(from + f[i].way * f[i].reach), g_me, -1, 4, &there, &faces);
            const float away = is ? sums::length(of(there) - from) : 99.f;
            if (is) g_d.keepOff(f[i], away, of(faces), dt);
            if (i == 0) g_ahead = away, g_least = std::min(g_least, away);
        }
    }
    g_d.step(g_s, dt);
    const Vec way = g_d.at - from;
    if (sums::length(way) < 1e-4f) return true;
    const Vec to = g_d.at + sums::unit(way) * sums::Drone::kSize;
    Vector3 hit, wall;
    if (!ray(at3(from), at3(to), g_me, -1, 4, &hit, &wall)) return true;
    ++g_hits;
    const float fast = sums::length(g_d.speed);
    if (g_boom && fast > 4.f && game::dist(hit, game::coords(g_me)) > 15.f) {
        FIRE::ADD_EXPLOSION(hit, 0, 1.f, TRUE, FALSE, 0.5f);
        return false;
    }
    g_d.bounce(of(hit), of(wall), from);
    return true;
}
void tick(double now, float dt) {
    static bool s_b = false;
    if (g_padTill > now) { if (bHeld()) pads::keepCameraPad(true); else g_padTill = 0; }
    if (g_want && !g_on && !start()) { g_want = false; return; }
    if (!g_on) return;
    const bool b = bHeld(), hit = b && !s_b && !ui::isOpen();
    s_b = b;
    const Ped me = game::me();
    if (!g_want || hit) return stop();
    if (!(me == g_me) || !modes::alive(me) || modes::loading() || yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) || weatherfix::missionNow() == 1 || noclip::active() || freecam::active() || spooner::active() || teleport::busy()) return stop();
    if (now >= g_unhurt) { g_unhurt = now + 0.25; ENTITY::SET_ENTITY_INVINCIBLE(me, TRUE); ENTITY::FREEZE_ENTITY_POSITION(me, TRUE); }
    hands();
    if (!fly(dt)) return stop();
    place();
    // Somebody else took the picture for more than a second: it is theirs
    const Vector3 seen = CAM::GET_FINAL_RENDERED_CAM_COORD();
    g_away = game::dist(seen, at3(g_d.at)) > 10.f + sums::length(g_d.speed) ? g_away + dt : 0;
    if (g_away > 1.0) { util::log("drone: another camera has the picture"); stop(); }
}
void draw() {
    if (!g_on || ui::hidden() || ui::isOpen()) return;
    const float d = g_d.range();
    std::string title = util::fmt("Drone  %d m away  %d m up", int(std::lround(d)), int(std::lround(g_d.at.z - g_d.home.z)));
    if (d > sums::Drone::kRange * 0.95f) title = "Drone  End of its range";
    if (g_pad) nocat::gearhint::bar(title, {{"LEFT STICK", "Fly"}, {"RIGHT STICK", "Turn, look"}, {ui::padButtonName(ui::kPadRT) + " / " + ui::padButtonName(ui::kPadLT), "Up, down"}, {ui::padButtonName(0x2000), "Back"}});
    else nocat::gearhint::bar(title, {{"W A S D", "Fly"}, {"ARROWS", "Turn, look"}, {"SPACE / CTRL", "Up, down"}, {"BACKSPACE", "Back"}});
}
}  // namespace drone
