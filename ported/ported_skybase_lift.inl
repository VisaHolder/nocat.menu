// The skybase: the lifts. Included by ported_skybase.cpp after the shop. The hall has two doors side by side on each floor: the left one goes to the other
// floor, the right one to the roof, where the range, the parachutes and the helicopter are. One hold of the button, a short black, and you stand there.
struct LiftStop { Vector3 at; float yaw; const char* line; int to; };  // yaw: how you stand when you arrive
constexpr LiftStop kLift[] = {
    // our own building: one door, by the top of the stairs, to the roof and back
    {{-18.0f, -11.9f, kOwnUp + 1.02f}, 180.f, kOwn ? "Roof" : nullptr, 1}, {{-18.0f, -9.0f, kOwnRoof + 1.02f}, 0.f, kOwn ? "Downstairs" : nullptr, 0},
    {{-12.85f, 10.80f, 1.02f}, 173.f, "Upstairs", 4}, {{-10.42f, 10.46f, 1.02f}, 173.f, "Roof", 6},
    {{-12.85f, 10.80f, 5.02f}, 173.f, "Downstairs", 2}, {{-10.42f, 10.46f, 5.02f}, 173.f, "Roof", 6},
    {{kRoofDoors[0] - 1.28f, kRoofDoors[1], kRoofZ + 1.02f}, 180.f, "Downstairs", 5}, {{kRoofDoors[0] + 1.15f, kRoofDoors[1], kRoofZ + 1.02f}, 180.f, "Helipad", 8},
    {{-11.60f, -1.30f, kPadZ + 1.02f}, 90.f, "Down to the roof", 7}};
void liftJob(int to) {  // worker fiber
    const LiftStop& s = kLift[to];
    const Ped me = game::me();
    dark();
    g_making2 = true;  // the roof is only made for who is up there
    ENTITY::FREEZE_ENTITY_POSITION(me, TRUE);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me, toWorld(s.at), FALSE, FALSE, FALSE, -1.0f);
    ENTITY::SET_ENTITY_HEADING(me, facing(s.yaw));
    float z = 0;
    bool holds = false;
    for (const double end = util::now() + 8.0; util::now() < end && !holds; pause(0.05)) {
        STREAMING::REQUEST_COLLISION_AT_COORD(toWorld(s.at));
        holds = floorAt(s.at.x, s.at.y, &z, s.at.z - 1.02f) && std::fabs(z - (s.at.z - 1.02f)) < 0.4f;
    }
    pause(0.3);
    if (!kRealHall && !kOwn && to == 6) for (const double end = util::now() + 9.0; util::now() < end && (open_(2) || !roofIn()); pause(0.05)) beat(5.0);
    if (!kRealHall && !kOwn && to == 6 && !roofIn()) util::log("skybase: the lift: the roof did not come: back down"), holds = false;
    g_making2 = false;
    ENTITY::FREEZE_ENTITY_POSITION(me, FALSE);
    bool stands = holds;
    if (!holds) util::log("skybase: the lift: no floor at stop %d", to), stands = onFloor(), ENTITY::FREEZE_ENTITY_POSITION(me, FALSE);
    g_going = false;
    g_fade.in();
    if (!stands) leaveSoon("the lift found no floor");
}
bool liftSpots(double now, const Vector3& at) {  // true: you stand at one
    for (int i = 0; i < int(std::size(kLift)); ++i) {
        if (kOwn != (i < 2)) continue;
        if (!kRealHall && i >= 7) break;  // up there the pad lies on the roof itself
        const LiftStop& s = kLift[i];
        if (std::hypot(at.x - s.at.x, at.y - s.at.y) > 1.05f || std::fabs(at.z - s.at.z) > 1.0f) continue;
        if (!spotTick(now, 40 + i, s.line)) return true;
        g_going = true;
        const int to = s.to;
        if (!jobs::post("Lift", [to] { liftJob(to); })) g_going = false;
        return true;
    }
    return false;
}
