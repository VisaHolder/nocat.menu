// The skybase: where the gun range and the helipad stand, as plain tables. Included by ported_skybase_room.inl before plan(), which calls rangePlan(). What
// happens there is in ported_skybase_range_play.inl.
//
// Each of the two is measured from its own zero: x to the right and y to the front as in the hall. To move one, change its line in kSites: where its zero is
// in the hall's measure, its floor's height, and a turn: 0 the range leads to the left, 90 to the shops' side.
//   the range: 5 m wide, 20.5 m long: a deck, a railing, a covered lane open at both sides, a wall at its end; the targets hang from its ceiling
//   the pad:   the tower's own, round, 18 m across, with its H and its lights: only the helicopter is ours
struct Site { float x, y, z, yaw; };
enum { kAtRange, kAtPad };
constexpr Site kSites[] = {{kOwn ? 900.f : 7.60f, 6.00f, kRoofZ + 0.06f, 90.f}, {kOwn ? 9.f - 12.93f : -31.93f, kOwn ? 0.f : -0.30f, kPadZ, 0.f}};  // our own: no range yet
struct SitePiece { int site, part; float x, y, z, pitch, yaw; Look look; bool solid; };
constexpr float kLaneY = -1.687f, kLaneTop = 2.95f;  // the lane's middle, and the underside of its ceiling
constexpr float kLineX = -5.40f, kDeckEnd = 0.76f;   // the railing you shoot over, and the one at the deck's open side
constexpr float kNearX = -14.9f, kFarX = -19.5f;     // the targets that turn to you, and the two that slide
constexpr float kPadX = 12.93f, kPadHalf = 7.49f;    // the pad's middle (its y is 0)
constexpr int kRangeOwn = 9;                         // what ported_skybase_range_play.inl makes, and two to spare
constexpr SitePiece kSitePieces[] = {
    // the deck and the lane: floor, ceiling, the wall at the end, one line of light, two railings
    {kAtRange, kSlab, -2.940f, kLaneY, -0.050f, 0, 0, kPlain, true}, {kAtRange, kSlab, -7.936f, kLaneY, -0.050f, 0, 0, kPlain, true}, {kAtRange, kSlab, -12.932f, kLaneY, -0.050f, 0, 0, kPlain, true}, {kAtRange, kSlab, -17.928f, kLaneY, -0.050f, 0, 0, kPlain, true},
    {kAtRange, kSlab, -2.940f, kLaneY, 3.000f, 0, 0, kPlain, true}, {kAtRange, kSlab, -7.936f, kLaneY, 3.000f, 0, 0, kPlain, true}, {kAtRange, kSlab, -12.932f, kLaneY, 3.000f, 0, 0, kPlain, true}, {kAtRange, kSlab, -17.928f, kLaneY, 3.000f, 0, 0, kPlain, true},
    {kAtRange, kSlab, -20.450f, kLaneY, 0.545f, 90, 90, kPlain, true},
    {kAtRange, good(kStrip), -8.40f, kLaneY, kLaneTop - 0.130f, 180, 0, kLine, false},
    {kAtRange, kRail, kLineX, kLaneY, 0.50f, 0, 90, kPlain, true}, {kAtRange, kRail, -2.90f, kDeckEnd, 0.50f, 0, 0, kPlain, true},
};
Vector3 siteToRoom(int site, const Vector3& p) { const Site& s = kSites[site]; const Vector3 r = spin(p, v3(0, 0, s.yaw)); return v3(s.x + r.x, s.y + r.y, s.z + r.z); }
Vector3 roomToSite(int site, const Vector3& p) { const Site& s = kSites[site]; return spin(v3(p.x - s.x, p.y - s.y, p.z - s.z), v3(0, 0, -s.yaw)); }
Vector3 siteToWorld(int site, const Vector3& p) { return toWorld(siteToRoom(site, p)); }
void rangePlan() {
    for (const SitePiece& q : kSitePieces) g_plan.push_back({q.part, siteToRoom(q.site, v3(q.x, q.y, q.z)), v3(q.pitch, 0, q.yaw + kSites[q.site].yaw), q.look, q.solid});
}
bool onDeck(const Vector3& room) { const Vector3 r = roomToSite(kAtRange, room); return r.x > kLineX - 0.4f && r.x < -1.2f && std::fabs(r.y - kLaneY) < 2.9f && r.z > -0.6f && r.z < kLaneTop; }
bool inRange(const Vector3& room) {  // the range's own deck, and the pad
    const Vector3 a = roomToSite(kAtRange, room), b = roomToSite(kAtPad, room);
    return onDeck(room) || (a.x > -1.3f && a.x < 0.6f && std::fabs(a.y - kLaneY) < 2.9f && a.z > -0.6f && a.z < kLaneTop) || (std::hypot(b.x - kPadX, b.y) < 9.5f && b.z > -0.6f && b.z < 5.f);
}
// The roof itself: its edge, all round (a glass railing stands on it).
constexpr float kTowerRim[][2] = {{16.1f, -1.0f}, {14.6f, 4.2f}, {11.3f, 8.5f}, {6.7f, 11.2f}, {2.2f, 12.6f}, {-1.8f, 13.3f}, {-4.0f, 13.8f}, {-8.3f, 15.0f}, {-14.0f, 15.5f}, {-17.6f, 15.9f}, {-19.8f, 15.9f}, {-24.9f, 15.6f}, {-30.2f, 13.7f}, {-34.5f, 9.9f}, {-37.2f, 4.8f}, {-38.2f, -1.0f}, {-37.0f, -6.7f}, {-33.6f, -11.5f}, {-28.9f, -14.7f}, {-23.6f, -16.1f}, {-19.1f, -16.8f}, {-15.3f, -17.3f}, {-11.7f, -17.6f}, {-8.2f, -18.1f}, {-4.3f, -18.7f}, {0.2f, -18.6f}, {5.3f, -17.9f}, {10.2f, -15.7f}, {14.0f, -11.7f}, {16.1f, -6.6f}};
constexpr float kOwnRim[][2] = {{22.5f, 14.6f}, {-22.5f, 14.6f}, {-22.5f, -13.4f}, {22.5f, -13.4f}};
constexpr const float (*kRim)[2] = kOwn ? kOwnRim : kRealHall ? kTowerRim : kFloatRim;
constexpr size_t kRims = kOwn ? std::size(kOwnRim) : kRealHall ? std::size(kTowerRim) : std::size(kFloatRim);
float rimAway(const Vector3& r) {  // metres to the edge; below 0: outside
    bool in = false;
    float d = 99.f;
    for (size_t i = 0, k = kRims - 1; i < kRims; k = i++) {
        const float ax = kRim[k][0], ay = kRim[k][1], bx = kRim[i][0], by = kRim[i][1];
        if ((ay > r.y) != (by > r.y) && r.x < (bx - ax) * (r.y - ay) / (by - ay) + ax) in = !in;
        const float ex = bx - ax, ey = by - ay, u = std::clamp(((r.x - ax) * ex + (r.y - ay) * ey) / (ex * ex + ey * ey), 0.f, 1.f);
        d = std::min(d, std::hypot(r.x - ax - ex * u, r.y - ay - ey * u));
    }
    return in ? d : -d;
}
bool onRoof(const Vector3& r) { return r.z > kRoofZ - 0.6f && r.z < kRoofZ + 12.f && rimAway(r) > -0.6f; }
