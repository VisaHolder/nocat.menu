// The skybase: the portals to the main places of the map, along the left end wall of the lower floor. Included by ported_skybase.cpp after the cars. The effect is
// the game's own Vice City portal, as the Portal Gun has it (portalfx.cpp, ours: the same two effects, the same turn, the same blue and purple); you walk in
// and stand there. Their names stand above them on a band of the game's own highway signs, pieces of the building. No pieces here: two running effects each, begun behind the black before you see the base and ended with it.
// They show their own swirl, not the far place: up here that place is not loaded, and the game draws the world from one place at a time.
//   portalsIn()   worker fiber, black, the walls are there: where the wall is, then until all of them run
//   portalTick()  step(), every frame: keeps them running
//   portalWalk()  step(), you are in the base on foot: true when you have gone into one
//   portalsGone() with everything else of ours (clean)
struct FarSpot { float x, y, z, heading; bool meant = false; };  // z a metre over the ground, 0: the ground is looked for; heading in radians, tried first; meant: chosen for what you see that way, so that way it stays
struct FarPlace { const char* name; FarSpot spots[2]; };  // the second when the first gives no good ground. From left to right as you look at them, the longest names nearest to the arrival: so all have room to be large
constexpr FarPlace kFar[] = {
    {"Port Gellhorn", {{-6524.5f, 3214.5f, 4.0f, 0.261f, true}, {-6521.1f, 4331.1f, 0.f, 0.f}}},  // the overgrown Ferris wheel of the old fairground; the main road's shops
    {"Mount Kalaga",  {{-3225.0f, 7036.2f, 172.4f, 0.f, true}, {-3200.0f, 6780.2f, 201.2f, 0.f}}},   // the lookout with the coin telescopes, the valley before you; the national park
    {"Vice Beach",    {{2154.6f, 362.3f, 2.9f, 0.05f}, {2023.9f, 337.8f, 0.f, 0.f}}},        // Ocean Beach, on the sand; the volleyball courts
    {"Key Lento",     {{-2283.0f, -5241.7f, 2.5f, -2.35f, true}, {-2941.0f, -6417.5f, 4.0f, -2.61f, true}}},  // out on the pier of The Rusty Anchor, the bar and its lighthouse before you; the big whale by US-1
    {"Downtown",      {{-236.0f, 192.1f, 2.0f, 1.571f, true}, {-637.6f, 371.8f, 2.9f, 4.52f}}},     // out on the marina's dock, the towers before you; by the Metro station
    {"Grassrivers",   {{-2704.0f, -4758.0f, 2.8f, -1.447f, true}, {-2670.7f, -4756.1f, 0.f, 0.f}}},  // before the visitor centre, its name and flags on the roof; under it
    {"Ambrosia",      {{-2799.5f, 4580.5f, 24.0f, 0.85f, true}, {-2787.8f, 4520.2f, 23.9f, 1.31f}}},  // the verge east of the road, both the Raceway Park gate and "Welcome to Ambrosia" before you; before the Big Day Motel
};
constexpr int kFarCount = int(std::size(kFar));
constexpr OwnArea portalArea() {
    for (const OwnArea& a : kOwnAreas) if (a.name[0] == 'p' && a.name[1] == 'o' && a.name[2] == 'r') return a;
    return {"portals", 18.6f, 21.9f, -4.f, 11.f, 0};
}
constexpr OwnArea kPortalArea = portalArea();
constexpr float kPortalHalf = 1.0f;          // half as wide and as high as you see it
constexpr float kPortalStep = (kPortalArea.y1 - kPortalArea.y0 - 2 * kPortalHalf - 0.2f) / float(kFarCount - 1);
static_assert(kPortalStep > 2 * kPortalHalf, "the portals would touch");
float g_portalWall = kPortalArea.x1;         // the wall's face, measured behind the black
float portalY(int i) { return kPortalArea.y1 - kPortalHalf - 0.1f - kPortalStep * float(i); }  // looking at the wall, +y is to the left
Vector3 portalMid(int i) { return v3(g_portalWall - 0.06f, portalY(i), kPortalArea.z + kPortalHalf + 0.03f); }

