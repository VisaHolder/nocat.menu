// The skybase: the room. Included by ported_skybase.cpp. It is built from the game's own props, each put down once, frozen, with its own collision; nothing
// has to be repeated while you are in it. Its own directions: x to the right and y to the open front as you look out, z up from the floor's top, in metres.
//
// 25 by 16.7 m, 4.1 m high: a floor and side walls of polished concrete, dark behind and above, the front open with a railing, and at its right end 3.8 m
// without one, to jump from. Behind, left and right, the two shops, each behind a stone front with its own name; between them the bar under the big name; at
// the view the lounge. The light: small warm spots in the ceiling over everything that matters, and two rows of long lines between them.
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
constexpr int kGoodsFrom = 100, kLoungeFrom = 200, kGunsFrom = 1000, kGunCount = int(sizeof(kGuns) / sizeof(kGuns[0])), kGunParts = 9;
constexpr int good(int g) { return kGoodsFrom + g; }
constexpr int lounge(int g) { return kLoungeFrom + g; }
bool hung(const GunPart& q) { return q.m.name && !strstr(q.m.name, "_trigger_") && !strstr(q.m.name, "_bolt_") && !strstr(q.m.name, "_railmount_"); }  // nobody sees those from across a counter
const Model& model(int part) { return part >= kGunsFrom ? kGuns[(part - kGunsFrom) / kGunParts][(part - kGunsFrom) % kGunParts].m : part >= kLoungeFrom ? kLounge[part - kLoungeFrom] : part >= kGoodsFrom ? kGoods[part - kGoodsFrom] : kModels[part]; }
constexpr float kHalfX = 12.10f, kHalfY = 8.37f, kHigh = 4.10f, kOpenX = 8.32f;  // between the walls; the railing ends at kOpenX
constexpr float kRackX = 11.35f, kRackY = 5.6f;
constexpr float kStandX = 0.f, kStandY = -1.6f;  // where you arrive, facing the sign
constexpr float kShopX = 9.1f, kShopIn = 6.10f, kFrontY = -3.30f, kCounterY = -5.6f, kPanelY = -8.20f;  // weapons at -kShopX, clothes at kShopX; the face of the stone behind them; a shop reaches from kShopIn to the side wall, its front is at kFrontY
enum Look { kPlain, kWhite, kPurple, kLine, kSpot, kAmber, kViolet, kWarm, kDayPanel };
struct Piece { int part; Vector3 mid, turn; Look look; bool solid; };  // the middle of its box; pitch, roll, yaw in degrees
struct Made { Object o; int piece = 0; };
std::vector<Piece> g_plan;
std::vector<Made> g_made;
Vector3 g_base = {600.f, 1200.f, 800.f, 0.f};  // the middle of the floor's top
float g_yaw = 180.f;                           // the front looks south: the towers to the right, the beaches to the left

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
void sign(const char* word, float midX, float wall, float foot, bool tall) {  // tall: the t stands out above the others
    constexpr float t = 0.0752f, L = 0.919f, S = 0.611f, gap = 0.30f, in = t / 2;
    const auto wide = [](char c) { return c == '.' || c == 'i' || c == 'l' ? t : c == 'm' || c == 'w' ? 2 * L - t : c == 't' ? 0.76f : c == 'r' ? S : L; };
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
        const auto top = [&] { flat(kLong, L / 2, L - in); };
        const auto foot_ = [&] { flat(kLong, L / 2, in); };
        switch (*q) {
            case 'n': left(), right(), top(); break;
            case 'u': left(), right(), foot_(); break;
            case 'o': left(), right(), foot_(), top(); break;
            case 'c': left(), foot_(), top(); break;
            case 'a': up(kShort, in, S / 2), right(), foot_(), flat(kLong, L / 2, S - in), top(); break;
            case 'e': left(), up(kShort, w - in, L - S / 2), foot_(), flat(kLong, L / 2, L - S + in), top(); break;
            case 'm': left(), up(kLong, w / 2, L / 2), right(), top(), flat(kLong, w - L / 2, L - in); break;
            case 'w': left(), up(kLong, w / 2, L / 2), right(), foot_(), flat(kLong, w - L / 2, in); break;
            case 'h': left(), up(kShort, w - in, S / 2), flat(kLong, L / 2, S - in); break;
            case 'd': right(), up(kShort, in, S / 2), foot_(), flat(kLong, L / 2, S - in); break;
            case 'p': left(), up(kShort, w - in, L - S / 2), top(), flat(kLong, L / 2, L - S + in); break;
            case 'g': right(), up(kShort, in, L - S / 2), top(), foot_(), flat(kLong, L / 2, L - S + in); break;
            case 'r': left(), flat(kShort, S / 2, L - in); break;
            case 'l': left(); break;
            case 'i': up(kShort, in, S / 2), dot(L - in); break;
            case 't': up(kLong, 0.15f + in, L / 2); if (tall) up(kShort, 0.15f + in, 1.30f - S / 2); flat(kShort, S / 2, tall ? L - in : S), flat(kShort, 0.15f + S / 2, in); break;
            case '.': dot(in); break;
        }
    }
}
constexpr float kLightY[] = {-1.2f, 4.6f};
void stand(int part, float x, float y, float yaw, float foot = 0.f, bool solid = true, Look look = kPlain) {  // on the floor, or on something foot high
    const Model& m = model(part);
    g_plan.push_back({part, v3(x, y, foot + (m.hi.z - m.lo.z) / 2), v3(0, 0, yaw), look, solid});
}
void spotAt(float x, float y) { g_plan.push_back({lounge(kSpotLight), v3(x, y, kHigh - 0.003f), v3(0, 0, 0), kSpot, false}); }
void panelAt(float x, float y) { g_plan.push_back({lounge(kPanel), v3(x, y, kHigh - 0.057f), v3(0, 0, 0), kDayPanel, false}); }
void gateway(float half, float wallX, float y, float out, Look look) {  // two uprights and a line above, on a side wall
    for (const float side : {-1.f, 1.f}) for (int i = 0; i < 3; ++i) bar(kLong, v3(wallX, y + side * half, 0.46f + float(i) * kBarLong), out, true, look);
    for (const float side : {-1.f, 1.f}) bar(kLong, v3(wallX, y + side * 0.4595f, 2.755f + 0.0375f), out, false, look);
}
constexpr float kLockerY = -1.0f, kAmmoY = -2.55f;
void shopFronts() {  // the two fronts: stone above with its name, one line of the shop's own colour along its lower edge; the wall between shop and bar; stone behind the goods
    for (const float s : {-1.f, 1.f}) {
        for (int i = 0; i < 2; ++i) g_plan.push_back({lounge(kStone), v3(s * (kShopIn + (i ? 4.44f : 1.56f)), kFrontY + (i ? 0.015f : 0.f), kHigh - 0.627f), v3(0, 90, 180), kPlain, true});
        for (int i = 0; i < 6; ++i) bar(kLong, v3(s * kShopX + (float(i) - 2.5f) * kBarLong, kFrontY + 0.070f, kHigh - 1.215f), 90, false, s < 0 ? kAmber : kViolet);  // along the front, under the name
        for (const float y : {-3.95f, -6.25f}) panelAt(s * kShopX, y);
        for (int i = 0; i < 4; ++i) g_plan.push_back({lounge(kStone), v3(s * (kShopIn + (i & 1 ? 4.44f : 1.56f)), kPanelY - (i & 1 ? 0.028f : 0.013f), 0.90f + 0.625f + float(i / 2) * 1.249f), v3(0, 90, 180), kPlain, false});
        for (const float x : {-1.1f, 1.1f}) spotAt(s * kShopX + x, kCounterY + 0.95f), spotAt(s * kShopX + x, kPanelY + 1.05f);
    }
    sign("heat", -kShopX, kFrontY + 0.028f, kHigh - 1.085f, false), sign("drip", kShopX, kFrontY + 0.028f, kHigh - 1.085f, false);
}
void hangGun(int gun, int place) {  // all its parts; three places over three, muzzles to the right as you look at them
    for (int i = 0; i < kGunParts; ++i) {
        const GunPart& q = kGuns[gun][i];
        if (hung(q)) g_plan.push_back({kGunsFrom + gun * kGunParts + i, v3(-kShopX + 1.30f - float(place % 3) * 1.30f - q.mid.x, kPanelY + 0.07f - q.mid.y, (place < 3 ? 2.18f : 1.62f) + q.mid.z), v3(0, 0, 180), kPlain, false});
    }
}
void shops() {  // what is on the counters and on the walls behind them
    const auto add = [](int part, float x, float y, float z, float yaw, bool solid = false) { g_plan.push_back({part, v3(x, y, z), v3(0, 0, yaw), kPlain, solid}); };
    for (int i = -1; i <= 1; ++i) add(good(kCase), -kShopX + float(i) * 1.401f, kCounterY, 0.45f, 180, true), add(good(kDesk), kShopX + float(i) * 1.401f, kCounterY, 0.45f, 180, true);
    for (int i = -1; i <= 1; ++i) add(good(i ? kBoxes : kBoxes2), -kShopX + float(i) * 1.401f, kCounterY, i ? 0.243f : 0.268f, 180);
    const auto hang = [&](int g, float x) {  // on hangers, one behind the other along the rail
        const Model& m = kGoods[g];
        add(good(g), x, kPanelY + 0.36f, 2.28f + (m.lo.z + m.hi.z) / 2, 90);
    };
    for (const float side : {-1.f, 1.f}) add(good(kHangRail), kShopX + side * 0.95f, kPanelY + 0.183f, 2.28f, 180);
    hang(kBlazers, kShopX - 1.50f), hang(kTruckers, kShopX - 0.93f), hang(kBikers, kShopX - 0.40f), hang(kBlazers2, kShopX + 0.45f), hang(kTops, kShopX + 1.25f);
    add(good(kShirts), kShopX + 1.55f, kCounterY, 0.949f, 180), add(good(kShirts), kShopX + 1.15f, kCounterY, 0.949f, 180), add(good(kJeans), kShopX + 1.95f - 3.9f, kCounterY, 0.990f, 180);
    stand(lounge(kSuit), kShopIn + 0.60f, kCounterY + 0.75f, 180);
    add(lounge(kCurtain), kHalfX - 0.12f, -6.85f, 1.42f, -90);  // where you change
    stand(lounge(kAmmoShelf), -kHalfX + 0.32f, -7.0f, 90);
    add(lounge(kPartsWall), -kShopIn - 0.28f, -6.6f, 1.65f, -90);
    for (int g = 0; g < kGunCount; ++g) hangGun(g, g);
}
void barAndLounge() {
    for (int i = -1; i <= 1; ++i) stand(lounge(kBar), float(i) * 1.803f, -5.90f, 0);  // the drinks' side to the wall
    for (const float s : {-1.f, 1.f}) {
        stand(lounge(kBarShelf), s * 1.512f, -7.93f, 180);
        for (const float x : {1.02f, 1.98f}) bar(kLong, v3(s * x, -7.90f, 0.945f), 90, false, kWarm);  // behind the bottles
        stand(lounge(kSpirits), s * 1.512f, -7.77f, 90, 0.90f, false);
        for (const float x : {0.70f, 2.10f}) stand(lounge(kStool), s * x, -4.95f, 0);
        spotAt(s * 1.6f, -5.0f), panelAt(s * 1.6f, -6.60f);
        const int a = s < 0 ? kWhiskey : kGin, b = s < 0 ? kVodka : kRum;
        for (const float x : {0.55f, 2.47f}) {  // the bays left and right in each shelf: two bottles, and one above
            stand(lounge(a), s * x - 0.10f, -8.10f, 180, 1.36f, false), stand(lounge(x < 1.f ? kTequila : b), s * x + 0.12f, -8.10f, 180, 1.36f, false);
            stand(lounge(x < 1.f ? b : kTequila), s * x, -8.10f, 180, 1.81f, false);
        }
    }
    // the lounge at the view: one round sofa, open to the front
    stand(lounge(kRugWide), 0.f, 4.2f, 0, 0.003f, false);
    stand(lounge(kSofaCurved), 0.f, 3.0f, 180);
    stand(lounge(kTableLong), 0.f, 4.35f, 90);
    stand(lounge(kCooler), 0.45f, 4.35f, 0, 0.42f, false);
    stand(lounge(kChairShell), 2.0f, 6.35f, -43), stand(lounge(kChairShell), -2.0f, 6.35f, 43);
    stand(lounge(kTableSide), 0.f, 6.7f, 0);
    g_plan.push_back({lounge(kPendant), v3(0.f, 4.35f, kHigh - 0.90f), v3(0, 0, 0), kWarm, false});
    stand(lounge(kLampWide), 3.95f, 2.1f, 0, 0, true, kWarm), stand(lounge(kLampWide), -3.95f, 2.1f, 0, 0, true, kWarm);
    // the quiet corner on the left, under two pictures
    stand(lounge(kRugSquare), -9.55f, 3.8f, 90, 0.003f, false);
    stand(lounge(kSofaBlack), -11.45f, 3.8f, 90);
    stand(lounge(kTableRound), -9.65f, 3.8f, 0);
    stand(lounge(kChairTufted), -7.85f, 3.05f, -90), stand(lounge(kChairTufted), -7.85f, 4.55f, -90);
    for (const float s : {-1.f, 1.f}) g_plan.push_back({lounge(s < 0 ? kArtSun : kArtRust), v3(-kHalfX + 0.05f, 3.8f + s * 1.25f, 2.25f), v3(0, 0, 90), kPlain, false}), spotAt(-10.3f, 3.8f + s * 1.25f);
    stand(lounge(kLampCube), -11.6f, 1.05f, 0, 0, true, kWarm);
    stand(lounge(kFigure), -11.45f, 7.2f, 60);
    // the right side stays open: the way to the edge
    stand(lounge(kMoon), 10.6f, 0.2f, 0);
}
void plan() {
    g_plan.clear();
    const auto add = [](int part, float x, float y, float z, float pitch, float yaw, Look look = kPlain, bool solid = true) { g_plan.push_back({part, v3(x, y, z), v3(pitch, 0, yaw), look, solid}); };
    for (int j = 0; j < 4; ++j) for (int i = 0; i < 6; ++i) add(kBlock, (float(i) - 2.5f) * 4.180f, (float(j) - 1.5f) * 4.184f, -0.901f, 90, 0);
    for (int j = 0; j < 4; ++j) for (const float side : {-1.f, 1.f}) add(kBlock, side * (kHalfX + 0.901f), (float(j) - 1.5f) * 4.184f, 2.093f - 0.03f, 0, side < 0 ? -90.f : 90.f);
    for (int i = 0; i < 5; ++i) add(kSlab, (float(i) - 2.f) * 4.996f, -kHalfY + 0.07f, kHigh - 2.45f, 90, 0);
    for (int j = 0; j < 3; ++j) for (int i = 0; i < 5; ++i) add(kSlab, (float(i) - 2.f) * 4.996f, -5.86f + float(j) * 4.996f, kHigh + 0.05f, 0, 0);
    for (const float side : {-1.f, 1.f}) add(kSlab, side * kShopIn, kFrontY - 2.5f, kHigh - 2.51f, 90, 90);  // between shop and bar
    for (int i = 0; i < 4; ++i) add(kRail, -kHalfX + 2.55f + float(i) * 5.10f, kHalfY + 0.055f, 0.50f, 0, 0);
    for (const float y : kLightY) for (const float side : {-1.f, 1.f}) add(good(kStrip), side * 5.92f, y, kHigh - 0.130f, 180, 0, kLine, false);
    shopFronts();
    sign("nocat.menu", 0.f, -kHalfY + 0.12f, 2.775f, true);
    barAndLounge();
    // the wall beside the gun shop: lockers and the crate
    for (const float s : {-1.f, 1.f}) stand(lounge(kLockers), -kHalfX + 0.27f, kLockerY + s * 0.37f, 90);
    for (const float s : {-1.f, 1.f}) bar(kLong, v3(-kHalfX + 0.04f, kLockerY + s * 0.4595f, 2.20f), 0, false, kWhite);
    spotAt(-10.9f, kLockerY);
    stand(lounge(kAmmoCrate), -kHalfX + 0.36f, kAmmoY, 90), stand(lounge(kAmmoBoxes), -kHalfX + 0.34f, kAmmoY, 90, 0.505f, false);
    bar(kLong, v3(-kHalfX + 0.04f, kAmmoY, 1.45f), 0, false, kAmber), spotAt(-10.9f, kAmmoY);
    // the edge: the rack in a gateway of light, and a line along the floor's end, shining up: here is no railing
    add(kRack, kRackX, kRackY, 0.767f, 0, 90);
    gateway(0.92f, kHalfX - 0.04f, kRackY, 180, kPurple), spotAt(10.6f, kRackY);
    add(good(kEdgeLight), kOpenX + 2.94f, kHalfY + 0.108f, -0.130f, 0, 0, kPurple, false);
    shops();
}
bool colour(const Entity& e, int r, int g, int b) { constexpr uint64_t k = 0x9DD690B6913D5986ull; return game::nativeOk(k) && yes(vh::invoke<BOOL>(k, e, r, g, b)); }
void strength(const Entity& e, float s) { constexpr uint64_t k = 0x53A80D1BF83F0785ull; if (game::nativeOk(k)) vh::invoke<void>(k, e, s); }
// One prop: its box's middle to `mid`, turned. How far off it came out is measured with the game's own sums, and put right once.
bool put(const Model& m, const Vector3& mid, const Vector3& turn, Object* out, float* off_) {
    const uint64_t key = util::modelKey(m.name);
    const Vector3 c = v3((m.lo.x + m.hi.x) / 2, (m.lo.y + m.hi.y) / 2, (m.lo.z + m.hi.z) / 2);
    const Vector3 w = spin(c, turn), at = v3(mid.x - w.x, mid.y - w.y, mid.z - w.z);
    Object o;
    if (!game::createObject(key, at, &o) || !game::exists(o)) return false;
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
    *out = o;
    return true;
}
// What each kind of light gives. The native sets the strength as it stands in the game's files, it doesn't multiply: 1 is as good as off. 0: as the file has it.
// By day the eye is set to the sky, and the room needs several times as much; that is changed once at dawn and once at dusk.
struct Shine { int r, g, b; float night, day; };
float g_dayLight = 12.f;
bool g_byDay = false;
Shine shineOf(Look look) {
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
// Making the room. Only the floor, the walls, the ceiling and the railing are waited for; everything else comes if the game has its model in time, and is put
// in later when it doesn't (laterTick). A model may never come, and one create may hold for 12 s: so a model that failed once is never asked again.
struct PropWant { const char* name; uint64_t key; int stage; bool in = false, bad = false; double next = 0; };  // stage: 1 the room itself, 2 what is in it, 3 the guns on the wall
std::vector<PropWant> g_want;
std::vector<char> g_state;  // a piece: 0 not made yet, 1 made, 2 given up
double g_from = 0;          // when it was begun
bool g_restDone = true, g_restJob = false, g_plainGuns = false;
int g_epoch = 0;
int stageOf(int part) { return part <= kRail ? 1 : part >= kGunsFrom ? 3 : 2; }
bool modelIn(uint64_t key) {  // asks for it, doesn't wait
    vh::invoke<void>(0x9DB903CF05D701C5ull, key, FALSE);
    return (vh::invoke<uint64_t>(0x622A2E49ED7C4747ull, key) & 0xFF) != 0;
}
PropWant* wantOf(int part) { const char* n = model(part).name; for (PropWant& w : g_want) if (!strcmp(w.name, n)) return &w; return nullptr; }
void wantAll() {  // whatever is new in the plan
    g_state.resize(g_plan.size(), 0);
    for (const Piece& p : g_plan) if (!wantOf(p.part)) {
        PropWant w{model(p.part).name, util::modelKey(model(p.part).name), stageOf(p.part)};
        w.bad = !game::modelValid(w.key);
        if (w.bad) util::log("skybase: %s: the game doesn't know it", w.name);
        g_want.push_back(w);
    }
}
void askFor(int most, double now) {  // up to that stage
    for (PropWant& w : g_want) {
        if (w.in || w.bad || w.stage > most || now < w.next) continue;
        w.next = now + 0.05, w.in = modelIn(w.key);
        if (w.in && w.stage < 3 && now - g_from > 3.0) util::log("skybase: %s came after %.1f s", w.name, now - g_from);
    }
}
bool allIn(int stage) { for (const PropWant& w : g_want) if (w.stage == stage && !w.in && !w.bad) return false; return true; }
void letModelsGo() { for (const PropWant& w : g_want) if (!w.bad) game::releaseModel(w.key); g_want.clear(); }
// The parts of a gun only come into the game once somebody carries that gun. So somebody behind the back wall, out of sight, is given one after the other; the
// parts stay once they hang there. A gun that doesn't come leaves its place to one that did.
bool standAt(const char* name, const Vector3& room, float yaw, Ped* out);
struct Armourer { Ped p; int gun = -1, epoch = 0; double since = 0; bool busy = false, done = false; } g_armourer;
constexpr uint32_t kGunIs[] = {0x5DD5E66Du, 0xD20C3144u, 0x2F824957u, 0xF238661Cu, 0x9B877501u, 0xD1882243u};  // which weapon each of kGuns is
constexpr const char* kGunNames[] = {"KZ-59", "FRA", "FF-SR", "Moreland 850", "VF5", "M350"};
static_assert(sizeof(kGunIs) / sizeof(kGunIs[0]) == size_t(kGunCount));
int g_place[kGunCount] = {0, 1, 2, 3, 4, 5};  // which gun hangs where
bool g_noGun[kGunCount] = {};
void armourerGone() { if (g_armourer.p.valid()) gone(g_armourer.p); const bool busy = g_armourer.busy; g_armourer = {}, g_armourer.busy = busy; for (bool& b : g_noGun) b = false; }
void roomGone() {
    ++g_epoch;
    for (Made& m : g_made) gone(m.o);
    g_made.clear();
    letModelsGo();
    g_state.clear();
    armourerGone();
    g_restDone = true;
}
float g_worst = 0;
bool make(int i) {  // worker fiber. Its model is in
    const Piece p = g_plan[size_t(i)];
    const Model& m = model(p.part);
    const int epoch = g_epoch;
    const double t0 = util::now();
    Made x;
    x.piece = i;
    float d = 0;
    const bool ok = put(m, toWorld(p.mid), v3(p.turn.x, p.turn.y, p.turn.z + g_yaw), &x.o, &d);
    if (epoch != g_epoch) { if (ok) gone(x.o); return false; }  // the room went meanwhile
    g_state[size_t(i)] = ok ? 1 : 2;
    if (!ok) {
        if (PropWant* w = wantOf(p.part)) w->bad = true;
        util::log("skybase: %s was not made (%.1f s): not asked for again", m.name, util::now() - t0);
        return false;
    }
    dress(x.o, p.look, p.solid);
    g_made.push_back(x), g_worst = std::max(g_worst, d);
    return true;
}
int nextReady(int stage) {  // a piece of that stage whose model is in; a gun only when all of it is
    for (size_t i = 0; i < g_plan.size(); ++i) {
        const int part = g_plan[i].part;
        if (g_state[i] || stageOf(part) != stage) continue;
        const PropWant* w = wantOf(part);
        if (!w || w->bad) { g_state[i] = 2; continue; }
        if (!w->in) continue;
        if (stage == 3) {
            const int gun = (part - kGunsFrom) / kGunParts;
            bool whole = true;
            for (int k = 0; k < kGunParts && whole; ++k) if (hung(kGuns[gun][k])) { const PropWant* q = wantOf(kGunsFrom + gun * kGunParts + k); whole = q && q->in && !q->bad; }
            if (!whole) continue;
        }
        return int(i);
    }
    return -1;
}
std::string leftOut() {
    std::string s;
    int parts = 0;
    const char* first = "";
    for (const PropWant& w : g_want) if (!w.in) { if (w.stage < 3) s += util::fmt(" %s%s;", w.name, w.bad ? " (failed)" : ""); else if (!parts++) first = w.name; }
    if (parts) s += util::fmt(" %d gun parts (the first: %s);", parts, first);
    return s;
}
struct Built { int made = 0, asked = 0; bool firm = false; std::string missing; };
Built build(const std::function<bool(float)>& step) {  // worker fiber, you are there already and frozen. step: how far along; false stops it. At most 6 s for models
    Built b;
    roomGone();
    plan();
    for (int g = 0; g < kGunCount; ++g) g_place[g] = g;
    g_byDay = dayNow();
    g_from = util::now(), g_worst = 0, g_restDone = g_restJob = g_plainGuns = false;
    wantAll();
    b.asked = int(g_plan.size());
    const auto secs = [] { return util::now() - g_from; };
    util::log("skybase: %d pieces of %zu models asked for", b.asked, g_want.size());
    for (; !allIn(1) && secs() < 6.0; pause(0.03)) { askFor(2, util::now()); if (!step(0.1f)) return b; }
    if (!allIn(1)) { b.missing = leftOut(); util::log("skybase: after %.1f s the floor and walls are not all there:%s", secs(), b.missing.c_str()); return b; }
    util::log("skybase: the models of floor and walls in after %.1f s", secs());
    for (int i; (i = nextReady(1)) >= 0;) { askFor(2, util::now()); if (!make(i)) { b.missing = " a piece of floor or walls was not made;"; return b; } if (!step(0.4f)) return b; }
    b.firm = true;
    for (size_t i = 0; i < g_plan.size(); ++i) b.firm = b.firm && (stageOf(g_plan[i].part) != 1 || g_state[i] == 1);
    util::log("skybase: floor and walls made after %.1f s", secs());
    while (secs() < 9.0) {
        askFor(2, util::now());
        if (!step(0.8f)) return b;
        if (const int i = nextReady(2); i >= 0) { const double t0 = util::now(); make(i); if (util::now() - t0 > 2.0) break; }
        else if (allIn(2) || secs() > 6.0) break;
        else pause(0.03);
    }
    b.made = int(g_made.size());
    util::log("skybase: %d of %d pieces after %.1f s, the worst %.3f m off; the guns and the rest come while you are there", b.made, b.asked, secs(), g_worst);
    return b;
}
void refill();
void armJob();
void plainGuns(const char* why) {  // no guns to hang there: bags and holsters, as in any gun store
    g_plainGuns = true;
    util::log("skybase: the guns for the wall: %s: bags and holsters instead", why);
    for (size_t i = 0; i < g_plan.size(); ++i) if (stageOf(g_plan[i].part) == 3) g_state[i] = 2;
    for (size_t k = g_made.size(); k-- > 0;) if (stageOf(g_plan[size_t(g_made[k].piece)].part) == 3) gone(g_made[k].o), g_made.erase(g_made.begin() + long(k));
    for (PropWant& w : g_want) if (w.stage == 3) game::releaseModel(w.key), w.bad = true;
    for (const int g : {kBags, kPouches}) {
        const Model& m = kGoods[g];
        g_plan.push_back({good(g), v3(-kShopX + (g == kBags ? 1.05f : -1.05f), kPanelY + (m.hi.y - m.lo.y) / 2 + 0.01f, 2.45f - (m.hi.z - m.lo.z) / 2), v3(0, 0, 180), kPlain, false});
    }
    wantAll();
}
int gunOf(size_t piece) { const int p = g_plan[piece].part; return stageOf(p) == 3 ? (p - kGunsFrom) / kGunParts : -1; }
bool wholeGun(int gun, std::string* missing = nullptr) {
    bool all = !g_noGun[gun];
    for (int k = 0; k < kGunParts; ++k) if (hung(kGuns[gun][k])) if (const PropWant* q = wantOf(kGunsFrom + gun * kGunParts + k); !q || !q->in || q->bad) { all = false; if (missing) *missing += util::fmt(" %s", kGuns[gun][k].m.name); }
    return all;
}
void dropGun(int gun, const char* why) {  // off the wall again, wherever it hangs; another one takes its place
    if (std::exchange(g_noGun[gun], true)) return;
    util::log("skybase: %s for the wall: %s", kGunNames[gun], why);
    for (size_t k = g_made.size(); k-- > 0;) if (gunOf(size_t(g_made[k].piece)) == gun) gone(g_made[k].o), g_made.erase(g_made.begin() + long(k));
    for (size_t i = 0; i < g_plan.size(); ++i) if (gunOf(i) == gun) g_state[i] = 2;
    if (g_armourer.done) refill();
}
void refill() {  // every place whose gun didn't come gets one that did
    int next = -1, good_ = 0;
    for (int g = 0; g < kGunCount; ++g) good_ += wholeGun(g);
    if (!good_) { if (!g_plainGuns) plainGuns("none of them came"); return; }
    for (int at = 0; at < kGunCount; ++at) if (g_noGun[g_place[at]]) {
        do next = (next + 1) % kGunCount; while (!wholeGun(next));
        util::log("skybase: place %d on the wall: %s instead of %s", at + 1, kGunNames[next], kGunNames[g_place[at]]);
        g_place[at] = next, hangGun(next, at);
    }
    g_state.resize(g_plan.size(), 0);
}
void gunTick(double now) {  // one gun after the other, 6 s at most each
    Armourer& a = g_armourer;
    if (a.done || a.busy || g_plainGuns) return;
    if (a.gun >= 0) {
        std::string missing;
        const bool in = wholeGun(a.gun, &missing);
        if (!in && !g_noGun[a.gun] && now - a.since < 6.0) return;
        if (in) util::log("skybase: %s for the wall: all of it in after %.1f s", kGunNames[a.gun], now - a.since);
        else dropGun(a.gun, util::fmt("not in after 6 s:%s", missing.c_str()).c_str());
    }
    if (++a.gun >= kGunCount) {
        a.done = true;
        if (a.p.valid()) gone(a.p), a.p = Ped{};
        refill();
        return;
    }
    a.since = now;
    if (wholeGun(a.gun)) return;
    a.busy = true, a.epoch = g_epoch;
    if (!jobs::post("A gun for the wall", [] { armJob(); })) a.busy = false;
}
void armJob() {  // worker fiber: the next gun into their hands
    Armourer& a = g_armourer;
    const int epoch = g_epoch, gun = a.gun;
    const auto here = [&] { return epoch == g_epoch && a.epoch == g_epoch && g_on && !g_going && !g_leaving && !flying(); };
    bool given = false, held = false;
    if (here()) {
        Ped p = a.p;
        if (!p.valid() || !game::exists(p)) {
            p = Ped{};
            if (standAt("s_m_x_aa_ammunationcity_00", v3(-kShopX, -kHalfY - 2.5f, 1.02f), 0.f, &p)) {
                ENTITY::FREEZE_ENTITY_POSITION(p, TRUE), ENTITY::SET_ENTITY_COLLISION(p, FALSE, FALSE, FALSE);
                if (here()) a.p = p;
                else gone(p), p = Ped{};
            }
        } else weapons::clearGuns(p);
        if (p.valid() && here()) given = weapons::giveTo(p, kGunIs[gun]), held = given && here() && weapons::equip(p, kGunIs[gun]);
        util::log("skybase: %s for the wall: somebody %d, given %d, in the hands %d", kGunNames[gun], p.valid(), given, held);
    }
    a.since = util::now(), a.busy = false;
}
void restJob() {  // worker fiber, half a second at most: nothing else has to wait for it
    const int epoch = g_epoch;
    for (const double end = util::now() + 0.5; util::now() < end && epoch == g_epoch && g_on && !g_going && !g_leaving && !flying();) {
        int i = nextReady(2);
        const bool gun = i < 0;
        if (gun) i = nextReady(3);
        if (i < 0) break;
        const int which = gun ? (g_plan[size_t(i)].part - kGunsFrom) / kGunParts : 0;
        const double t0 = util::now();
        if (make(i) || epoch != g_epoch || !gun || g_plainGuns) continue;
        if (util::now() - t0 > 5.0) plainGuns("one part held everything up");  // the others would too
        else dropGun(which, "a part was not made");
    }
    g_restJob = false;
}
void laterTick(double now) {  // you are there: what was not in time
    static double s_next = 0;
    static int s_said = -1;
    if (g_restDone) s_said = -1;
    if (g_restDone || g_restJob || (now < s_next && s_next - now < 2.0)) return;
    s_next = now + 0.2;
    askFor(3, now);
    const double t = now - g_from;
    int guns = 0;  // how many of the wall's models are in
    for (const PropWant& w : g_want) guns += w.stage == 3 && w.in;
    if (guns != s_said && (guns == 0 || allIn(3))) s_said = guns, util::log("skybase: %d gun parts for the wall in after %.1f s", guns, t);
    if (allIn(2) || t > 12.0) gunTick(now);
    if (nextReady(2) >= 0 || nextReady(3) >= 0) {
        if (jobs::queued()) return;  // only what is waiting: the job that runs now may be a long one, and this one simply comes after it
        g_restJob = true;
        if (!jobs::post("The rest of the skybase", [] { restJob(); })) g_restJob = false;
        return;
    }
    bool open_ = false;
    for (const char c : g_state) open_ = open_ || !c;
    if ((open_ && t < 75.0) || (!g_armourer.done && !g_plainGuns && t < 75.0)) return;
    const std::string out = leftOut();
    util::log("skybase: all in after %.1f s: %zu of %zu pieces; left out:%s", t, g_made.size(), g_plan.size(), out.empty() ? " nothing" : out.c_str());
    if (g_armourer.p.valid()) gone(g_armourer.p), g_armourer.p = Ped{};
    g_armourer.done = true;
    letModelsGo();
    g_restDone = true;
}
int piecesThere() { int n = 0; for (const Made& m : g_made) n += game::exists(m.o); return n; }
bool floorAt(float x, float y, float* z) {  // the floor's height there, in the room's own measure
    Entity skip = game::me();
    float from = 1.5f;
    for (int i = 0; i < 4; ++i) {
        Vector3 at;
        Entity what;
        if (game::ray(toWorld(v3(x, y, from)), toWorld(v3(x, y, -1.f)), skip, false, &at, &what) != 1) return false;
        if (what.valid() && yes(ENTITY::IS_ENTITY_A_PED(what))) { skip = what, from = at.z - g_base.z + 0.02f; continue; }
        *z = at.z - g_base.z;
        return true;
    }
    return false;
}
