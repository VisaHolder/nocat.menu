// Strike a pose anywhere, also on a roof or a car, and move it about. #included by ported_photo.cpp, which names where it comes from.
// The game's own scenario on a point of ours: you're held still there (no falling, no bumping), and once you've been moved the pose is set again at the new spot.
namespace poses {
struct Pose { uint32_t hash; uint8_t group; const char* name; };
const char* const kGroups[] = {"Standing", "Sitting", "Leaning", "Lying Down", "Phone and Photos", "Working Out"};
const Pose kPoses[] = {
#include "ported_photo_poses.inc"
};
constexpr float kFeet = 0.98f;  // from the middle of the body down to the feet
uint32_t g_playing = 0;
std::string g_name;
Entity g_point;
Ped g_held;
Vector3 g_at;        // where the feet are
float g_heading = 0;  // radians
uint64_t g_started = 0, g_repoint = 0, g_grace = 0, g_lost = 0;
bool g_running = false, g_moving = false, g_wasB = true;
int g_tries = 0;

float wrapRad(float a) { while (a > 3.14159265f) a -= 6.28318531f; while (a < -3.14159265f) a += 6.28318531f; return a; }
bool sane(const Vector3& v) { return std::isfinite(v.x + v.y + v.z) && !(std::fabs(v.x) < 40.f && std::fabs(v.y) < 40.f); }  // the map's middle: a place read wrong
bool scriptCam() { return util::now() - moves::g_shotAt < 0.5; }  // the freecam's own camera, not its no-clip fallback
bool allowed(const Ped& me) {
    return game::exists(me) && !yes(PED::IS_PED_DEAD_OR_DYING(me, TRUE)) && !yes(PED::IS_PED_IN_ANY_VEHICLE(me, TRUE, FALSE, FALSE)) && !noclip::active() && !spooner::active() &&
           (!freecam::active() || scriptCam());
}
void hold(const Ped& p, bool on) {
    if (!game::exists(p)) return;
    if (on) {
        ENTITY::FREEZE_ENTITY_POSITION(p, TRUE);
        ENTITY::SET_ENTITY_COLLISION(p, FALSE, FALSE, FALSE);
        PED::SET_PED_GRAVITY(p, FALSE);
        PED::SET_PED_CAN_RAGDOLL(p, FALSE);
        g_held = p;
        return;
    }
    if (!freecam::active() && !player::state().freeze) ENTITY::FREEZE_ENTITY_POSITION(p, FALSE);
    ENTITY::SET_ENTITY_COLLISION(p, TRUE, TRUE, FALSE);
    PED::SET_PED_GRAVITY(p, TRUE);
    if (!player::state().noRagdoll) PED::SET_PED_CAN_RAGDOLL(p, TRUE);
    g_held = Ped{};
}
void dropPoint(Entity& p) {
    if (p.valid() && yes(TASK::DOES_SCENARIO_POINT_EXIST(p))) { alignas(16) Entity e = p; TASK::_DELETE_SCENARIO_POINT(reinterpret_cast<Any>(&e)); }
    p = Entity{};
}
bool groundUnder(Vector3 p, float* z) {
    alignas(16) float gz[4] = {}, n[4] = {};
    p.z += 0.5f;
    if (!yes(MISC::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD(p, reinterpret_cast<Any>(gz), reinterpret_cast<Any>(n))) || !std::isfinite(gz[0])) return false;
    *z = gz[0];
    return true;
}
void put(const Ped& me, bool keep) { ENTITY::_SET_ENTITY_COORDS_AND_HEADING_NO_OFFSET(me, v3(g_at.x, g_at.y, g_at.z + kFeet), g_heading, keep, FALSE, 0.f); }
void stop() {
    if (!g_playing && !g_held.valid() && !g_point.valid()) return;
    const Ped p = g_held;
    if (game::exists(p)) {
        if (g_playing) TASK::CLEAR_PED_TASKS(p, FALSE, FALSE);
        const Vector3 c = game::coords(p);  // moved a little into the floor: up onto it, so you don't fall through
        float z = 0;
        if (sane(c) && groundUnder(v3(c.x, c.y, c.z + 0.5f), &z) && z > c.z - kFeet && z < c.z + 0.6f)
            ENTITY::_SET_ENTITY_COORDS_AND_HEADING_NO_OFFSET(p, v3(c.x, c.y, z + kFeet), ENTITY::GET_ENTITY_HEADING(p), TRUE, FALSE, 0.f);
        hold(p, false);
    }
    dropPoint(g_point);
    g_held = Ped{};
    g_playing = 0;
    g_started = g_repoint = g_grace = g_lost = 0;
    g_running = g_moving = false;
}
Entity point(uint32_t h) { return TASK::CREATE_SCENARIO_POINT_HASH(Entity{}, h, g_at, g_heading, 0, 0.f, FALSE); }
void use(const Ped& me) { TASK::TASK_USE_SCENARIO_POINT(me, g_point, 0, -1, FALSE, TRUE, 0, FALSE, 0.f, FALSE, FALSE); }  // for good, straight into it
bool play(uint32_t h, const std::string& name, bool stay = false) {  // stay: the same spot again
    const Ped me = game::me();
    if (!allowed(me)) { util::notify("Get out on foot first"); return false; }
    if (!stay) {
        const Vector3 p = game::coords(me);
        if (!sane(p)) { util::notify("Not right now"); return false; }
        if (!g_playing) {  // a new spot: where you stand. While a pose is on, the next one takes its place
            const float above = ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(me, FALSE);
            g_at = v3(p.x, p.y, p.z - (above >= 0.45f && above <= 1.35f ? above : kFeet));
            g_heading = ENTITY::GET_ENTITY_HEADING(me);
        }
    }
    if (g_playing) TASK::CLEAR_PED_TASKS_IMMEDIATELY(me, FALSE, FALSE);
    dropPoint(g_point);
    hold(me, true);
    put(me, false);
    g_point = point(h);
    if (!g_point.valid()) {
        stop();
        hold(me, false);
        util::notify("%s can't be played here", name.c_str());
        return false;
    }
    use(me);
    g_playing = h;
    g_name = name;
    g_started = GetTickCount64();
    g_running = false;
    g_repoint = g_lost = 0;
    g_tries = 1;
    return true;
}
void moved(const Ped& me) { put(me, true); g_repoint = GetTickCount64() + 400; }  // the task stays; the pose is set again once the moving rests
void onGround() {
    const Ped me = game::me();
    float z = 0;
    if (!g_playing) return util::notify("Pick a pose first");
    if (!groundUnder(v3(g_at.x, g_at.y, g_at.z + kFeet), &z)) return util::notify("There's nothing under you");
    g_at.z = z;
    moved(me);
}
void faceCamera() {
    if (!g_playing) return util::notify("Pick a pose first");
    Vector3 c = CAM::GET_FINAL_RENDERED_CAM_COORD();
    freecam::position(&c);
    const float dx = c.x - g_at.x, dy = c.y - g_at.y;
    if (dx * dx + dy * dy < 0.01f) return;
    g_heading = std::atan2(-dx, dy);
    moved(game::me());
}
void startMoving() {
    if (!g_playing) return util::notify("Pick a pose first");
    if (freecam::active()) return util::notify("Turn off the freecam first: it has the sticks");
    g_moving = true;
    g_wasB = true;
    ui::close();
}
float stick(SHORT v) { const float f = float(v) / 32767.f; return std::fabs(f) < 0.18f ? 0.f : f; }
void moveTick(const Ped& me) {
    if (!g_moving) return;
    if (freecam::active()) { g_moving = false; return; }
    if (ui::isOpen()) return;
    pads::block(VH_BLOCK_KEYBOARD);
    pads::keepCameraPad(false);  // the game keeps the right stick: it turns the camera
    float dt = MISC::GET_FRAME_TIME();
    if (!(dt > 0.0005f && dt < 0.2f)) dt = 0.016f;
    float fwd = 0, side = 0, up = 0, turn = 0, speed = 1.6f;
    util::Pad pad{};
    const bool has = util::padState(&pad);
    if (has) {
        fwd = stick(pad.ly);
        side = stick(pad.lx);
        up = float(pad.rightTrigger) / 255.f - float(pad.leftTrigger) / 255.f;
        if (std::fabs(up) < 0.08f) up = 0;
        turn = float((pad.buttons & 0x0100) != 0) - float((pad.buttons & 0x0200) != 0);
    }
    if (!ui::textInputActive()) {
        fwd += float(ui::keyDown('W')) - float(ui::keyDown('S'));
        side += float(ui::keyDown('D')) - float(ui::keyDown('A'));
        up += float(ui::keyDown(VK_SPACE)) - float(ui::keyDown(VK_CONTROL));
        turn += float(ui::keyDown('Q')) - float(ui::keyDown('E'));
        if (ui::keyDown(VK_SHIFT)) speed *= 3.f;
    }
    const bool b = (has && (pad.buttons & 0x2000)) || ui::keyDown(VK_BACK), done = b && !g_wasB;
    g_wasB = b;
    if (done) { g_moving = false; return; }
    if (fwd || side || up || turn) {
        const float yaw = moves::toDeg(CAM::GET_FINAL_RENDERED_CAM_ROT(2).z) * 0.01745329252f, s = std::sin(yaw), c = std::cos(yaw);
        g_at.x += (-s * std::clamp(fwd, -1.f, 1.f) + c * std::clamp(side, -1.f, 1.f)) * speed * dt;
        g_at.y += (c * std::clamp(fwd, -1.f, 1.f) + s * std::clamp(side, -1.f, 1.f)) * speed * dt;
        g_at.z += std::clamp(up, -1.f, 1.f) * speed * dt;
        g_heading = wrapRad(g_heading + std::clamp(turn, -1.f, 1.f) * 1.658f * dt);
        moved(me);
    }
    if (ui::hidden()) return;
    if (has) {
        static const char* const k[3][4] = {{"LEFT STICK", "RT / LT", "LB / RB", "B"}, {"LEFT STICK", "R2 / L2", "L1 / R1", "CIRCLE"}, {"LEFT STICK", "ZR / ZL", "L / R", "A"}};
        const auto& n = k[std::clamp(util::padFamily(), 0, 2)];
        nocat::gearhint::bar("Pose", {{n[0], "Move"}, {n[1], "Up, down"}, {n[2], "Turn"}, {n[3], "Done"}});
    } else nocat::gearhint::bar("Pose", {{"W A S D", "Move"}, {"SPACE / CTRL", "Up, down"}, {"Q / E", "Turn"}, {"BACKSPACE", "Done"}});
}
void tick(const Ped& me) {
    if (!g_playing) return;
    if (!(g_held == me) || !allowed(me) || yes(CAM::IS_SCREEN_FADED_OUT())) return stop();  // you're someone else now, dead, or somewhere new
    const uint64_t now = GetTickCount64();
    hold(me, true);
    moveTick(me);
    if (g_repoint && now >= g_repoint && !g_started) {
        g_repoint = 0;
        Entity old = g_point;
        const Entity fresh = point(g_playing);
        if (fresh.valid()) {
            g_point = fresh;
            use(me);
            dropPoint(old);
            g_grace = now + 2500;
            g_lost = 0;
        }
    }
    if (g_started) {
        if (now - g_started < 400) return;
        if (yes(PED::IS_PED_USING_ANY_SCENARIO(me, FALSE))) { g_started = 0; g_running = true; g_lost = 0; return; }
        if (g_tries == 1 && now - g_started >= 3500) {
            g_tries = 2;
            if (yes(TASK::DOES_SCENARIO_POINT_EXIST(g_point))) use(me);
            return;
        }
        if (now - g_started < 14000) return;
        util::notify("%s didn't start", g_name.c_str());
        return stop();
    }
    if (!g_running || g_repoint || now < g_grace) return;
    if (yes(PED::IS_PED_USING_ANY_SCENARIO(me, FALSE)) || yes(TASK::PED_HAS_USE_SCENARIO_TASK(me))) { g_lost = 0; return; }
    if (!g_lost) g_lost = now;
    else if (now - g_lost >= 200) play(g_playing, g_name, true);  // something knocked you out of it
}
}  // namespace poses