// ---- the effect: portalfx.cpp has places for five, all spoken for ----
constexpr uint32_t kPfxAsset = 0x0F7F0725u, kPfxRing = 0x9CEAD385u, kPfxVortex = 0x52E5FEABu, kPfxSize = 0xC052961Eu, kPfxOpen = 0x4C454EABu;
constexpr uint64_t kPfxAsk = 0x43F2B1700D4DCAC4ull, kPfxHave = 0x6EC70A299A448D0Dull, kPfxUse = 0x3DCB22ED5EF24F80ull, kPfxStart = 0x98DF1D7AC33CD18Cull;
constexpr float kPfxBlue[] = {0.12f, 0.55f, 2.2f}, kPfxPurple[] = {0.6f, 0.3f, 0.7f}, kPfxOwn[] = {1.f, 1.f, 1.f};
constexpr float kPfxRadius = 2.1f;           // metres at scale 1
struct Gate { int ring = 0, vortex = 0; double born = 0; bool tinted = false; } g_gates[kFarCount];
bool g_portalsOn = false;
int g_portalsAgain = 0;                      // begun once more while you were there: the lab wants 0
float g_ringNight = 0.5f, g_vortexNight = 0.5f;  // how strong at night, 1 by day. Not portalfx's 0.245 and 0.039: those are for an eye wide open in the dark, the base is lit and its exposure held (seen in ow5: the swirl was all but gone)
constexpr float kPurpleNight = 1.5f;       // the purple ones that much stronger at night: at the same strength they come out a quarter darker than the blue ones (measured in po3's pictures); by day both are alike
bool fxLives(int fx) { return fx > 0 && yes(GRAPHICS::DOES_PARTICLE_FX_LOOPED_EXIST(fx)); }
int gatesOpen() { int n = 0; for (const Gate& g : g_gates) n += fxLives(g.ring) && fxLives(g.vortex); return n; }
int gatesLeft() { int n = 0; for (const Gate& g : g_gates) n += fxLives(g.ring) + fxLives(g.vortex); return n; }
void portalsGone() {
    g_portalsOn = false;
    for (Gate& g : g_gates) {
        for (const int fx : {g.ring, g.vortex}) if (fxLives(fx)) GRAPHICS::STOP_PARTICLE_FX_LOOPED(fx, FALSE), GRAPHICS::REMOVE_PARTICLE_FX(fx, FALSE);
        g = Gate{};
    }
}
float portalStrength(float night) {  // at night the picture takes in up to twice as much light as by day: about half the strength looks the same
    const float t = float(CLOCK::GET_CLOCK_HOURS()) + float(CLOCK::GET_CLOCK_MINUTES()) / 60.f;
    return std::pow(night, 1.f - std::clamp(std::min((t - 5.5f) / 2.f, (20.f - t) / 2.f), 0.f, 1.f));
}
int gateFx(uint32_t effect, int i, float size, float open) {
    vh::invoke<void>(kPfxUse, int(kPfxAsset));
    // upright, its back to the wall: the effect's y points into it (portalfx: turned(right, up x right)), which is +x in the base's measure
    const float k = game::rotIsDegrees() ? 1.f : kDeg;
    const Vector3 turn = v3(0, 0, std::remainder(g_yaw - 90.f, 360.f) * k);
    const int fx = vh::invoke<int>(kPfxStart, int(effect), toWorld(portalMid(i)), turn, kPortalHalf / kPfxRadius, FALSE, FALSE, FALSE, TRUE, 0);
    if (fx <= 0) return 0;
    GRAPHICS::SET_PARTICLE_FX_LOOPED_EVOLUTION(fx, int(kPfxSize), size, FALSE);
    if (open > 0.f) GRAPHICS::SET_PARTICLE_FX_LOOPED_EVOLUTION(fx, int(kPfxOpen), open, FALSE);
    GRAPHICS::SET_PARTICLE_FX_LOOPED_FAR_CLIP_DIST(fx, 300.f);
    return fx;
}
void gatesKeep(double now) {
    for (int i = 0; i < kFarCount; ++i) {
        Gate& g = g_gates[i];
        const auto begin = [&](int* fx, uint32_t effect, float size, float open) {
            if (fxLives(*fx)) return;
            if (*fx && g_arrived) ++g_portalsAgain, util::log("skybase: the portal to %s had gone out and is begun again", kFar[i].name);
            *fx = gateFx(effect, i, size, open), g.tinted = false;
        };
        if (!fxLives(g.ring)) g.born = now;
        begin(&g.ring, kPfxRing, 0.1f, 0.f);
        if (now > g.born + 0.5) begin(&g.vortex, kPfxVortex, 0.8f, 1.f);  // half a second later, as it opens in the game
        const bool ring = fxLives(g.ring), vortex = fxLives(g.vortex);
        const float night = i % 2 ? kPurpleNight : 1.f;
        if (ring) GRAPHICS::SET_PARTICLE_FX_LOOPED_ALPHA(g.ring, portalStrength(std::min(1.f, g_ringNight * night)));
        if (vortex) GRAPHICS::SET_PARTICLE_FX_LOOPED_ALPHA(g.vortex, portalStrength(std::min(1.f, g_vortexNight * night)));
        if (!ring || !vortex) continue;
        if (!g.tinted) g.tinted = nocat::portalscene::allowTint() > 0;
        if (!g.tinted) continue;
        const bool blue = i % 2 == 0;
        const float* r = blue ? kPfxBlue : kPfxOwn, *v = blue ? kPfxBlue : kPfxPurple;
        GRAPHICS::SET_PARTICLE_FX_LOOPED_COLOUR(g.ring, r[0], r[1], r[2], FALSE), GRAPHICS::SET_PARTICLE_FX_LOOPED_COLOUR(g.vortex, v[0], v[1], v[2], FALSE);
    }
}
bool gatesTinted() { for (const Gate& g : g_gates) if (!g.tinted) return false; return true; }
bool portalsBegin() {  // the wall found, and they begin to open
    if (!kOwn || !game::nativeOk(kPfxStart)) return false;
    float face = kPortalArea.x1 + 1.f;
    for (int i = 0; i < kFarCount; ++i) {  // the nearest of what stands behind them: one straight row
        Vector3 at;
        const float x = kPortalArea.x1 - 1.6f, y = portalY(i), z = kPortalArea.z + 1.2f;
        if (game::ray(toWorld(v3(x, y, z)), toWorld(v3(x + 2.6f, y, z)), game::me(), false, &at, nullptr) == 1) face = std::min(face, toRoom(at).x);
    }
    const bool found = face <= kPortalArea.x1 + 0.9f;
    g_portalWall = found ? face : kPortalArea.x1;
    g_portalsAgain = 0, g_portalsOn = true;
    return found;
}
void portalsIn() {
    if (!kOwn || !game::nativeOk(kPfxStart)) return;
    const bool found = portalsBegin();
    const double t0 = util::now();
    while (util::now() - t0 < 4.0 && !g_cancel && !(gatesOpen() == kFarCount && gatesTinted())) beat(5.0), pause(0.05);
    util::log("skybase: %d of %d portals open after %.1f s, in their colours %d; the wall behind them %s at %.2f", gatesOpen(), kFarCount, util::now() - t0, gatesTinted(), found ? "is" : "was not found, taken to be", g_portalWall);
}

