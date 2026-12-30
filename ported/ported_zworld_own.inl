// The zombie city has some 250 zombies of its own, two models that stand and sway at its corners and obey no order. Included by ported_zworld.cpp. While you are
// in there they are hidden and frozen, as Survival does it: not deleted, its map sends a new one for each that goes. Ours walk about instead: Zombie World's,
// or without it a few peaceful ones (g_walk): the same makers and the same mind, only that they notice nobody. Nothing else of Zombie World comes with those.
struct Own { Ped p; bool still = false, hid = false; double since = 0; };  // still: frozen before too; since: first seen by us
std::vector<Own> g_own;
std::unordered_map<uint64_t, bool> g_ownKnown;  // handles looked at: one of them or not
struct OwnCost { double sum = 0, worst = 0; int n = 0; } g_ownCost;  // this, and with g_walk all of it
uint64_t keyOf(const Entity& e) { return e.a * 0x9E3779B97F4A7C15ull ^ e.b; }
bool ownModel(uint64_t m) { return m == 0xCF33E8150110E5C8ull || m == 0xFBC06C02C6060292ull; }
bool ownHidden(const Entity& e) { for (const Own& o : g_own) if (o.p == e) return o.hid; return false; }
int ownCount(bool hid) { int n = 0; for (const Own& o : g_own) n += o.hid == hid && game::exists(o.p) && !dead(o.p); return n; }
bool survival() {
#if __has_include("ported_survive.cpp")
    return nocat::ported_survive::on();  // it puts them aside itself
#else
    return false;
#endif
}
bool ownTime() { return !survival() && zp::on() && zp::within(game::coords(game::me())); }  // behind the black screen on the way in and out too
void ownHide(Own& o) {
    if (!o.hid) o.still = game::nativeOk(kIsFrozen) && yes(vh::invoke<BOOL>(kIsFrozen, o.p));
    vanish(o.p);
    ENTITY::FREEZE_ENTITY_POSITION(o.p, TRUE);
    AUDIO::STOP_PED_SPEAKING(o.p, TRUE);
    o.hid = true;
}
void ownOff() {  // the city goes, Survival begins, the menu goes: as they were
    int n = 0;
    for (const Own& o : g_own) if (o.hid && game::exists(o.p)) {
        ENTITY::SET_ENTITY_COLLISION(o.p, TRUE, TRUE, FALSE);
        if (!o.still) ENTITY::FREEZE_ENTITY_POSITION(o.p, FALSE);
        ENTITY::SET_ENTITY_VISIBLE(o.p, TRUE);
        AUDIO::STOP_PED_SPEAKING(o.p, FALSE);
        ++n;
    }
    if (!g_own.empty()) util::log("zworld: %d of the city's own zombies given back, %zu were known", n, g_own.size());
    g_own.clear(), g_ownKnown.clear();
}
bool ownFreed(const Ped& p) {  // one of ours on that list, frozen by it: off the list, and it walks
    for (size_t i = 0; i < g_own.size(); ++i) if (g_own[i].p == p && g_own[i].hid) {
        ENTITY::SET_ENTITY_COLLISION(p, TRUE, TRUE, FALSE);
        ENTITY::FREEZE_ENTITY_POSITION(p, FALSE);
        ENTITY::SET_ENTITY_VISIBLE(p, TRUE);
        g_own.erase(g_own.begin() + long(i));
        g_ownKnown[keyOf(p)] = false;
        util::log("zworld: one of ours was hidden with the city's own: it walks again");
        return true;
    }
    return false;
}
void ownTick(double now) {
    if (g_own.empty() && !zp::on()) return;
    if (!ownTime()) return ownOff();
    const bool dark = g_dark || yes(CAM::IS_SCREEN_FADED_OUT());
    static Entity s_all[1024];
    static int s_n = 0, s_at = 0;
    static double s_next = 0;
    if (s_at >= s_n && (now >= s_next || s_next - now > 2.0)) {
        s_next = now + (dark ? 0.1 : 0.7), s_at = 0, s_n = std::clamp(nocatAll(0, s_all, 1024), 0, 1024);
        if (g_ownKnown.size() > 3000) g_own.erase(std::remove_if(g_own.begin(), g_own.end(), [](const Own& o) { return !game::exists(o.p); }), g_own.end()), g_ownKnown.clear();
    }
    const double from = msNow();  // in the dark as many as fit in a good millisecond, tick after tick
    if (!g_creating && !(g_making.valid() && game::exists(g_making)) && !g_busy) for (int looked = 0; s_at < s_n && looked < (dark ? 1024 : 12) && msNow() - from < 0.8;) {  // (one of ours is made just now: the same models)
        const Ped e = s_all[s_at++];
        const uint64_t k = keyOf(e);
        if (g_ownKnown.count(k)) continue;
        ++looked;
        if (e == game::me() || !game::exists(e)) continue;
        const bool one = ownModel(game::modelOf(e)) && !ours(e) && !game::spawnedByKerosene(e) && !bodyguards::isBodyguard(e);
        g_ownKnown[k] = one;
        if (one && std::none_of(g_own.begin(), g_own.end(), [&](const Own& o) { return o.p == e; })) g_own.push_back({e, false, false, now});
    }
    // Behind the black screen all at once; else far off or where you don't look, and after four seconds in any case: better gone than a statue.
    static size_t s_turn = 0;
    const Vector3 you = game::coords(game::me());
    int hid = 0;
    for (int k = 0, most = dark ? int(g_own.size()) : std::min(6, int(g_own.size())); k < most && hid < (dark ? 400 : 2) && msNow() - from < 1.4; ++k) {
        if (s_turn >= g_own.size()) s_turn = 0;
        Own& o = g_own[s_turn++];
        if (!game::exists(o.p) || (o.hid && !yes(ENTITY::IS_ENTITY_VISIBLE(o.p))) || dead(o.p) || ours(o.p) || o.p == g_making || game::spawnedByKerosene(o.p)) continue;
        const Vector3 at = game::coords(o.p);
        if (!dark && !o.hid && now - o.since < 4.0 && flat(at, you) < 80.f && visible(game::vec(at.x, at.y, at.z - 1.f))) continue;
        ownHide(o), ++hid;
    }
}

