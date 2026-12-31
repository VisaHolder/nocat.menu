// The skybase: the hall. Included by ported_skybase.cpp. It is one of the game's own places, a glass hall of two floors on top of a tower, with its own floors,
// glass, lights and lifts (kRealHall); what is put into it is one table (ported_skybase_base_data.inl, made by a script), which also holds every piece of the
// hall itself, for a copy of it up in the sky (kRealHall false). Its measure: x along the hall, y to the view, z up from the lower floor, in metres; the upper
// floor is at 4. Each piece is put down once, frozen; most are handed back to the game then, so that they take no place in its list of things of scripts.
//
// The real hall is only borrowed: what is switched off or hidden in it (hallClear) is put back by hallBack, whichever way you leave.
constexpr bool kRealHall = !kFloats;  // true: the real one on its tower; false: the copy, floating over the bay
struct Model { const char* name; Vector3 lo, hi; };  // its box as the game's files have it
constexpr float kDeg = 0.01745329252f;
enum Part { kBlock, kSlab, kRail, kFrame, kShort, kLong, kRack, kParts };
constexpr Model kModels[kParts] = {
    {"prop_am_wall_concrete_backdrop_01b", {-2.091f, -1.801f, 0.000f}, {2.090f, 0.001f, 4.186f}},
    {"prop_am_code_block_5x5", {-2.500f, -2.500f, 0.000f}, {2.500f, 2.500f, 0.100f}},
    {"prefab_am_railing_sidemount_01", {-2.557f, -0.047f, -0.604f}, {2.557f, 0.047f, 0.604f}},
    {"prop_am_light_track_strip_02a", {-2.285f, -1.207f, -0.890f}, {2.285f, 1.207f, 0.001f}},
    {"prop_am_light_under_cabinet_03a", {0.000f, -0.306f, -0.038f}, {0.079f, 0.305f, 0.038f}},
    {"prop_am_light_under_cabinet_03b", {0.000f, -0.460f, -0.038f}, {0.079f, 0.458f, 0.038f}},
    {"prop_am_parachute_rack_01a", {-0.504f, -0.515f, 0.000f}, {0.504f, 0.371f, 1.534f}},
};
#include "ported_skybase_goods.inl"
#include "ported_skybase_lounge.inl"
#include "ported_skybase_base_data.inl"
#include "ported_skybase_own_data.inl"
#include "ported_skybase_real.inl"
#include "ported_skybase_lounge2_parts.inl"
#include "ported_skybase_looks_plan.inl"
constexpr int kGoodsFrom = 100, kLoungeFrom = 200, kBaseFrom = 2000, kBaseCount = int(std::size(kBasePieces));
constexpr int kOwnFromPart = 4000;
constexpr int good(int g) { return kGoodsFrom + g; }
constexpr int lounge(int g) { return kLoungeFrom + g; }
const Model& model(int part) { return part >= kOwnFromPart ? kOwnModels[part - kOwnFromPart] : part >= kBaseFrom ? kBaseModels[part - kBaseFrom] : part >= kLooksFrom ? looksModel(part) : part >= kParts2From ? model2(part - kParts2From) : part >= kLoungeFrom ? kLounge[part - kLoungeFrom] : part >= kGoodsFrom ? kGoods[part - kGoodsFrom] : kModels[part]; }
constexpr float kUp = kOwn ? kOwnUp : 4.0f, kHigh = 4.10f;       // the upper floor; the height of a room
constexpr float kStandX = kOwn ? 0.f : 18.0f, kStandY = kOwn ? 9.6f : 2.0f, kStandYaw = kOwn ? 180.f : 101.6f;  // where you arrive: on the black road under the big opening, the name before you
constexpr float kBrim[][3] = {  // both floors' edge: x, the shops' side y, the view side y
    {-24.f, -13.4f, 0.4f}, {-20.f, -14.6f, 0.4f}, {-19.f, -14.9f, 13.6f}, {-16.f, -15.6f, 13.4f}, {-12.f, -16.2f, 11.8f}, {-8.f, -16.6f, 12.2f}, {-4.f, -16.8f, 12.2f}, {0.f, -16.6f, 12.4f}, {4.f, -16.2f, 13.2f}, {8.f, -15.5f, 14.5f},
    {12.f, -14.6f, 16.6f}, {16.f, -13.3f, 18.9f}, {20.f, -11.6f, 20.8f}, {24.f, -9.7f, 21.7f}, {28.f, -7.3f, 21.6f}, {32.f, -4.8f, 19.9f}, {36.f, -1.0f, 16.2f}, {38.f, 2.7f, 12.9f}, {38.8f, 6.f, 9.f}};
bool inHall(const Vector3& r) {
    if (kOwn) return r.z > -0.6f && r.z < kOwnRoof - 0.6f && std::fabs(r.x) < 22.4f && r.y > -12.9f && r.y < 12.5f;
    if (r.z < -0.6f || r.z > 7.9f) return false;
    for (size_t i = 0; i + 1 < std::size(kBrim); ++i) {
        const float* a = kBrim[i], *b = kBrim[i + 1];
        if (r.x < a[0] || r.x > b[0]) continue;
        const float k = (r.x - a[0]) / (b[0] - a[0]);
        return r.y > a[1] + (b[1] - a[1]) * k - 0.4f && r.y < a[2] + (b[2] - a[2]) * k + 0.4f;
    }
    return false;
}
// The roof of the tower: its deck, the round helicopter pad above it, and what stands there for the lift (roof() in base.py): two doors, you come out before them.
constexpr float kTowerRoof = 35.0f, kRoofZ = kRealHall ? kTowerRoof : kOwn ? kOwnRoof : 8.05f, kPadZ = kRealHall ? 40.7f : kRoofZ, kRoofDoors[2] = {1.20f, 9.0f};
constexpr float kChutesAt[3] = {kOwn ? 17.5f : 5.6f, kOwn ? -4.87f : 10.3f, kOwn ? 180.f : 0.f};  // the rack with the parachutes: x, y, turn
float floorOf(float z) { if (kOwn) return z < 4.f ? 0.f : z < kOwnRoof - 1.f ? kUp : kRoofZ; return z < 3.f ? 0.f : z < (kRealHall ? 12.f : 7.4f) ? kUp : z < kPadZ - 1.f ? kRoofZ : kPadZ; }  // which floor somebody at that height is on
enum Look { kPlain, kWhite, kPurple, kLine, kSpot, kAmber, kViolet, kWarm, kDayPanel, kLampFirst = 32 };  // from kLampFirst on: the lamps of the table, kLampKinds
struct Piece { int part; Vector3 mid, turn; Look look; bool solid; uint8_t tint = 0; bool lent = false, unseen = false; uint8_t zone = 0; bool must = false; };  // zone: see zoneOut. The middle of its box; pitch, roll, yaw in degrees
constexpr uint8_t kZoneUp = 8;
struct Made { Object o; int piece = 0; bool lent = false; };  // lent: handed back to the game; it stays while you are near
std::vector<Piece> g_plan;
size_t g_lateFrom = 0;                         // from here on what comes in while you are there already
std::vector<Made> g_made;
Vector3 g_base = kRealHall ? Vector3{-5.0875f, -937.0117f, 163.3378f, 0.f} : Vector3{1550.f, 350.f, 800.f, 0.f};  // the measure's zero
float g_yaw = kRealHall ? 90.f : 180.f;

