// Steps, landings, blasts and near bullets in the controller: leonida-viva (leonida_sentidos.luau, leonida_piso.luau), XAndromedaXR, 1152397 (MIT).
bool g_steps = false, g_ticks = false;
int g_strength = 100;
std::atomic<int> g_shakes{0};
constexpr uint64_t kShake = 0xECA72F2AB74C7793ull, kMaterial = 0xCB8BC0376085ADD5ull, kVelocity = 0x95BE623A0D24F67Eull;

double g_shakeUntil = 0;
float g_shakeForce = 0;
void shake(double now, int ms, float force) {
    force = std::clamp(force * float(g_strength) / 100.f, 0.f, 255.f);
    if (force < 10.f || !ui::usingPad()) return;
    if (now < g_shakeUntil && force < g_shakeForce * 0.85f) return;  // never cuts a stronger one short
    g_shakeUntil = now + ms / 1000.0;
    g_shakeForce = force;
    PAD::SET_CONTROL_SHAKE(0, ms, int(force));
    ++g_shakes;
}

// How hard a step lands on each floor. The game answers with the floor's number: the names below, hashed.
enum Floor : uint8_t { kSand, kWetSand, kGrass, kDirt, kMud, kGravel, kWood, kMetal, kHard, kCarpet, kFloors };
constexpr float kFloorForce[kFloors] = {0.50f, 0.75f, 0.80f, 0.90f, 0.65f, 1.05f, 1.05f, 1.18f, 1.0f, 0.60f};
const std::unordered_map<uint32_t, uint8_t>& floors() {
    static const std::unordered_map<uint32_t, uint8_t> k = [] {
        std::unordered_map<uint32_t, uint8_t> m;
        const auto each = [](const char* list, auto&& f) { for (const std::string& s : util::split(list, ' ')) if (!s.empty()) f(s); };
        static const struct { Floor f; const char* names; } kFamilies[] = {  // the new floors' names have three parts: road_tarmac_old
            {kGrass, "terrain_grass terrain_leaves terrain_weeds terrain_hay"}, {kDirt, "terrain_dirt terrain_soil terrain_clay"},
            {kMud, "terrain_mud terrain_marsh terrain_swamp"}, {kGravel, "terrain_gravel terrain_rubble terrain_shell terrain_shells"},
            {kSand, "terrain_sand"}, {kWood, "wood_solid wood_hollow"}, {kMetal, "metal_solid metal_hollow"},
            {kHard, "road_tarmac road_concrete road_asphalt road_brick road_cobblestone terrain_rock terrain_stone terrain_coral ceramic_solid stone_solid"},
            {kCarpet, "carpet_solid carpet_hollow rubber_solid rubber_hollow"}};
        for (const auto& fam : kFamilies)
            each(fam.names, [&](const std::string& n) {
                m[util::joaat(n.c_str())] = fam.f;
                each("generic old new small medium large short long tall deep dry wet loose compact soft hard painted worn underwater", [&](const std::string& way) {
                    m[util::joaat((n + "_" + way).c_str())] = fam.f == kSand && (way == "wet" || way == "underwater") ? kWetSand : fam.f;
                });
            });
        static const struct { Floor f; const char* names; } kNames[] = {
            {kSand, "sand_loose sand_dry_deep sand_compact sand_track"}, {kWetSand, "sand_wet sand_wet_deep sand_underwater"},
            {kGrass, "grass grass_long grass_short grass_cropped hay leaves twigs bushes woodchips terrain_pine_needles"},
            {kDirt, "soil dirt_track dirt clay_hard clay_soft mud_hard"}, {kMud, "mud_soft mud_deep mud_pothole mud_underwater marsh marsh_deep"},
            {kGravel, "gravel_small gravel_large gravel_deep gravel_train_track rumble_strip"},
            {kWood, "wood_floorboard wood_plywood wood_solid_small wood_solid_medium wood_solid_large wood_solid_polished wood_floor_dusty wood_hollow_small wood_hollow_medium wood_hollow_large wood_chipboard wood_old_creaky wood_high_density wood_lattice laminate"},
            {kMetal, "metal_solid_small metal_solid_medium metal_solid_large metal_hollow_small metal_hollow_medium metal_hollow_large metal_chainlink_small metal_chainlink_large metal_corrugated_iron metal_grille metal_railing metal_duct metal_garage_door metal_manhole"},
            {kCarpet, "carpet_solid carpet_solid_dusty carpet_floorboard cloth rubber rubber_hollow"}};
        for (const auto& one : kNames) each(one.names, [&](const std::string& n) { m[util::joaat(n.c_str())] = one.f; });
        return m;
    }();
    return k;
}

struct Steps {
    Ped ped;
    int foot[2] = {-1, -1};
    bool feet = false, had[2] = {}, up[2] = {};
    Vector3 at[2] = {};
    float phase = 0, mass = 1.f, fall = 0;
    uint32_t material = 0;
    uint8_t floor = kHard;
    bool air = false, afoot = false, car = false, busy = false;  // busy: swimming, climbing or limp
    double look = 0, last = -9, floorAt = 0, slow = 0, shot = -9, blastAt = 0, blast = -9, bulletAt = 0;
    int count = 0;
} g_step;

