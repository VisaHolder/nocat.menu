// The skybase: the barber's and tattooist's corner put down. Included by ported_skybase_room.inl right before plan().
void looksPlan() {
    if (kOwn) return;  // there the two shops stand complete in the building's own table
    const auto at = [](float x, float y, float z) { const Vector3 r = spin(v3(x, y, 0), v3(0, 0, kLooksCorner.yaw)); return v3(kLooksCorner.x + r.x, kLooksCorner.y + r.y, z); };
    for (int i = 0; i < kLooksParts; ++i) {
        const LooksThing& t = kLooksThings[i];
        const Vector3 c = spin(v3((t.lo[0] + t.hi[0]) / 2, (t.lo[1] + t.hi[1]) / 2, (t.lo[2] + t.hi[2]) / 2), v3(0, 0, t.yaw));
        g_plan.push_back({kLooksFrom + i, at(t.x + c.x, t.y + c.y, t.z + c.z), v3(0, 0, kLooksCorner.yaw + t.yaw), kPlain, t.solid});
    }
    const Vector3 l = at(kLooksLight.x, kLooksLight.y, 0);
    spotAt(l.x, l.y);
}