Vector3 v3(float x, float y, float z) { return game::vec(x, y, z); }
Vector3 spin(const Vector3& p, const Vector3& turn) {  // roll, then pitch, then yaw: the game's order 2
    const float cx = std::cos(turn.x * kDeg), sx = std::sin(turn.x * kDeg), cy = std::cos(turn.y * kDeg), sy = std::sin(turn.y * kDeg), cz = std::cos(turn.z * kDeg), sz = std::sin(turn.z * kDeg);
    const Vector3 a = v3(p.x * cy + p.z * sy, p.y, -p.x * sy + p.z * cy), b = v3(a.x, a.y * cx - a.z * sx, a.y * sx + a.z * cx);
    return v3(b.x * cz - b.y * sz, b.x * sz + b.y * cz, b.z);
}
Vector3 toWorld(const Vector3& p) { const Vector3 r = spin(p, v3(0, 0, g_yaw)); return v3(g_base.x + r.x, g_base.y + r.y, g_base.z + r.z); }
Vector3 toRoom(const Vector3& p) { return spin(v3(p.x - g_base.x, p.y - g_base.y, p.z - g_base.z), v3(0, 0, -g_yaw)); }
float facing(float yaw) { return std::remainder((g_yaw + yaw) * kDeg, 6.2831853f); }  // a heading as the game takes it