void floorLook(const Ped& me, const Vector3& p) {
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(game::vec(p.x, p.y, p.z + 0.3f), game::vec(p.x, p.y, p.z - 1.8f), 1 + 16, me, 7);
    if (!h) return;
    alignas(16) uint64_t hit[4] = {}, end[4] = {}, normal[4] = {}, material[4] = {}, ent[4] = {};
    if (vh::invoke<uint32_t>(kMaterial, h, hit, end, normal, material, ent) != 2 || !(hit[0] & 0xFF)) return;
    g_step.material = uint32_t(material[0]);
    const auto it = floors().find(g_step.material);
    g_step.floor = it == floors().end() ? uint8_t(kHard) : it->second;
}
void stepped(double now, float v, float vz) {
    Steps& s = g_step;
    s.last = now;
    ++s.count;
    if (now - s.shot < 0.35) return;
    float f = (v > 4.6f ? 78.f : v > 2.3f ? 52.f : 27.f) * s.mass * kFloorForce[s.floor];
    if (vz < -0.8f) f *= 1.25f;  // down the stairs it lands harder
    else if (vz > 0.8f) f *= 0.9f;
    shake(now, v > 2.3f ? 38 : 30, f);
}
void stepsTick(double now, const Ped& me, float dt) {
    Steps& s = g_step;
    if (s.ped != me) { s = Steps{}; s.ped = me; }
    dt = std::clamp(dt, 0.001f, 0.1f);
    const Vector3 at = game::coords(me), vel = vh::invoke<Vector3>(kVelocity, Entity(me), FALSE);
    const float v = std::hypot(vel.x, vel.y);
    if (now >= s.look) {
        s.look = now + 0.1;
        s.car = inCar(me);
        s.afoot = !s.car && yes(PED::IS_PED_ON_FOOT(me));
        s.busy = yes(PED::IS_PED_SWIMMING(me)) || yes(PED::IS_PED_CLIMBING(me)) || yes(PED::IS_PED_RAGDOLL(me));
    }
    if (now >= s.slow) { s.slow = now + 0.6; s.mass = yes(PED::IS_PED_MALE(me)) ? 1.f : 0.74f; }
    if (yes(PED::IS_PED_SHOOTING(me))) s.shot = now;
    const bool air = !s.car && yes(ENTITY::IS_ENTITY_IN_AIR(me));

    if (now >= s.blastAt) {
        s.blastAt = now + 0.12;
        if (now - s.blast > 3.0 && yes(FIRE::IS_EXPLOSION_IN_SPHERE(-1, at, 14.f))) { s.blast = now; shake(now, 420, 220.f); }
    }
    if (now >= s.bulletAt && now - s.shot > 0.3 && !s.car) {
        s.bulletAt = now + 0.05;
        if (yes(MISC::IS_BULLET_IN_AREA(game::vec(at.x, at.y, at.z + 0.5f), 3.2f, FALSE))) { s.bulletAt = now + 0.25; shake(now, 55, 95.f); }
    }
    if (air && !s.busy) {
        if (!s.air) s.fall = 0;
        s.fall = std::min(s.fall, vel.z);
        s.air = true;
    } else if (s.air) {
        s.air = false;
        const float q = -s.fall;
        if (s.afoot && !s.busy && q > 2.2f) shake(now, int(55.f + std::min(q, 12.f) * 14.f), (q - 1.4f) * 24.f * s.mass);
    }

    if (!s.afoot || air || s.busy || v < 0.45f) { s.up[0] = s.up[1] = s.had[0] = s.had[1] = false; return; }
    if (now >= s.floorAt) { s.floorAt = now + 0.35; if (game::nativeOk(kMaterial)) floorLook(me, at); }
    if (s.foot[0] == -1) {
        s.foot[0] = vh::invoke<int>(0x41A551CEC0BD72F7ull, Entity(me), util::joaat("SKEL_L_Foot"));  // GET_PED_BONE_INDEX
        s.foot[1] = vh::invoke<int>(0x41A551CEC0BD72F7ull, Entity(me), util::joaat("SKEL_R_Foot"));
        s.feet = s.foot[0] >= 0 && s.foot[1] >= 0 && s.foot[0] != s.foot[1];
        if (s.foot[0] == -1) s.foot[0] = -2;
    }
    if (!s.feet) {  // without the feet: the steps someone takes at this speed
        s.phase += dt * (1.35f + 0.33f * std::min(v, 7.f));
        if (s.phase >= 1.f) { s.phase -= 1.f; stepped(now, v, vel.z); }
        return;
    }
    for (int i = 0; i < 2; ++i) {
        const Vector3 f = ENTITY::GET_WORLD_POSITION_OF_ENTITY_BONE(me, s.foot[i]);
        if (f.x == 0 && f.y == 0) { s.feet = false; return; }
        if (s.had[i]) {
            const float speed = std::hypot(f.x - s.at[i].x, f.y - s.at[i].y) / dt;
            if (speed > v * 1.25f + 0.2f) s.up[i] = true;  // swinging forward
            else if (s.up[i] && speed < v * 0.62f) {       // and down
                s.up[i] = false;
                if (now - s.last > 0.15) stepped(now, v, vel.z);
            }
        }
        s.at[i] = f;
        s.had[i] = true;
    }
}

void menuTick(double now) {  // a light tick for each row you move to
    static int s_page = -1, s_row = -1;
    if (!ui::isOpen()) { s_page = -1; return; }
    const int page = ui::currentMenu(), row = ui::selected();
    if (s_page >= 0 && (page != s_page || row != s_row) && ui::usingPad() && now >= g_shakeUntil) { PAD::SET_CONTROL_SHAKE(0, 18, 45); ++g_shakes; }
    s_page = page;
    s_row = row;
}
