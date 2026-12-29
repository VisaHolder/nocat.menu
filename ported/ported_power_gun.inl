// The Gravity Gun. #included by ported_power.cpp, which names where it comes from.

// ---- LT grabs and carries what you look at, RT launches it, letting go of LT drops it (mouse: right and left button) ----
constexpr uint64_t kMove = 0xA3DF0FC3F6E71CA9ull;                                      // (entity, place, heading, false, 0, 0.0)
constexpr uint64_t kDynamic = 0x09931CBB0403BB8Cull, kWake = 0x0F1DF8CF8EFCEE52ull;    // (entity, BOOL), (entity)
constexpr uint64_t kKeepControl = 0xF863094301664992ull;                              // DISABLE_CONTROL_ACTION
constexpr float kNear = 5.f, kFar = 25.f, kCarMost = 50.f;                             // faster than that, cars go through the ground
bool& g_gun = *::sandbox::nocatGravGun();  // the switch on both pages
bool g_crush = true;
float g_gunSpeed = 60.f, g_gunReach = 100.f;
struct { Entity e; bool ped = false, car = false; float away = 0; } g_grab;
bool g_waitLt = false, g_rtWas = false;
double g_gunLook = 0;

// What was thrown, until it hits something.
struct Thrown { Entity e; Vector3 was{}; bool seen = false, hit = false; double from = 0, end = 0; int proofs = 0; float slow = 0; };
std::vector<Thrown> g_thrown;
int g_smashed = 0;