void portalTick(double now) {
    static double s_next = 0;
    if (now < s_next && s_next - now < 2.0) return;
    s_next = now + 0.1;
    if (!kOwn || !g_on) return;
    if (!yes(vh::invoke<BOOL>(kPfxHave, kPfxAsset))) { vh::invoke<void>(kPfxAsk, kPfxAsset); return; }  // from the first moment of the way up
    if (!g_portalsOn) return;
    if (g_made.empty()) return portalsGone();  // a jump: the base has gone above you
    if (!nearBy(game::coords(game::me()))) return;  // on your way: nothing is begun from afar
    s_next = now + (gatesOpen() == kFarCount && gatesTinted() ? 1.0 : 0.1);
    gatesKeep(now);
}

// ---- through one ----
bool g_portalArmed = false;
int g_portalTook = -1;            // the lab: the last one you went into
int g_portalSpot = -1;            // the lab: which of its two places it was
bool dryAt(const Vector3& g) {
    alignas(16) float h[4] = {};
    if (!game::nativeOk(0x5D9D3FC0230C96F5ull) || !yes(WATER::GET_WATER_HEIGHT_NO_WAVES(v3(g.x, g.y, g.z + 3.f), reinterpret_cast<Any>(h)))) return g.z > -0.5f;
    return !std::isfinite(h[0]) || h[0] < g.z + 0.05f || h[0] > g.z + 80.f;
}
bool onRoad(const Vector3& g) { return game::nativeOk(0x03AC94F6EDA40B54ull) && yes(PATHFIND::IS_POINT_ON_ROAD(g, Entity{})); }
bool under(float x, float y, float z, float up, float down, Vector3* at) { return game::ray(v3(x, y, z + up), v3(x, y, z - down), game::me(), false, at, nullptr) == 1; }
// Good to stand on: level, dry, the sky above it (or at least 4 m of room), not on a road, nothing within a step of you. near_: about that height.
bool goodGround(float x, float y, float near_, bool sky, Vector3* out) {
    Vector3 g, h;
    if (!under(x, y, near_, 1.6f, 1.6f, &g) || !dryAt(g) || onRoad(g)) return false;
    if (game::ray(v3(x, y, g.z + 0.3f), v3(x, y, g.z + (sky ? 60.f : 4.f)), game::me(), true, nullptr, nullptr) == 1) return false;
    for (int k = 0; k < 8; ++k) {
        const float a = float(k) * 0.7853982f, c = std::cos(a), s = std::sin(a);
        for (const float up : {0.45f, 1.2f}) if (game::ray(v3(x, y, g.z + up), v3(x + c * 1.3f, y + s * 1.3f, g.z + up), game::me(), true, nullptr, nullptr) == 1) return false;
        if (!(k & 1) && (!under(x + c * 0.7f, y + s * 0.7f, g.z, 0.6f, 0.6f, &h) || std::fabs(h.z - g.z) > 0.35f)) return false;
    }
    *out = g;
    return true;
}
bool standSpot(const Vector3& from, Vector3* out) {  // the nearest such place, up to 24 m round where you were put down
    for (const bool sky : {true, false}) for (const float r : {0.f, 1.5f, 3.f, 5.f, 7.5f, 10.f, 13.f, 16.f, 20.f, 24.f}) {
        for (int k = 0, n = r > 0.f ? 12 : 1; k < n; ++k) if (goodGround(from.x + r * std::cos(float(k) * 0.5235988f), from.y + r * std::sin(float(k) * 0.5235988f), from.z, sky, out)) return true;
        pause(0.001);
    }
    return false;
}
float freeAhead(const Vector3& g, float heading) {  // how far you see at eye height, 30 m at most
    Vector3 at;
    const Vector3 eye = v3(g.x, g.y, g.z + 1.5f), to = v3(g.x - std::sin(heading) * 30.f, g.y + std::cos(heading) * 30.f, g.z + 1.5f);
    return game::ray(eye, to, game::me(), true, &at, nullptr) == 1 ? game::dist(eye, at) : 30.f;
}
float openWay(const Vector3& g, float first) {  // the way you looked in the menu's own place when that is open, else the most open one
    float best = first, most = freeAhead(g, first);
    if (most >= 15.f) return first;
    for (int k = 0; k < 16; ++k) if (const float h = std::remainder(float(k) * 0.3926991f, 6.2831853f), d = freeAhead(g, h); d > most + 0.5f) best = h, most = d;
    return best;
}
bool landAt(const FarPlace& f, const FarSpot& s, bool fussy) {  // worker fiber, black; fussy: there is another place to try
    teleport::Request r;
    r.to = v3(s.x, s.y, s.z), r.mode = s.z > 0.f ? teleport::Mode::Exact : teleport::Mode::Ground;
    r.street = r.streetBelow = true, r.heading = true, r.headingRad = s.heading, r.remember = false, r.quiet = true, r.label = f.name;
    beat(16.0);
    const teleport::Result got = teleport::land(r);
    if (!got.ok || got.water || !alive(game::me())) { util::log("skybase: %s: no ground at %.0f, %.0f%s", f.name, s.x, s.y, got.water ? ": water" : ""); return false; }
    beat(8.0);
    const double t0 = util::now();
    const Ped me = game::me();
    const Vector3 put_ = game::coords(me);
    ENTITY::FREEZE_ENTITY_POSITION(me, TRUE);
    Vector3 g;
    bool ok = false;
    while (!(ok = standSpot(v3(put_.x, put_.y, put_.z - 1.f), &g)) && util::now() - t0 < 2.0) pause(0.2);  // walls and roofs can still come in
    if (!ok) { ENTITY::FREEZE_ENTITY_POSITION(me, FALSE); util::log("skybase: %s: nowhere good to stand round %.0f, %.0f, %.1f", f.name, put_.x, put_.y, put_.z); return false; }
    const bool meant = s.meant && std::hypot(g.x - s.x, g.y - s.y) < 2.5f && freeAhead(g, s.heading) > 3.f;
    const float h = meant ? s.heading : openWay(g, s.heading);
    if (const float free = freeAhead(g, h); fussy && !meant && free < 6.f && util::now() - t0 < 4.0) {  // a hedge or a wall before you whichever way you look
        ENTITY::FREEZE_ENTITY_POSITION(me, FALSE);
        util::log("skybase: %s: only %.0f m free at best round %.0f, %.0f: the other place", f.name, free, g.x, g.y);
        return false;
    }
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me, v3(g.x, g.y, g.z + 1.02f), FALSE, FALSE, FALSE, -1.0f);
    ENTITY::SET_ENTITY_HEADING(me, h);
    for (const double end = util::now() + 3.0; util::now() < end && !yes(ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(me));) pause(0.05);
    TASK::CLEAR_PED_TASKS_IMMEDIATELY(me, FALSE, FALSE);  // you were walking
    ENTITY::SET_ENTITY_VELOCITY(me, Vector3{});
    ENTITY::FREEZE_ENTITY_POSITION(me, FALSE);
    pause(std::max(0.8, 2.8 - (util::now() - t0)));  // longer than the teleport itself watches over you: its last way out would be the base, and that goes now
    while (teleport::busy() && util::now() - t0 < 8.0) pause(0.05);
    const Vector3 is = game::coords(me);
    const bool holds = alive(me) && std::fabs(is.z - g.z - 1.f) < 0.6f && std::hypot(is.x - g.x, is.y - g.y) < 2.f && !yes(ENTITY::IS_ENTITY_IN_AIR(me));
    util::log("skybase: %s: you stand at %.1f, %.1f, %.1f, %.1f m from where the menu put you down, %.0f m free before you: %s", f.name, is.x, is.y, is.z, std::hypot(g.x - put_.x, g.y - put_.y), freeAhead(g, h), holds ? "it holds" : "it does NOT hold");
    if (holds) nocat::lookAt(h, 0.f);
    return holds;
}
void clean();
void savesBack();
bool undo(std::string* why);
void portalClosed(const char* name) {  // as after a jump: everything as in any other minute of the game, your car safe at home and the way back to it kept
    clean();
    carToPlace();
    savesBack();
    g_guns.clear();
    g_fly = Fly{};
    g_on = g_going = g_leaving = g_died = g_down.on = false;
    ended();
    g_after = {true, util::now() + kKept, false};
    util::log("skybase: through the portal to %s: the base is closed, %d of its effects left", name, gatesLeft());
}
void portalJob(int i) {  // worker fiber
    const FarPlace& f = kFar[i];
    const double t0 = util::now();
    dark();
    parkedTake(), carToPlace();
    thinOut("through the portal"), pause(0.15);
    bool ok = false;
    for (int k = 0; k < 2 && !ok && !g_cancel; ++k) {
        if (k && util::now() - t0 > 12.0) break;  // the screen is never black for 40 s
        ok = landAt(f, f.spots[k], k == 0 && util::now() - t0 < 4.0);
        if (ok) g_portalSpot = k;
    }
    if (!ok || g_cancel) {  // the ordinary way back, to where you came from
        std::string why;
        undo(&why);
        return util::notify("%s can't be reached right now", f.name);
    }
    portalClosed(f.name);
    g_fade.in();
}
bool portalWalk(double now, const Ped& me, const Vector3& r) {
    static Vector3 s_was{};
    static double s_at = 0;
    const double dt = now - std::exchange(s_at, now);
    const Vector3 was = std::exchange(s_was, r);
    if (!g_portalsOn || !g_arrived || game::vehicle().valid()) return g_portalArmed = false;
    int in = -1;
    if (r.z < kPortalArea.z + 1.7f && g_portalWall - r.x < 0.85f) for (int i = 0; i < kFarCount; ++i) if (std::fabs(r.y - portalY(i)) < kPortalHalf * 0.8f && fxLives(g_gates[i].vortex)) in = i;
    if (in < 0) { g_portalArmed = true; return false; }
    const float pace = dt > 0.0 && dt < 0.3 ? float(r.x - was.x) / float(dt) : 0.f, side = dt > 0.0 ? std::fabs(float(r.y - was.y)) / float(dt) : 0.f;
    if (!g_portalArmed || pace < 0.25f || pace > 15.f || side > pace * 1.7f) return false;  // along the wall, or nearly: only passing by; faster: put there
    g_portalArmed = false;
    g_going = true, g_cancel = false, g_portalTook = in, g_portalSpot = -1;
    padBack();
    util::log("skybase: into the portal to %s", kFar[in].name);
    if (jobs::post("Portal", [in] { portalJob(in); })) return true;
    return g_going = false;
}