// ---- lines of light ----
// A bar of light on a surface; out: where it shines to, 0 to the right, 90 to the front, 180 to the left.
void bar(int part, const Vector3& mid, float out, bool upright, Look look) { g_plan.push_back({part, mid, v3(upright ? 90.f : 0.f, 0, out), look, false}); }
constexpr float kBarLong = 0.918f;
// Names, drawn with bars of two lengths, 7.5 cm thick, as letters of one height; every corner is a clean overlap. No letter with a half-high stroke (s, z).
void sign(const char* word, const Vector3& at, float yaw, bool tall) {  // at: the middle of its foot on the wall; yaw 0: read by somebody who looks at -y
    const float midX = 0.f, wall = 0.f, foot = 0.f;
    const size_t first = g_plan.size();
    constexpr float t = 0.0752f, L = 0.919f, S = 0.611f, gap = 0.22f, in = t / 2;
    const auto wide = [](char c) { return c == '.' || c == 'i' || c == 'l' ? t : c == 'm' || c == 'w' ? 2 * S - t : c == 't' ? 0.76f : S; };
    float all = gap * float(strlen(word) - 1);
    for (const char* c = word; *c; ++c) all += wide(*c);
    float x = midX + all * 0.5f;  // you read it from inside, looking at -y: to the right is -x
    const auto up = [&](int part, float at, float mid) { bar(part, v3(x - at, wall + 0.0425f, foot + mid), 90, true, kWhite); };
    const auto flat = [&](int part, float at, float mid) { bar(part, v3(x - at, wall + 0.0395f, foot + mid), 90, false, kWhite); };
    const auto dot = [&](float mid) { g_plan.push_back({kShort, v3(x - in, wall + 0.079f - 0.3055f, foot + mid), v3(0, 0, 0), kWhite, false}); };  // its end, looking out of the wall
    for (const char* q = word; *q; x -= wide(*q) + gap, ++q) {
        const float w = wide(*q);
        const auto left = [&] { up(kLong, in, L / 2); };
        const auto right = [&] { up(kLong, w - in, L / 2); };
        const auto top = [&] { flat(kShort, S / 2, L - in); };
        const auto foot_ = [&] { flat(kShort, S / 2, in); };
        switch (*q) {
            case 'n': left(), right(), top(); break;
            case 'u': left(), right(), foot_(); break;
            case 'o': left(), right(), foot_(), top(); break;
            case 'c': left(), foot_(), top(); break;
            case 'a': up(kShort, in, S / 2), right(), foot_(), flat(kShort, S / 2, S - in), top(); break;
            case 'e': left(), up(kShort, w - in, L - S / 2), foot_(), flat(kShort, S / 2, L - S + in), top(); break;
            case 'm': left(), up(kLong, w / 2, L / 2), right(), top(), flat(kShort, w - S / 2, L - in); break;
            case 'w': left(), up(kLong, w / 2, L / 2), right(), foot_(), flat(kShort, w - S / 2, in); break;
            case 'h': left(), up(kShort, w - in, S / 2), flat(kShort, S / 2, S - in); break;
            case 'd': right(), up(kShort, in, S / 2), foot_(), flat(kShort, S / 2, S - in); break;
            case 'p': left(), up(kShort, w - in, L - S / 2), top(), flat(kShort, S / 2, L - S + in); break;
            case 'g': right(), up(kShort, in, L - S / 2), top(), foot_(), flat(kShort, S / 2, L - S + in); break;
            case 'r': left(), flat(kShort, S / 2, L - in); break;
            case 'l': left(); break;
            case 'i': up(kShort, in, S / 2), dot(L - in); break;
            case 't': up(kLong, 0.15f + in, L / 2); if (tall) up(kShort, 0.15f + in, 1.30f - S / 2); flat(kShort, S / 2, tall ? L - in : S), flat(kShort, 0.15f + S / 2, in); break;
            case '.': dot(in); break;
        }
    }
    for (size_t i = first; i < g_plan.size(); ++i) { Piece& p = g_plan[i]; const Vector3 r = spin(p.mid, v3(0, 0, yaw)); p.mid = v3(at.x + r.x, at.y + r.y, at.z + r.z), p.turn.z += yaw; }
}
void stand(int part, float x, float y, float yaw, float foot = 0.f, bool solid = true, Look look = kPlain) {  // on the floor, or on something foot high
    const Model& m = model(part);
    g_plan.push_back({part, v3(x, y, foot + (m.hi.z - m.lo.z) / 2), v3(0, 0, yaw), look, solid});
}
void spotAt(float x, float y, float z = 3.27f) { g_plan.push_back({lounge(kSpotLight), v3(x, y, z), v3(0, 0, 0), kSpot, false}); }
// Along the light stone wall behind the bar, across from the lifts: the lockers, the ammo crate, and the barber's corner (ported_skybase_looks_data.inl).
constexpr Vector3 kStoneAt = {kOwn ? 20.9f : -9.50f, kOwn ? -5.42f : 6.47f, 0.f, 0.f};
constexpr float kStoneYaw = kOwn ? 180.f : 173.f;   // what stands with its back to it
Vector3 stoneAt(float along, float out, float z) { const float t = kOwn ? 0.f : 7.f, c = std::cos(t * kDeg), s = std::sin(t * kDeg); return v3(kStoneAt.x - along * c + out * s, kStoneAt.y + along * s + out * c, z); }
constexpr float kLockerAt = 1.05f, kAmmoAt = 2.35f;  // along it
void stores() {
    for (const float s : {-1.f, 1.f}) { const Vector3 p = stoneAt(kLockerAt + s * 0.36f, 0.28f, 0); stand(lounge(kLockers), p.x, p.y, kStoneYaw); }
    const Vector3 a = stoneAt(kAmmoAt, 0.36f, 0);
    stand(lounge(kAmmoCrate), a.x, a.y, kStoneYaw), stand(lounge(kAmmoBoxes), a.x, a.y, kStoneYaw, 0.505f, false);
    stand(kRack, kChutesAt[0], kChutesAt[1], kChutesAt[2], kOwn ? 0.f : kRoofZ);
    const Vector3 l = stoneAt(kLockerAt, 1.3f, 0), m = stoneAt(kAmmoAt, 1.3f, 0);
    spotAt(l.x, l.y), spotAt(m.x, m.y);
}
#include "ported_skybase_range.inl"
#include "ported_skybase_looks_place.inl"
void plan() {
    g_plan.clear();
    beamsIn();
    if (kOwn) {  // our own building: one table, all of it before you see it, nothing swapped after that
        const auto own = [](bool firm) {
            for (const BasePiece& p : kOwnPieces) if (firm == bool(p.flags & 1))
                g_plan.push_back({kOwnFromPart + p.part, v3(p.x, p.y, p.z), v3(p.pitch, p.roll, p.yaw), kPlain, !(p.flags & 4), p.tint, !firm, bool(p.flags & 2), 0, true});
        };
        own(true);
        g_lateFrom = g_plan.size();
        own(false);
        stores(), loungePlan();
        if (kOwnShops) looksPlan();
        for (Piece& p : g_plan) if (p.part < kOwnFromPart) {
            p.must = true, p.zone = 0;
            const int two = p.part - kParts2From;  // the balls, the cue and the pad are moved: those stay ours too
            if (!p.solid && !(two >= kBall0 && two < kBall0 + 16) && two != kCue && two != kCalPad) p.lent = true;
        }
        util::log("skybase: our own building: %zu pieces are planned, %zu of them stay ours", g_plan.size(), size_t(std::count_if(g_plan.begin(), g_plan.end(), [](const Piece& p) { return !p.lent; })));
        return;
    }
    const auto base = [](bool firm) {
        for (const BasePiece& p : kBasePieces) if (!(kRealHall && (p.flags & 8)) && firm == bool(p.flags & 1)) {
            const bool lamp = p.flags & 16;
            if (lamp && p.tint < kLampsOnly && beamsOn()) continue;  // drawn instead: kBaseLamps
            const bool top = !kRealHall && (p.z > 20.f || (p.z > 7.8f && (p.flags & 8) && !strncmp(kBaseModels[p.part].name, "prop_am_code", 12)));
            g_plan.push_back({kBaseFrom + p.part, v3(p.x, p.y, p.z > 20.f ? p.z - kTowerRoof + kRoofZ : p.z), v3(p.pitch, p.roll, p.yaw), lamp && !(p.tint == kLampsOnly && beamsOn()) ? Look(kLampFirst + p.tint) : kPlain, !(p.flags & 4), uint8_t(p.flags & 16 ? 0 : p.tint), !firm, bool(p.flags & 2), top ? kZoneUp : uint8_t(p.flags >> 5), &p - kBasePieces < kBaseMust});
        }
    };
    base(true);
    stores(), loungePlan(), looksPlan();
    sign("nocat.menu", v3(8.24f, -0.42f, 3.28f), -64.5f, true);  // on the edge of the upper floor, towards the big opening
    rangePlan();  // up on the roof
    g_lateFrom = g_plan.size();
    base(false);
    if (!kRealHall) for (Piece& p : g_plan) if (!p.lent) {  // up there the hall itself needs the game's 400 places: only what you stand on stays ours, and the counters
        const char* n = model(p.part).name;
        if (!p.solid || strstr(n, "wall_") || p.look != kPlain) p.lent = p.must = true;
    }
    util::log("skybase: %zu pieces are planned, %zu of them stay ours", g_plan.size(), size_t(std::count_if(g_plan.begin(), g_plan.end(), [](const Piece& p) { return !p.lent; })));
}
bool colour(const Entity& e, int r, int g, int b) { constexpr uint64_t k = 0x9DD690B6913D5986ull; return game::nativeOk(k) && yes(vh::invoke<BOOL>(k, e, r, g, b)); }
void strength(const Entity& e, float s) { constexpr uint64_t k = 0x53A80D1BF83F0785ull; if (game::nativeOk(k)) vh::invoke<void>(k, e, s); }
// One prop: its box's middle to `mid`, turned. How far off it came out is measured with the game's own sums, and put right once.
void settle(const Object& o, const Model& m, const Vector3& mid, const Vector3& turn, float* off_);
bool put(const Model& m, const Vector3& mid, const Vector3& turn, Object* out, float* off_) {
    const uint64_t key = util::modelKey(m.name);
    const Vector3 c = v3((m.lo.x + m.hi.x) / 2, (m.lo.y + m.hi.y) / 2, (m.lo.z + m.hi.z) / 2);
    const Vector3 w = spin(c, turn), at = v3(mid.x - w.x, mid.y - w.y, mid.z - w.z);
    Object o;
    if (!game::createObject(key, at, &o) || !game::exists(o)) return false;
    settle(o, m, mid, turn, off_);
    *out = o;
    return true;
}
void settle(const Object& o, const Model& m, const Vector3& mid, const Vector3& turn, float* off_) {
    const Vector3 c = v3((m.lo.x + m.hi.x) / 2, (m.lo.y + m.hi.y) / 2, (m.lo.z + m.hi.z) / 2);
    const Vector3 w = spin(c, turn), at = v3(mid.x - w.x, mid.y - w.y, mid.z - w.z);
    ENTITY::FREEZE_ENTITY_POSITION(o, TRUE);
    const float k = game::rotIsDegrees() ? 1.f : kDeg;
    const auto deg = [](float d) { return std::remainder(d, 360.f); };
    ENTITY::SET_ENTITY_ROTATION(o, v3(deg(turn.x) * k, deg(turn.y) * k, deg(turn.z) * k), 2, TRUE);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(o, at, FALSE, FALSE, FALSE, -1.0f);
    const Vector3 is = game::offset(o, c.x, c.y, c.z);
    float d = game::dist(is, mid);
    if (d > 0.004f && d < 12.f) {
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(o, v3(at.x + mid.x - is.x, at.y + mid.y - is.y, at.z + mid.z - is.z), FALSE, FALSE, FALSE, -1.0f);
        d = game::dist(game::offset(o, c.x, c.y, c.z), mid);
    }
    if (off_) {  // the corner too: the turn itself
        const Vector3 wc = spin(m.hi, turn), wm = spin(c, turn);
        *off_ = std::max(d, game::dist(game::offset(o, m.hi.x, m.hi.y, m.hi.z), v3(mid.x + wc.x - wm.x, mid.y + wc.y - wm.y, mid.z + wc.z - wm.z)));
    }
}
// What each kind of light gives. The native sets the strength as it stands in the game's files, it doesn't multiply: 1 is as good as off. 0: as the file has it.
// By day the eye is set to the sky, and the room needs several times as much; that is changed once at dawn and once at dusk.
struct Shine { int r, g, b; float night, day; };
float g_dayLight = 12.f;
bool g_byDay = false;
float g_lampTimes = 1.f;  // the lab tries others
Shine shineOf(Look look) {
    if (look >= kLampFirst) { const LampKind& l = kLampKinds[look - kLampFirst]; return {l.r, l.g, l.b, std::max(0.01f, l.night * g_lampTimes), std::max(0.01f, l.day * g_lampTimes)}; }
    switch (look) {
        case kWhite: return {255, 248, 240, 70.f, 300.f};
        case kLine: return {255, 226, 198, 1500.f, 2240.f};
        case kSpot: return {255, 214, 170, 1370.f, 1370.f * g_dayLight};
        case kPurple: return {90, 10, 255, 60.f, 900.f};
        case kViolet: return {90, 10, 255, 60.f, 900.f};
        case kAmber: return {255, 80, 0, 60.f, 900.f};
        case kDayPanel: return {255, 232, 208, 40.f, 500.f * g_dayLight};  // the long lines are dark by day whatever they are set to; these are not
        case kWarm: return {255, 190, 120, 0.f, 0.f};
        default: return {0, 0, 0, 0.f, 0.f};
    }
}
void shine(const Object& o, Look look) {
    if (look == kPlain) return;
    const Shine s = shineOf(look);
    colour(o, s.r, s.g, s.b);
    if (const float to = g_byDay ? s.day : s.night; to > 0.f) strength(o, to);
}
bool dayNow() { const int h = CLOCK::GET_CLOCK_HOURS(); return h >= 6 && h < 20; }
void shineAll() { for (const Made& m : g_made) if (game::exists(m.o)) shine(m.o, g_plan[size_t(m.piece)].look); }
void shineTick(double now) {
    static double s_next = 0;
    if (now < s_next && s_next - now < 3.0) return;
    s_next = now + 1.0;
    if (const bool day = dayNow(); day != g_byDay) g_byDay = day, shineAll();
}
void dress(const Object& o, Look look, bool solid) {
    if (!solid) ENTITY::SET_ENTITY_COLLISION(o, FALSE, FALSE, FALSE);
    shine(o, look);
}
// Making it. The game loads a model for as long as it takes, so many pieces are asked for at the same time and each is put in its place when it is there
// (makerTick, every frame): what you stand on and what is near you behind the black (build), the rest while you are there (laterTick). What the game got back
// (lent) it may tidy away when you are far; the watch puts it there again, where you don't look.
#include "ported_skybase_real_types.inl"
struct PropWant { const char* name; uint64_t key; int stage; bool in = false, bad = false; double next = 0; bool late = false, direct = false; };  // stage: 1 waited for, 2 the rest
std::vector<PropWant> g_want;
std::vector<int> g_wantOf;  // a piece's model in g_want
std::vector<char> g_state;  // a piece: 0 not made yet, 1 made, 2 given up, 3 on its way, 4 not wanted where you are now
double g_from = 0;          // when it was begun
bool g_restDone = true;
int g_epoch = 0;
bool g_making2 = false;  // the pieces are being made from step(), while the people and cars come
int stageOf(const Piece& p) { return p.lent ? 2 : 1; }
bool modelIn(uint64_t key) {  // asks for it, doesn't wait
    vh::invoke<void>(0x9DB903CF05D701C5ull, key, FALSE);
    return (vh::invoke<uint64_t>(0x622A2E49ED7C4747ull, key) & 0xFF) != 0;
}
// Every piece keeps one of the game's 1850 references, so what cannot be told apart or seen from where you are is not there: the guns on the weapon shop's wall
// are one model each from across the hall (the store's own stand-ins) and all their parts from close by, and the clothes shop's goods are out in and before the weapon shop.
bool g_zNear = false, g_zIn = false;
bool g_zUp = false;  // you are on the roof of the copy, or look at it from outside: only then its top is there
bool g_zOff = false;  // you are on the roof, or the picture is well outside: nobody sees the goods in the shops
float rimAway(const Vector3& r);
bool zoneOut(const Piece& p) { if (p.zone == kZoneUp) return !g_zUp; return p.zone == 1 ? !g_zNear || g_zOff : p.zone == 2 ? g_zNear || g_zOff : p.zone == 4 ? g_zIn || g_zOff : p.zone == 3 ? g_zIn : false; }
int wantedNow() { int n = 0; for (const char c : g_state) n += c != 4; return n; }
bool byGuns(const Vector3& r, float from, float wide) {  // from: how far in through the weapon shop's front
    const float x = r.x + 22.30f, y = r.y + 1.81f, in = -0.986f * x + 0.165f * y, side = 0.165f * x + 0.986f * y;
    return r.z > -1.f && r.z < 3.4f && in > from && in < 9.5f && std::fabs(side) < wide;
}
void wantAll() {  // whatever is new in the plan
    if (g_state.empty()) g_zNear = g_zIn = g_zUp = g_zOff = false;
    for (size_t i = g_state.size(); i < g_plan.size(); ++i) g_state.push_back(zoneOut(g_plan[i]) ? 4 : 0);
    for (size_t i = g_wantOf.size(); i < g_plan.size(); ++i) {
        const Piece& p = g_plan[i];
        const char* n = model(p.part).name;
        size_t k = 0;
        while (k < g_want.size() && strcmp(g_want[k].name, n)) ++k;
        if (k == g_want.size()) {
            PropWant w{n, util::modelKey(n), stageOf(p)};
            w.bad = !game::modelValid(w.key);
            if (w.bad && typeOf(n) >= 0) w.bad = false, w.late = true;  // known in a moment
            if (w.bad) util::log("skybase: %s: the game doesn't know it", n);
            w.direct = !strncmp(n, "w_", 2) || typeOf(n) >= 0;  // a gun's parts, and some of the two stores', never say they are in; they are made without asking
            g_want.push_back(w);
        } else g_want[k].stage = std::min(g_want[k].stage, stageOf(p));
        g_wantOf.push_back(int(k));
    }
}
void askFor(int most, double now) {  // up to that stage
    const double t = now - g_from;
    for (PropWant& w : g_want) {
        if (w.in || w.bad || w.stage > most || now < w.next) continue;
        w.next = now + 0.05;
        if (w.late) {
            if (game::modelValid(w.key)) w.late = false;
            else { if (typesDone() && t > 5.0) w.late = false, w.bad = true, util::log("skybase: %s: the game doesn't know it", w.name); continue; }
        }
        w.in = modelIn(w.key) || w.direct || t > 9.0;  // some never say so: then the game loads it as it makes the piece
    }
}
void letModelsGo(bool all) {  // a gun's parts stay loaded while the room is there: let go they come and go before your eyes
    for (PropWant& w : g_want) if (!w.bad && w.in && (all || strncmp(w.name, "w_", 2))) game::releaseModel(w.key), w.in = false; }