void ragdollFor(const Ped& p, const Ped& by, int least, int most) {
    TASK::CLEAR_PED_TASKS_IMMEDIATELY(p, FALSE, FALSE);
    PED::CLEAR_RAGDOLL_BLOCKING_FLAGS(p, 0x001FFFFF);
    tryCall(0xAA6EFD3E734DAAC3ull, p, FALSE);  // _SET_PED_TO_DISABLE_RAGDOLL
    PED::SET_PED_CAN_RAGDOLL(p, TRUE);
    PED::SET_PED_CAN_RAGDOLL_FROM_PLAYER_IMPACT(p, TRUE);
    tryCall(0x12D28EC456982957ull, p, TRUE);   // _SET_PED_RAGDOLL_ON_COLLISION
    alignas(16) uint32_t ask[32] = {0xDD91088Fu, uint32_t(least), uint32_t(most)};  // joaat("explosion"); who did it is at +0x70
    std::memcpy(&ask[28], &by, sizeof by);
    if (!game::nativeOk(0x54B629567F80CD9Aull)) return;
    if (yes(vh::invoke<BOOL>(0x54B629567F80CD9Aull, p, ask))) return;
    alignas(16) uint32_t plain[32] = {0xE7A8CDF1u, uint32_t(least), uint32_t(most)};  // joaat("script")
    vh::invoke<BOOL>(0x54B629567F80CD9Aull, p, plain);
}
void crumple(const Vehicle& v, float scale) {  // how much its body gives, and wheels that bend and come off
    tryCall(0xDD0FC4180A6C4582ull, v, FALSE);   // _SET_VEHICLE_DEFORMATION_DISABLED
    tryCall(0x900563B76B45FEF7ull, v, scale);   // _SET_VEHICLE_DEFORMATION_SCALE
    tryCall(0x62DC67671EB57C32ull, v, TRUE);    // SET_VEHICLE_CAN_DEFORM_WHEELS
    VEHICLE::SET_VEHICLE_WHEELS_CAN_BREAK(v, TRUE);
}
void push52(const Ped& me, const Vector3& at, float size, bool heard, float shake) { FIRE::ADD_OWNED_EXPLOSION(me, at, 52, size, heard ? TRUE : FALSE, TRUE, shake); }  // a burst of air: never a fire
void smash(const Ped& me, const Vehicle& v, const Vector3& at, float speed) {
    const Vector3 before = velocityOf(v), c = game::coords(v), ahead = ENTITY::GET_ENTITY_FORWARD_VECTOR(v);
    const Vector3 right = unit(v3(ahead.y, -ahead.x, 0)), rel = sub(at, c);
    const float lf = dot(rel, ahead), lr = dot(rel, right);
    crumple(v, 6.5f);
    // the windows nearest the hit
    const int w0 = lf > 0.55f ? 4 : lf < -0.65f ? 5 : lr < 0.f ? 0 : 1, w1 = w0 == 4 ? 0 : w0 == 5 ? 2 : w0 + 2;
    int gone = 0;
    for (const int w : {w0, w1, 6, 7, 0, 1, 2, 3}) {
        if (gone >= 4) break;
        if (yes(VEHICLE::IS_VEHICLE_WINDOW_INTACT(v, w))) { tryCall(0x6E20D1C36CF323AEull, v, w); ++gone; }  // SMASH_VEHICLE_WINDOW
    }
    // it's a crash, not a bomb: the engine and the tank stay whole. All three are 0 to 1
    if (VEHICLE::GET_VEHICLE_ENGINE_HEALTH(v) < 0.6f) VEHICLE::SET_VEHICLE_ENGINE_HEALTH(v, 0.6f);
    if (VEHICLE::GET_VEHICLE_PETROL_TANK_HEALTH(v) < 0.8f) VEHICLE::SET_VEHICLE_PETROL_TANK_HEALTH(v, 0.8f);
    const float body = VEHICLE::GET_VEHICLE_BODY_HEALTH(v);
    if (body > 0.3f) VEHICLE::SET_VEHICLE_BODY_HEALTH(v, std::max(0.3f, body - std::clamp((speed - 3.f) * 0.018f, 0.14f, 0.28f)));
    if (speed >= 6.5f) {  // a bonnet, boot or door comes off and a tyre bursts
        static uint32_t s_turn = 0;
        const uint32_t n = ++s_turn;
        VEHICLE::SET_VEHICLE_DOOR_BROKEN(v, lf > 0.5f ? 4 : lf < -0.55f ? 5 : (lr < 0.f ? 0 : 1) + ((n & 1u) ? 2 : 0), FALSE);
        VEHICLE::SET_VEHICLE_TYRE_BURST(v, int(n % 4u), FALSE, 1000.f);
    }
    const float crush = std::clamp(0.55f + speed * 0.028f, 0.68f, 1.05f);
    push52(me, at, crush, true, crush * 0.18f);
    push52(me, v3(at.x, at.y, at.z + 0.24f), crush * 0.68f, false, 0.f);
    const Vector3 after = velocityOf(v);
    const float most = std::max(len(before) + 3.5f, 34.f), l = len(after);
    if (l > most) ENTITY::SET_ENTITY_VELOCITY(v, mul(after, most / l));
    ++g_smashed;
}
void thrownBack(Thrown& t) {
    if (!game::exists(t.e)) return;
    tryCall(0x900563B76B45FEF7ull, t.e, 1.f);
    ENTITY::SET_ENTITY_PROOFS(t.e, t.proofs, FALSE);
}
void thrownTick(const Ped& me, double now, float dt) {
    for (size_t i = 0; i < g_thrown.size();) {
        Thrown& t = g_thrown[i];
        if (!game::exists(t.e) || now > t.end || t.e == g_grab.e) {
            thrownBack(t);
            g_thrown.erase(g_thrown.begin() + long(i));
            continue;
        }
        if (!t.hit) {
            const Vector3 v = velocityOf(t.e);
            const float age = float(now - t.from), speed = len(v);
            t.slow = speed < 1.6f ? t.slow + dt : 0.f;
            // a jolt that gravity can't explain
            if (t.seen && age > 0.1f && (v.z - t.was.z > 2.6f || std::hypot(v.x - t.was.x, v.y - t.was.y) > 5.f || t.was.z - 9.81f * dt - v.z > 6.f)) {
                const float hard = std::max(speed, len(t.was));  // how fast it came in
                if (hard > 4.5f) smash(me, t.e, add(game::coords(t.e), mul(unit(t.was), 1.05f)), hard);
                t.hit = true;
                t.end = now + 3.0;  // it may still roll on: soft for a moment longer, then as it was
            } else if (age > 0.25f && t.slow > 0.55f) t.hit = true, t.end = now;
            t.was = v;
            t.seen = true;
        }
        ++i;
    }
}
void drop() {
    if (game::exists(g_grab.e)) {
        ENTITY::SET_ENTITY_VELOCITY(g_grab.e, v3(0, 0, 0));
        if (g_grab.ped) ragdollFor(g_grab.e, game::me(), 800, 2500);  // else they'd stand in the air for a moment
    }
    g_grab = {};
}
void launch(const Ped& me, const Vector3& dir) {
    const Entity e = g_grab.e;
    const bool ped = g_grab.ped, car = g_grab.car;
    g_grab = {};
    Vector3 v = add(mul(dir, g_gunSpeed), v3(0, 0, 4.f));
    const float l = len(v);
    if (car && l > kCarMost) v = mul(v, kCarMost / l);
    if (ped) {
        if (!yes(PED::IS_PED_RAGDOLL(e))) ragdollFor(e, me, 3500, 7000);
        ENTITY::SET_ENTITY_VELOCITY(e, v);
        ENTITY::APPLY_FORCE_TO_ENTITY(e, 1, v, v3(0, 0, 0), 0, FALSE, TRUE, TRUE, FALSE, FALSE);
        return;
    }
    if (car && g_crush) {
        if (g_thrown.size() >= 16) { thrownBack(g_thrown.front()); g_thrown.erase(g_thrown.begin()); }
        Thrown t;
        for (size_t i = 0; i < g_thrown.size(); ++i) if (g_thrown[i].e == e) { thrownBack(g_thrown[i]); g_thrown.erase(g_thrown.begin() + long(i)); break; }
        t.e = e;
        t.from = util::now();
        t.end = t.from + 18.0;
        t.proofs = int(ENTITY::GET_ENTITY_PROOFS(e));
        ENTITY::SET_ENTITY_PROOFS(e, t.proofs | 2, FALSE);  // it doesn't burn
        crumple(e, 6.5f);
        g_thrown.push_back(t);
    }
    ENTITY::SET_ENTITY_VELOCITY(e, v);
    if (car && g_crush) {  // off centre, so it tumbles
        const Vector3 side = unit(v3(dir.y, -dir.x, 0));
        push52(me, add(game::coords(e), add(mul(side, 1.55f), v3(0, 0, -0.55f))), 0.58f, true, 0.12f);
    }
}
bool grabbable(const Entity& e) {
    if (!fair(e) || ::sandbox::nocatHeld(e)) return false;  // Telekinesis has it
    if (yes(ENTITY::IS_ENTITY_A_PED(e))) return nocat::loaded(toHandle(e)) && !nocat::lead(toHandle(e));
    if (!yes(ENTITY::IS_ENTITY_A_VEHICLE(e))) return yes(ENTITY::IS_ENTITY_AN_OBJECT(e));
    for (int seat = -1; seat < 3; ++seat) {  // nor the car your partner sits in
        const Ped p = VEHICLE::GET_PED_IN_VEHICLE_SEAT(e, seat);
        if (game::exists(p) && nocat::lead(toHandle(p))) return false;
    }
    return true;
}
void gunTick(const Ped& me, double now, float dt) {
    if (!g_thrown.empty()) thrownTick(me, now, dt);
    if (!g_gun && !g_grab.e.valid()) return;
    util::Pad pad;
    const bool ready = g_gun && !ui::isOpen() && !ui::textInputActive() && !ui::capturingKey() && !inCar(me) && !yes(ENTITY::IS_ENTITY_DEAD(me)) && !freecam::active() && !spooner::active() && !noclip::active();
    const bool have = ready && util::padState(&pad);
    bool lt = ready && ((have && pad.leftTrigger > (g_grab.e.valid() ? 40 : 90)) || ui::keyDown(VK_RBUTTON));
    bool rt = ready && ((have && pad.rightTrigger > 90) || ui::keyDown(VK_LBUTTON));
    const bool pressed = rt && !g_rtWas;
    g_rtWas = rt;
    static bool s_quiet = false;  // the gun in your hands stays silent while you carry, and until RT is up again after a launch
    if (g_grab.e.valid()) s_quiet = true;
    else if (!rt) s_quiet = false;
    if (s_quiet && ready) {
        PLAYER::DISABLE_PLAYER_FIRING(static_cast<Any>(game::player()), TRUE);
        for (const char* c : {"INPUT_ATTACK", "INPUT_ATTACK2", "INPUT_MELEE_ATTACK"}) tryCall(kKeepControl, 0, util::joaat(c), TRUE);
    }
    if (!lt) g_waitLt = false;
    const Vector3 cam = CAM::GET_GAMEPLAY_CAM_COORD(), dir = game::rotToDir(CAM::GET_GAMEPLAY_CAM_ROT(2)), mine = game::coords(me);
    if (g_grab.e.valid()) {
        if (!game::exists(g_grab.e)) { g_grab = {}; return; }
        if (pressed) { g_waitLt = true; return launch(me, dir); }
        if (!lt) return drop();
        const Vector3 to = add(cam, mul(dir, g_grab.away + game::dist(cam, mine)));  // the camera is behind you: the distance counts from you
        if (g_grab.ped) {  // carried directly: pushed along they'd get back on their feet
            tryCall(kMove, g_grab.e, to, game::heading(g_grab.e), FALSE, 0, 0.f);
            ENTITY::SET_ENTITY_VELOCITY(g_grab.e, v3(0, 0, 0));
        } else {           // pushed along, so it swings and bumps into things
            Vector3 v = mul(sub(to, game::coords(g_grab.e)), 8.f);
            if (const float l = len(v); l > 40.f) v = mul(v, 40.f / l);
            ENTITY::SET_ENTITY_VELOCITY(g_grab.e, v);
        }
        return;
    }
    if (!lt || g_waitLt || now < g_gunLook) return;
    g_gunLook = now + 0.12;
    Entity e;
    Vector3 at;
    if (!ray(cam, add(cam, mul(dir, g_gunReach + game::dist(cam, mine))), 31, me, &e, &at)) return;
    if (!grabbable(e)) return;
    if (yes(ENTITY::IS_ENTITY_A_PED(e)) && inCar(e)) {  // the car comes with them
        const Vehicle v = PED::GET_VEHICLE_PED_IS_USING(e, FALSE);
        if (!grabbable(v)) return;
        e = v;
    }
    g_grab.e = e;
    g_grab.ped = yes(ENTITY::IS_ENTITY_A_PED(e));
    g_grab.car = yes(ENTITY::IS_ENTITY_A_VEHICLE(e));
    g_grab.away = std::clamp(game::dist(game::coords(e), mine), kNear, kFar);
    if (!g_grab.ped) {
        tryCall(kDynamic, e, TRUE);
        tryCall(kWake, e);
    }
}
void gunBack() {
    if (g_grab.e.valid()) drop();
    for (Thrown& t : g_thrown) thrownBack(t);
    g_thrown.clear();
}