// ---- the city without Zombie World ----
bool g_walkReady = false;
void walkGone() {  // ours are taken away, what they were made of is let go
    gone(std::exchange(g_making, Ped{}));
    for (const Dead& z : std::exchange(g_z, {})) attackDrop(z.p), gone(z.p);
    for (const Look& l : g_looks) game::releaseModel(l.key);
    g_looks.clear(), g_noises.clear();
    g_horde = Horde{};
}
bool g_ahead = false;  // the two models are asked for, and nobody has them on a list yet
constexpr const char* kWalkers[] = {"ag_beuz_m_00", "ag_beuz_f_00"};
void aheadOff() { if (std::exchange(g_ahead, false)) for (const char* name : kWalkers) game::releaseModel(util::modelKey(name)); }
void walkOff() {
    if (!g_walk) return;
    ++g_epoch;
    g_walk = g_walkReady = g_city = false;
    util::log("zworld: the city's walkers go: %d were there, a tick %.3f ms on average, %.2f at most", living(), g_ownCost.n ? g_ownCost.sum / g_ownCost.n : 0.0, g_ownCost.worst);
    walkGone();
    g_cityAt.clear();
    resetSpawn();
}
void walkTick(double now) {  // only while Zombie World is off
    if (g_walk && !ownTime()) return walkOff();
    if (g_ahead && !zp::on()) aheadOff();  // it came to nothing
    if (!zp::there() || survival() || !ownTime()) return;  // on the way out they stay until you are out
    if (!g_walk) {
        walkGone();
        g_walk = g_city = true, g_walkReady = false, g_cityAt.clear(), g_ownCost = {};
        resetSpawn();
        const uint32_t epoch = ++g_epoch;
        if (!jobs::post("Zombies", [epoch] { if (epoch != g_epoch) return; loadLooks(); if (epoch == g_epoch && citySpots(epoch)) g_walkReady = true; })) g_walk = g_city = false;
        return;
    }
    const Ped me = game::me();
    if (!g_walkReady || !game::exists(me)) return;
    mindTick(now, me, dead(me));
    if (!yes(CAM::IS_SCREEN_FADED_OUT())) spawnTick(now, me);
}
void walkFill(uint32_t epoch, int want, double end) {  // worker fiber, behind the black screen
    const Vector3 you = game::coords(game::me());
    const float yaw = lookYaw();
    std::vector<std::pair<Ped, double>> fresh;  // made, not looked at yet: what they wear is known some frames later
    const auto look = [&](double older) {
        while (!fresh.empty() && util::now() - fresh.front().second >= older) {
            const Ped p = fresh.front().first;
            fresh.erase(fresh.begin());
            const bool good = dressed(p, nullptr) == 1 || (util::now() < end + 0.3 && fits(p, epoch));  // the first look costs no frame
            if (epoch != g_epoch) return false;
            if (good && game::exists(p)) { ENTITY::SET_ENTITY_VISIBLE(p, TRUE); continue; }
            attackDrop(p), gone(p);
            g_z.erase(std::remove_if(g_z.begin(), g_z.end(), [&](const Dead& z) { return z.p == p; }), g_z.end());
        }
        return true;
    };
    for (int i = 0, bad = 0; living() < want && i < want + 12 && bad < 3 && util::now() < end - 0.25; ++i) {
        Vector3 at;
        if (!streetPoint(i, you, yaw, &at)) continue;
        g_busy = true;  // the city's own are the same two models: nobody is looked at while the game makes one of ours
        Dead z;
        z.p = person(pick(false), at, rnd(0.f, 6.28f));
        if (z.p.valid() && late(z.p, epoch)) return;
        if (epoch != g_epoch) return;
        g_busy = false;
        if (!z.p.valid()) { ++bad; continue; }
        ENTITY::SET_ENTITY_VISIBLE(z.p, FALSE);
        AUDIO::STOP_PED_SPEAKING(z.p, TRUE);
        harmless(z.p);
        attackReady(z.p, false);
        const double now = util::now();
        z.patience = rnd(12.f, 20.f), z.herd = ++g_herd, z.since = now;
        idle(z, game::coords(z.p), now);  // it walks from here on
        g_z.push_back(z);
        g_making = Ped{};
        ++g_count.made;
        fresh.push_back({z.p, now});
        if (i % 3 == 2) WAIT(0);  // the city's own get their turn to be found
        if (epoch != g_epoch || !look(0.12)) return;
    }
    look(0.0);
}
}  // namespace
void streetsAhead() {
    if (g_state != kOff || g_walk || survival()) return;
    g_ahead = true;
    for (const char* name : kWalkers) game::loadModel(util::modelKey(name), 0);
}
int streetsFill(int want, double most) {
    if (g_state != kOff || g_walk || !ownTime()) return 0;
    const double from = util::now();
    walkGone();
    g_walk = g_city = true, g_walkReady = false, g_cityAt.clear(), g_ownCost = {};
    resetSpawn();
    const uint32_t epoch = ++g_epoch;
    for (const char* name : kWalkers) {
        const uint64_t k = util::modelKey(name);
        const bool here = game::loadModel(k, std::max(50, int((most * 0.5 - (util::now() - from)) * 1000.0)));
        if (epoch != g_epoch) { if (here) game::releaseModel(k); return 0; }
        if (here) g_looks.push_back({k, false, name});
    }
    // Too slow, or no ground known yet: walkTick begins anew once you are there, as if nothing had been.
    if (g_looks.empty() || !citySpots(epoch) || epoch != g_epoch) { if (epoch == g_epoch) walkOff(); return 0; }
    g_ahead = false;  // on the list now
    g_you.at = game::coords(game::me());
    walkFill(epoch, std::min(std::max(want, 24), budget()), from + most);
    if (epoch != g_epoch) return 0;
    g_busy = false, g_walkReady = true;
    util::log("zworld: %d walkers in the city's streets after %.1f s, %d of its own hidden", living(), util::now() - from, ownCount(true));
    return living();
}
int streetsCount(float within, int* walking) {
    const Vector3 you = game::coords(game::me());
    int n = 0, w = 0;
    for (const Dead& z : g_z) if (!z.down && game::exists(z.p) && flat(game::coords(z.p), you) <= within) ++n, w += ENTITY::GET_ENTITY_SPEED(z.p) > 0.15f;
    if (walking) *walking = w;
    return n;
}
namespace {
