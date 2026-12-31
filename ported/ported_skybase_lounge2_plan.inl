// The skybase: the lounge's table (ported_skybase_lounge2_parts.inl) put into the room's own plan, so that its pieces are made, lit, counted and cleared with
// the room. Included by ported_skybase_lounge2.inl.
constexpr float kBallR = 0.0356f, kClothZ = 0.7725f, kBallZ = kClothZ + kBallR;
Vector3 from(int place, float x, float y, float z) {  // a point of a place, in the room's measure
    const PlaceRow& p = kPlaces[place];
    const Vector3 r = spin(v3(x, y, 0), v3(0, 0, p.yaw));
    return v3(p.x + r.x, p.y + r.y, p.z + z);
}
Vector3 into(int place, const Vector3& r) {  // and back
    const PlaceRow& p = kPlaces[place];
    if (std::fabs(r.z - p.z - 1.f) > 1.4f) return v3(999.f, 999.f, r.z - p.z);  // on the other floor
    const Vector3 q = spin(v3(r.x - p.x, r.y - p.y, 0), v3(0, 0, -p.yaw));
    return v3(q.x, q.y, r.z - p.z);
}
struct Flat { float x, y; };
Flat rackSpot(int ball) {  // on the table, in its own measure
    if (!ball) return {0.f, 0.615f};
    static constexpr int kOrder[15] = {1, 9, 2, 3, 8, 10, 11, 4, 12, 5, 6, 13, 14, 7, 15};  // the 8 in the middle, one of each kind at the back corners
    int at = 0;
    while (kOrder[at] != ball) ++at;
    int row = 0;
    while (at > row) at -= ++row;
    constexpr float d = 2 * kBallR + 0.0004f;
    return {(float(at) - float(row) * 0.5f) * d, -0.615f - float(row) * d * 0.8660f};
}
void loungePlan() {
    // On the TV while nobody plays: a ball game between two players, of the sign's own light bars sunk into the screen. The games you play are drawn over it.
    const auto onScreen = [](int part, float x, float z, bool ball) { g_plan.push_back({part, from(kAtTv, x, ball ? 0.0975f : -0.1705f, z), v3(ball ? 0.f : 90.f, 0, kPlaces[kAtTv].yaw + (ball ? 0.f : -90.f)), kWhite, false}); };
    onScreen(kShort, -1.24f, 1.52f, false), onScreen(kShort, 1.24f, 1.98f, false), onScreen(kShort, 0.f, 1.345f, false), onScreen(kShort, 0.f, 2.095f, false), onScreen(kShort, 0.62f, 1.86f, true);
    const auto add = [](int part, int place, float x, float y, float z, float pitch, float yaw, Look look, bool solid, bool unseen = false) { g_plan.push_back({part2(part), from(place, x, y, z), v3(pitch, 0, kPlaces[place].yaw + yaw), look, solid, 0, false, unseen}); };
    for (const ThingRow& t : kThings) add(t.part, t.place, t.x, t.y, t.z, t.pitch, t.yaw, t.lamp ? kWarm : kPlain, t.solid, t.unseen);
    const auto byFoot = [](int part, const SetRow& s) {  // the table has the point its file counts from, the plan wants the middle of its box
        const Model& m = model(part);
        const Vector3 c = spin(v3((m.lo.x + m.hi.x) / 2, (m.lo.y + m.hi.y) / 2, 0), v3(0, 0, s.yaw));
        g_plan.push_back({part, from(s.place, s.x + c.x, s.y + c.y, s.z + (m.lo.z + m.hi.z) / 2), v3(0, 0, kPlaces[s.place].yaw + s.yaw), s.lamp ? kWarm : kPlain, s.solid});
    };
    for (const SetRow& s : kSetRows) byFoot(part2(s.part), s);
    for (const SetRow& s : kLoungeRows) byFoot(lounge(s.part), s);
    for (int b = 0; b < 16; ++b) { const Flat s = rackSpot(b); add(kBall0 + b, kAtPool, s.x, s.y, kBallZ, 0, 0, kPlain, false); }
}
const std::vector<BaseLamp>& loungeLamps() {  // in the room's measure, for lampsTick
    static const std::vector<BaseLamp> all = [] { std::vector<BaseLamp> v; for (const GlowRow& g : kGlowRows) { const Vector3 p = from(g.place, g.x, g.y, g.z); v.push_back({p.x, p.y, p.z, g.r, g.g, g.b, g.range, g.day, g.night}); } return v; }();
    return all;
}
Object piece2(int part) {  // the made one, or none
    for (const Made& m : g_made) if (g_plan[size_t(m.piece)].part == part2(part)) return m.o;
    return Object{};
}
bool there2(int part) { const Object o = piece2(part); return o.valid() && game::exists(o); }
