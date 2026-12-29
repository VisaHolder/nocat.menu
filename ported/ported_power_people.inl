// Shootouts: police in cover, people who keep their feet, your bullets' damage. #included by ported_power.cpp, which names where each comes from.

// ---- bullets don't knock people over, police use cover ----
constexpr int kBulletHit = 1, kCharges = 16, kCover = 102;  // one of what may knock a person down; two of how a person fights
bool g_steady = false, g_copCover = false;
struct Touched { Ped p; double at = 0; bool steady = false, cop = false, charge = false, cover = false; };
std::vector<Touched> g_touched;
bool attribute(const Ped& p, int id) { return yes(PED::_GET_PED_COMBAT_ATTRIBUTE(p, id)); }
void untouch(Touched& t, bool steady, bool cop) {
    if (steady && t.steady) { if (game::exists(t.p)) PED::CLEAR_RAGDOLL_BLOCKING_FLAGS(t.p, kBulletHit); t.steady = false; }
    if (cop && t.cop) {
        if (game::exists(t.p)) PED::SET_PED_COMBAT_ATTRIBUTES(t.p, kCharges, t.charge ? TRUE : FALSE), PED::SET_PED_COMBAT_ATTRIBUTES(t.p, kCover, t.cover ? TRUE : FALSE);
        t.cop = false;
    }
}
void touch(const Ped& p, double now) {
    auto it = std::find_if(g_touched.begin(), g_touched.end(), [&](const Touched& t) { return t.p == p; });
    if (it != g_touched.end() && now - it->at < 5.0) return;
    if (it == g_touched.end()) { Touched t; t.p = p; g_touched.push_back(t); it = g_touched.end() - 1; }
    it->at = now;
    if (g_steady) PED::SET_RAGDOLL_BLOCKING_FLAGS(p, kBulletHit), it->steady = true;
    if (g_copCover && yes(vh::invoke<BOOL>(0xCC532654BF7AE433ull, p))) {  // IS_PED_A_COP
        if (!it->cop) it->charge = attribute(p, kCharges), it->cover = attribute(p, kCover), it->cop = true;
        PED::SET_PED_COMBAT_ATTRIBUTES(p, kCharges, FALSE);
        PED::SET_PED_COMBAT_ATTRIBUTES(p, kCover, TRUE);
    }
}
void peopleTick(double now) {
    static double s_next = 0;
    static bool s_steady = false, s_cover = false;
    if (!g_steady && !g_copCover && g_touched.empty()) { s_steady = s_cover = false; return; }
    if ((s_steady && !g_steady) || (s_cover && !g_copCover)) for (Touched& t : g_touched) untouch(t, !g_steady, !g_copCover);
    if ((!s_steady && g_steady) || (!s_cover && g_copCover)) for (Touched& t : g_touched) t.at = -100;
    s_steady = g_steady;
    s_cover = g_copCover;
    g_touched.erase(std::remove_if(g_touched.begin(), g_touched.end(), [](const Touched& t) { return (!t.steady && !t.cop && !g_steady && !g_copCover) || !t.p.valid(); }), g_touched.end());
    if ((!g_steady && !g_copCover) || (now < s_next && s_next - now < 1.0)) return;
    s_next = now + 0.5;
    g_touched.erase(std::remove_if(g_touched.begin(), g_touched.end(), [](const Touched& t) { return !game::exists(t.p); }), g_touched.end());
    for (const Ped& p : game::nearbyPeds(150.f, 64)) if (fair(p)) touch(p, now);
}
void peopleBack() {
    for (Touched& t : g_touched) untouch(t, true, true);
    g_touched.clear();
}

// ---- your bullets' damage: a person has a number for each kind of damage they deal, and kind 4 is bullets ----
constexpr uint64_t kGetDealt = 0xF5F81D30CBD8EC18ull, kSetDealt = 0x382010F8E2E729CBull;  // (ped, kind), (ped, kind, number)
constexpr int kBullets = 4;
float g_bulletBy = 1.f, g_bulletOwn = 1.f, g_bulletSet = 1.f;
Ped g_bulletPed;
float bulletDealt(const Ped& p) { return vh::invoke<float>(kGetDealt, p, kBullets); }
bool same(float a, float b) { return std::fabs(a - b) < 0.001f; }
void bulletBack() {  // unless the game wrote its own since
    if (game::exists(g_bulletPed) && same(bulletDealt(g_bulletPed), g_bulletSet)) vh::invoke<void>(kSetDealt, g_bulletPed, kBullets, g_bulletOwn);
    g_bulletPed = Ped{};
}
void bulletTick(const Ped& me, double now) {
    static double s_next = 0;
    const bool on = !same(g_bulletBy, 1.f);
    if (!on && !g_bulletPed.valid()) return;
    if (now < s_next && s_next - now < 1.0) return;
    s_next = now + 0.5;
    if (!game::nativeOk(kGetDealt) || !game::nativeOk(kSetDealt)) return;
    if (g_bulletPed.valid() && (!on || !(g_bulletPed == me))) bulletBack();
    if (!on) return;
    const float cur = bulletDealt(me);
    if (!(cur > 0.f && cur < 1000.f)) return;
    if (!g_bulletPed.valid() || !same(cur, g_bulletSet)) g_bulletOwn = cur;  // the game's own, now or anew
    if (!same(cur, g_bulletOwn * g_bulletBy)) vh::invoke<void>(kSetDealt, me, kBullets, g_bulletOwn * g_bulletBy);
    g_bulletPed = me;
    g_bulletSet = bulletDealt(me);
}
