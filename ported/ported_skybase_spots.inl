#ifndef NOCAT_SKYBASE_SPOTS
#define NOCAT_SKYBASE_SPOTS
// The skybase: its places, by name, for whoever hangs a prompt on one. Included by ported_skybase.cpp after the room.
// room: where you stand there, in the room's own measure (what toRoom() gives); yaw: where you look then, 0 to the view, 90 to the left, -90 to the right.
struct Spot {
    Vector3 room;
    float yaw;
    Vector3 position() const { return toWorld(room); }   // in the world, at your middle
    float heading() const { return facing(yaw); }        // as SET_ENTITY_HEADING takes it
    bool here(const Vector3& r, float reach = 0.85f) const { return std::hypot(r.x - room.x, r.y - room.y) < reach && std::fabs(r.z - room.z) < 1.2f; }  // r in the room's measure
};
Vector3 stoneSpot(float along, float out) { Vector3 r = stoneAt(along, out, 1.02f); return r; }
Spot spotLocker() { return {stoneSpot(kLockerAt, 1.15f), kStoneYaw}; }
Spot spotAmmo() { return {stoneSpot(kAmmoAt, 1.15f), kStoneYaw}; }
Spot spotChutes() { if (kOwn) return {v3(kChutesAt[0], kChutesAt[1] + 1.10f, 1.02f), 180.f}; return {v3(kChutesAt[0], kChutesAt[1] - 1.10f, kRoofZ + 1.02f), kChutesAt[2]}; }
Spot spotWeapons() { return {kBuyAt[0], kBuyYaw}; }
Spot spotClothes() { return {kBuyAt[1], kBuyYaw}; }
#endif