float g_worst = 0;
bool g_full = false;
struct Making { uint64_t holder[4]; int piece; double since; };
std::vector<Making> g_making;
struct Lending { size_t piece; Object o; double at; };
std::vector<Lending> g_lending;
std::vector<int> g_taken;  // pieces the game took away while you were in the room: they stay ours
constexpr int kAtOnce = kFloats ? 48 : 32;
double g_lastPlaced = 0, g_waits = 0;  // when the last piece came; all their waiting together
void lend(Object o) { if (game::exists(o)) ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(&o); }
std::vector<Object> g_toTake;  // lent pieces of a room that has gone
void takeTick() {  // every frame: each has to be ours again before it can be deleted, and the game holds 400 such things at most, so a few at a time
    for (int n = 0; n < 24 && !g_toTake.empty(); ++n) {
        Object o = g_toTake.back();
        if (game::exists(o)) {
            if (!scriptRoom(2)) return;
            ENTITY::SET_ENTITY_AS_MISSION_ENTITY(o, TRUE, TRUE);
            gone(o);
        }
        g_toTake.pop_back();
        if (g_toTake.empty()) util::log("skybase: the last piece is taken away");
    }
}
void takeAway(Made& m) {
    if (!game::exists(m.o)) return;
    if (m.lent) g_toTake.push_back(m.o);
    else gone(m.o);
}
bool g_thin = false, g_thinAll = false;
bool stayOuter(int piece);  // ported_skybase_stays.inl
bool stayOver();
void stayKeep();  // ported_skybase_stays.inl
void stayTake();
void roomGone() {
    stayKeep();
    g_thin = false;
    ++g_epoch, g_making2 = false;
    if (std::exchange(g_arrived, false)) util::log("skybase: while you were there %d pieces were made and %d had gone", g_afterMade, g_afterGone);
    for (Making& q : g_making) vspawn::nocatObjectDrop(q.holder);
    g_making.clear(), g_lending.clear(), g_taken.clear();
    for (Made& m : g_made) takeAway(m);
    g_made.clear();
    letModelsGo(true);
    g_want.clear(), g_wantOf.clear();
    typesGone();
    g_state.clear();
    g_restDone = true;
}
// Before you are put down in the city, and as soon as you are far: what stands up there keeps some 290 of the game's 400 places, and a busy part of the city can need 70 at once
// (Port Gellhorn did: none was left, and the game ended). So all that is ours goes at once, but not the floor round where you stood last: a teleport that finds no ground takes you back there.
Vector3 g_stoodAt{};
void thinOut(const char* why) {
    if (g_thin || g_made.empty()) return;
    g_thin = true;
    const bool outer = !strcmp(why, "you are far") && !stayOver();  // its outside stays in the sky; not while you are put down somewhere, behind the black
    g_thinAll = !outer;
    int n = 0;
    for (size_t k = 0; k < g_made.size();) {
        Made& m = g_made[k];
        const Piece& p = g_plan[size_t(m.piece)];
        if (m.lent || (outer && stayOuter(m.piece)) || (p.solid && (game::dist(p.mid, g_stoodAt) < 10.f || std::hypot(p.mid.x - kStandX, p.mid.y - kStandY) < 8.f))) { ++k; continue; }
        gone(m.o), ++n;
        g_state[size_t(m.piece)] = 4;
        m = g_made.back(), g_made.pop_back();
    }
    util::log("skybase: %s: %d pieces go at once, %zu stay for now", why, n, g_made.size());
    poolSaid("before they are gone");
}
void thickAgain() {  // you are up there after all
    if (!std::exchange(g_thin, false)) return;
    int n = 0;
    for (char& c : g_state) if (c == 4) c = 0, ++n;
    g_restDone = false, g_from = util::now();
    util::log("skybase: still up there: %d pieces are made again", n);
}
void fullNow() {  // the game has no more places: the rest stays out
    int n = 0;
    for (char& c : g_state) if (!c) c = 2, ++n;
    if (!std::exchange(g_full, true)) poolSaid(util::fmt("%d pieces stay out", n).c_str());
}
void placed(int i, const Object& o, double now) {
    const Piece& p = g_plan[size_t(i)];
    float d = 0;
    settle(o, model(p.part), toWorld(p.mid), v3(p.turn.x, p.turn.y, p.turn.z + g_yaw), &d);
    dress(o, p.look, p.solid);
    if (p.unseen) ENTITY::SET_ENTITY_VISIBLE(o, FALSE);
    if (p.tint) vh::invoke<void>(0xACDB2FCC68E25FFAull, o, int(p.tint));
    Made x;
    x.o = o, x.piece = i;
    g_made.push_back(x), g_state[size_t(i)] = 1, g_worst = std::max(g_worst, d);
    g_lastPlaced = now;
    if (g_arrived) ++g_afterMade, util::log("skybase: AFTER your arrival made: %s at %.1f, %.1f, %.1f", model(p.part).name, p.mid.x, p.mid.y, p.mid.z);
    if (p.lent && std::find(g_taken.begin(), g_taken.end(), i) == g_taken.end()) g_lending.push_back({size_t(i), o, now + 0.3});
}
bool g_lentFirst = false;  // only what is lent on: it needs one of the game's 400 places for a moment only, so it goes in while most of them are free
int nextReady(int stage, bool firm) {  // a piece up to that stage whose model is in; firm: only what you walk on or into
    if (kOwn && g_arrived) {  // what had gone comes back: what you walk on first, then the floors, then what is nearest
        const Vector3 you = toRoom(game::coords(game::me()));
        int is = -1;
        float best = 1e9f;
        for (size_t i = 0; i < g_plan.size(); ++i) {
            if (g_state[i] || stageOf(g_plan[i]) > stage || (firm && !g_plan[i].must && g_plan[i].lent)) continue;
            const PropWant& w = g_want[size_t(g_wantOf[i])];
            if (w.bad) { g_state[i] = 2; continue; }
            const float d = game::dist(g_plan[i].mid, you) + (g_plan[i].solid ? 0.f : strstr(model(g_plan[i].part).name, "floor") ? 100.f : 200.f);
            if (w.in && d < best) best = d, is = int(i);
        }
        return is;
    }
    for (size_t i = 0; i < g_plan.size(); ++i) {
        if (g_state[i] || stageOf(g_plan[i]) > stage || (g_lentFirst && !g_plan[i].lent) || (firm && !g_plan[i].must && g_plan[i].lent)) continue;
        const PropWant& w = g_want[size_t(g_wantOf[i])];
        if (w.bad) { g_state[i] = 2; continue; }
        if (w.in) return int(i);
    }
    return -1;
}
void makerTick(int stage, double now) {
    for (size_t k = 0; k < g_making.size();) {
        Making& q = g_making[k];
        Object o;
        const int r = vspawn::nocatObjectPoll(q.holder, &o);
        if (!r && now - q.since < 12.0) { ++k; continue; }
        if (r > 0) game::nocatObjectMade(o), g_waits += now - q.since, placed(q.piece, o, now);
        else {
            if (!r) vspawn::nocatObjectDrop(q.holder);
            g_state[size_t(q.piece)] = 2, g_want[size_t(g_wantOf[size_t(q.piece)])].bad = true;  // not asked for again
            util::log("skybase: %s was not made (%s)", model(g_plan[size_t(q.piece)].part).name, r ? "refused" : "12 s");
        }
        q = g_making.back(), g_making.pop_back();
    }
    for (size_t k = 0; k < g_lending.size();) {
        if (now < g_lending[k].at) { ++k; continue; }
        lend(g_lending[k].o);
        for (Made& m : g_made) if (m.piece == int(g_lending[k].piece)) m.lent = true;
        g_lending[k] = g_lending.back(), g_lending.pop_back();
    }
    for (int n = 0; n < 16 && g_making.size() < size_t(kAtOnce); ++n) {
        const bool back = kOwn && g_arrived;  // you are there and the house stands: what had gone comes back a few at a time, each needs one of the 400 places for a moment only
        if (back && g_making.size() + g_lending.size() >= 6 && !scriptRoom(100)) return;
        if (!scriptRoom(int(g_making.size()) + (back ? 2 : 20))) { if (g_making.empty() && g_lending.empty() && g_toTake.empty()) fullNow(); return; }
        const int i = nextReady(stage, refsRoom() < 275 + int(g_making.size()));  // few places left: the decoration waits
        if (i < 0) return;
        const Piece& p = g_plan[size_t(i)];
        const Model& m = model(p.part);
        const Vector3 c = v3((m.lo.x + m.hi.x) / 2, (m.lo.y + m.hi.y) / 2, (m.lo.z + m.hi.z) / 2);
        const Vector3 w = spin(c, v3(p.turn.x, p.turn.y, p.turn.z + g_yaw)), mid = toWorld(p.mid);
        Making q{};
        q.piece = i, q.since = now;
        if (!vspawn::nocatObjectBegin(util::modelKey(m.name), v3(mid.x - w.x, mid.y - w.y, mid.z - w.z), q.holder)) {
            g_state[size_t(i)] = 2;
            util::log("skybase: %s could not be begun", m.name);
            continue;
        }
        g_state[size_t(i)] = 3;
        g_making.push_back(q);
    }
}
std::string leftOut() {
    std::string s;
    for (size_t i = 0; i < g_state.size(); ++i) if (g_state[i] != 1 && g_state[i] != 4 && s.size() < 700) s += util::fmt(" %s;", model(g_plan[i].part).name);
    return s;
}
#include "ported_skybase_hall.inl"
void makerSaid(double now) {  // every five seconds: what is the brake, models or making
    static double s_next = 0;
    if (now < s_next && s_next - now < 6.0) return;
    s_next = now + 5.0;
    int in = 0, bad = 0;
    for (const PropWant& w : g_want) in += w.in, bad += w.bad;
    util::log("skybase: %.1f s: %d of %zu models in, %d not known; %zu pieces made, %zu on their way, %.2f s each; the hall ready %d", now - g_from, in, g_want.size(), bad, g_made.size(), g_making.size(), g_made.empty() ? 0.0 : g_waits / double(g_made.size()), int(g_hall.id && yes(INTERIOR::IS_INTERIOR_READY(g_hall.id))));
}
bool open_(int stage) { for (size_t i = 0; i < g_state.size(); ++i) if ((!g_state[i] || g_state[i] == 3) && stageOf(g_plan[i]) <= stage) return true; return false; }
struct Built { int made = 0, asked = 0; bool firm = false; std::string missing; };
bool prepare(const std::function<bool(float)>& step) {  // worker fiber, black, you are still where you were: the plan, its models asked for, and a look at one store of each kind
    roomGone();
    plan();
    g_from = util::now(), g_worst = 0, g_waits = 0, g_restDone = g_full = false;
    for (const double end = util::now() + 5.0; !g_toTake.empty() && util::now() < end; pause(0.004)) if (!step(0.01f)) return false;
    wantAll();
    if (kRealHall) hallAhead();
    typesPin(), typesLook(0);
    while (!typesDone()) {
        typesTick(), askFor(2, util::now());
        if (!step(0.02f)) { typesLook(kTypes); return false; }
        pause(0.004);
    }
    if (!kRealHall) {  // the models too while you are still down there: for the first ten seconds so high up the game loads nothing else than the view
        const auto all = [] { for (const PropWant& w : g_want) if (!w.in && !w.bad) return false; return true; };
        const double t0 = util::now();
        while (!all() && util::now() - t0 < 12.0) {
            askFor(2, util::now()), makerSaid(util::now());
            if (!step(0.02f)) return false;
            pause(0.004);
        }
        int in = 0, bad = 0;
        std::string not_;
        for (const PropWant& w : g_want) { in += w.in, bad += w.bad; if (!w.in && not_.size() < 400) not_ += util::fmt(" %s", w.name); }
        util::log("skybase: %d of %zu models in after %.1f s, %d not known; not in:%s", in, g_want.size(), util::now() - t0, bad, not_.empty() ? " none" : not_.c_str());
    }
    return true;
}
std::function<void()> g_onFirm;  // once, when the floor is there: what may stand on it already
Built build(const std::function<bool(float)>& step) {  // worker fiber, you are there already and frozen. step: how far along; false stops it
    Built b;
    stayTake();
    poolSaid("before the hall");
    g_from = util::now();
    const auto secs = [] { return util::now() - g_from; };
    if (kRealHall && !hallClear(step)) { b.missing = " the hall did not load;"; return b; }
    g_byDay = dayNow();
    b.asked = int(g_plan.size());
    util::log("skybase: %d pieces of %zu models asked for after %.1f s", b.asked, g_want.size(), secs());
    g_fade.cover();
    if (kRealHall) { b.firm = g_making2 = true; return b; }  // its floor and walls are there already
    if (kOwn) {  // our own building: what is lent on goes first. After the other 300 only some 20 at a time would fit, and that took ten seconds
        const auto open = [] { if (!g_making.empty() || !g_lending.empty()) return true; for (size_t i = 0; i < g_state.size(); ++i) if (!g_state[i] && g_plan[i].lent) return true; return false; };
        for (g_lentFirst = true; secs() < 7.0 && open(); pause(0.004)) {
            askFor(2, util::now()), makerTick(2, util::now()), makerSaid(util::now());
            if (!step(0.1f)) { g_lentFirst = false; return b; }
        }
        g_lentFirst = false;
        util::log("skybase: what is lent on is in after %.1f s, %zu pieces", secs(), g_made.size());
    }
    while (secs() < 14.0 && open_(1)) {  // what stays ours: the ground under you, the shops' counters, the roof
        askFor(2, util::now()), makerTick(1, util::now()), makerSaid(util::now());
        if (!step(0.4f)) return b;
        pause(0.004);
    }
    if (g_onFirm && !open_(1)) std::exchange(g_onFirm, nullptr)();
    const auto mustOpen = [] { for (size_t i = 0; i < g_state.size(); ++i) if (g_plan[i].must && (!g_state[i] || g_state[i] == 3)) return true; return false; };
    while (secs() < 20.0 && mustOpen()) {  // the place itself and what stands in both shops: before you see it
        askFor(2, util::now()), makerTick(2, util::now()), makerSaid(util::now());
        if (!step(0.8f)) return b;
        pause(0.004);
    }
    b.made = int(g_made.size());
    b.firm = kRealHall || !open_(1);
    if (!b.firm) b.missing = leftOut();
    poolSaid("as the screen comes back");
    util::log("skybase: %d of %d pieces after %.1f s, the worst %.3f m off; the rest comes while you are there", b.made, b.asked, secs(), g_worst);
    return b;
}
// Lent pieces the game took away while you were far: made again, as soon as you are within 45 m again, where they are still too small to be seen coming.
constexpr float kBackWithin = kFloats ? 33.f : 45.f;  // up there the game takes the small ones from 35 m on: put back out there they would go again at once
int g_goneAll = 0;  // the lab: so many had gone
void watchTick(double now) {
    static double s_next = 0;
    static size_t s_at = 0;
    if (now < s_next && s_next - now < 2.0) return;
    s_next = now + 0.1;
    const Vector3 you = toRoom(game::coords(game::me()));
    if (you.z > 12.f || !inHall(you) || g_made.empty()) return;
    int n = 0;
    std::string what;
    for (size_t k = 0; k < (kFloats ? 240 : 60) && !g_made.empty(); ++k) {
        s_at = s_at >= g_made.size() ? 0 : s_at;
        Made& m = g_made[s_at];
        if (game::exists(m.o) || game::dist(g_plan[size_t(m.piece)].mid, you) > kBackWithin) { ++s_at; continue; }
        g_state[size_t(m.piece)] = 0, ++n;
        if (game::dist(g_plan[size_t(m.piece)].mid, you) < (kFloats ? 20.f : 45.f) && (!kOwn || scriptRoom(40)) && g_taken.size() < 40 && std::find(g_taken.begin(), g_taken.end(), m.piece) == g_taken.end()) g_taken.push_back(m.piece), what += util::fmt(" %s %.0f m;", model(g_plan[size_t(m.piece)].part).name, game::dist(g_plan[size_t(m.piece)].mid, you));
        m = g_made.back(), g_made.pop_back();
    }
    g_goneAll += n, g_afterGone += n;
    if (n) g_restDone = false, g_from = now, util::log("skybase: %d pieces had gone and are put back:%s", n, what.c_str());
}
void zoneTick(double now) {
    static double s_next = 0;
    if (now < s_next && s_next - now < 1.0) return;
    s_next = now + 0.15;
    if (kOwn) {  // some stayed out for want of places: tried again until all stand
        static double s_try = 0;
        if (!g_full || !g_arrived || g_state.size() != g_plan.size() || !g_making.empty() || (now < s_try && s_try - now < 3.0)) return;
        s_try = now + 2.0;
        if (!scriptRoom(3)) return;
        g_full = false;
        int n = 0;
        for (size_t i = 0; i < g_plan.size(); ++i) if (g_state[i] == 2 && !g_want[size_t(g_wantOf[i])].bad) g_state[i] = 0, ++n;
        if (n) g_restDone = false, g_from = now, util::log("skybase: room again: %d pieces that had stayed out come now", n);
        return;
    }
    if (g_state.size() != g_plan.size()) return;
    const Vector3 you = toRoom(game::coords(game::me())), eye = toRoom(CAM::GET_FINAL_RENDERED_CAM_COORD());
    const float a = g_zNear ? -4.f : -3.f, w = g_zNear ? 4.8f : 4.0f, b = g_zIn ? -6.5f : -5.5f, c = g_zIn ? 5.2f : 4.4f;
    g_zNear = byGuns(you, a, w) || byGuns(eye, a, w), g_zIn = byGuns(eye, b, c);
    if (!kRealHall) g_zUp = you.z > (g_zUp ? 6.9f : 7.3f) || eye.z > (g_zUp ? 8.2f : 8.6f) || eye.z < -1.5f || rimAway(eye) < (g_zUp ? 0.f : -0.5f);  // never by the picture slipping into a wall of the shops: the roof then took the places of the goods
    if (!kRealHall && g_full) {  // some stayed out for want of places: there is room again, so they come after all
        static double s_again = 0;
        if ((now > s_again || s_again - now > 10.0) && g_toTake.empty() && g_making.empty() && scriptRoom(100)) {
            s_again = now + 5.0, g_full = false;
            int n = 0;
            for (size_t i = 0; i < g_plan.size(); ++i) if (g_state[i] == 2 && !g_want[size_t(g_wantOf[i])].bad) g_state[i] = zoneOut(g_plan[i]) ? 4 : 0, ++n;
            if (n) g_restDone = false, g_from = now, util::log("skybase: room again: %d pieces that had stayed out come now", n);
        }
    }  // before the weapon shop the stone wall hides the other's goods already
    if (!kRealHall) g_zOff = you.z > (g_zOff ? 6.9f : 7.3f) || eye.z > 9.5f || eye.z < -2.5f || rimAway(eye) < (g_zOff ? -2.f : -3.f);
    bool more = false, gaveUp = false, parts = false;
    if (!g_zNear) for (size_t i = 0; i < g_plan.size() && !parts; ++i) parts = g_plan[i].zone == 1 && (g_state[i] == 1 || g_state[i] == 3);  // these go before the clothes come back
    for (size_t i = 0; i < g_plan.size(); ++i) {
        const bool out = zoneOut(g_plan[i]);
        if (!out && g_state[i] == 4) { if (!(parts && (g_plan[i].zone == 4 || g_plan[i].zone == 3))) g_state[i] = 0, more = true; }
        else if (out && !g_state[i]) g_state[i] = 4;
        gaveUp = gaveUp || (!out && g_plan[i].zone == 1 && g_state[i] == 2);
    }
    if (more) g_restDone = false, g_from = now;
    const bool swap = g_restDone && g_making.empty();  // the guns: first what comes, then what goes
    for (size_t k = 0; k < g_made.size();) {
        const Piece& p = g_plan[size_t(g_made[k].piece)];
        if (!zoneOut(p) || (p.zone != 4 && p.zone != 3 && !swap && !g_zOff) || (p.zone == 2 && gaveUp)) { ++k; continue; }
        takeAway(g_made[k]), g_state[size_t(g_made[k].piece)] = 4;
        g_made[k] = g_made.back(), g_made.pop_back();
    }
}
void laterTick(double now) {  // you are there: what was not in time
    zoneTick(now);
    if (g_restDone) { watchTick(now); return; }
    askFor(2, now), makerTick(2, now), makerSaid(now);
    const double t = now - g_from;
    if ((open_(2) && now - std::max(g_from, g_lastPlaced) < 15.0) || !g_making.empty() || !g_lending.empty()) return;
    const std::string out = leftOut();
    util::log("skybase: all in after %.1f s: %zu of %d pieces, the worst %.3f m off; left out:%s", t, g_made.size(), wantedNow(), g_worst, out.empty() ? " nothing" : out.c_str());
    poolSaid("all in");
    letModelsGo(false);
    g_restDone = true;
}
bool roofIn() {  // every slab of the roof is there
    if (kRealHall || kOwn) return true;
    if (!g_zUp || g_state.size() != g_plan.size()) return false;
    for (size_t i = 0; i < g_plan.size(); ++i) if (g_plan[i].zone == kZoneUp && g_plan[i].solid && g_state[i] != 1) return false;
    return true;
}
int piecesThere() { int n = 0; for (const Made& m : g_made) n += game::exists(m.o); return n; }
bool floorAt(float x, float y, float* z, float on = 0.f) {  // the floor's height there, in the hall's measure; on: which floor
    Entity skip = game::me();
    float from = on + 1.5f;
    for (int i = 0; i < 4; ++i) {
        Vector3 at;
        Entity what;
        if (game::ray(toWorld(v3(x, y, from)), toWorld(v3(x, y, on - 1.f)), skip, false, &at, &what) != 1) return false;
        if (what.valid() && yes(ENTITY::IS_ENTITY_A_PED(what))) { skip = what, from = at.z - g_base.z + 0.02f; continue; }
        *z = at.z - g_base.z;
        return true;
    }
    return false;
}
