// Zombie City Survival: the dead themselves. Included by ported_survive.cpp. How they walk and strike is ported_zattack.cpp's; what they take and how many
// come is the table's. They have the game's health only as a cushion: what a shot costs is read from it, and counted here.
constexpr int kCushion = 5000;
struct Dead {
    Ped p;
    float hp = 0;
    int was = kCushion;
    bool runner = false, heavy = false, down = false, sure = false, hurry = true;  // sure: looked at after its fall, it is dead
    float pace = 1.f;
    double strip = 0, next = 0, bite = 0, diedAt = 0, hit = 0;
    Vector3 last{};  // where it is
    // How it gets on: its way to you, both places, and when that was. It gets on when the way is shorter, or when both of you have moved.
    struct { float way = 1e9f; Vector3 at{}, you{}; double when = 0; } on;
    double lead = 0, again = 0;  // until then it goes step by step along the known way, to: the next step
    Vector3 to{};
    int faded = 0;
};
std::vector<Dead> g_z;
std::vector<uint64_t> g_models;
size_t g_turn = 0;
double g_perchSince = 0;
int standing() { int n = 0; for (const Dead& z : g_z) n += !z.down; return n; }
bool dead(const Ped& p) { return yes(ENTITY::IS_ENTITY_DEAD(p)) || yes(PED::IS_PED_DEAD_OR_DYING(p, TRUE)); }
bool headHit(const Ped& p) {
    static const uint32_t kHeads[] = {util::joaat("skel_head"), util::joaat("skel_neck1"), util::joaat("skel_neck0"), util::joaat("skel_neck_1"), util::joaat("skel_neck2"), util::joaat("fb_jaw"), util::joaat("ik_head"), 31086u, 21030u, 39317u, 12844u};
    alignas(16) uint64_t cell[2] = {};
    PED::GET_PED_LAST_DAMAGE_BONE(p, reinterpret_cast<Any>(cell));
    const uint32_t bone = uint32_t(cell[0]);
    if (!bone) return false;
    for (const uint32_t h : kHeads) if (bone == h) return true;
    const int i = PED::GET_PED_BONE_INDEX(p, int(bone)), head = PED::GET_PED_BONE_INDEX(p, int(kHeads[0]));
    return i >= 0 && head >= 0 && (i == head || game::dist(ENTITY::GET_WORLD_POSITION_OF_ENTITY_BONE(p, i), ENTITY::GET_WORLD_POSITION_OF_ENTITY_BONE(p, head)) < 0.17f);
}
constexpr int kNoFall = 0x7FFFFFFF;
void finishOff(const Ped& p) {
    PED::SET_PED_CAN_RAGDOLL(p, TRUE);
    vh::invoke<void>(0x302FF5B42792EFE0ull, p, kNoFall);  // CLEAR_RAGDOLL_BLOCKING_FLAGS
    ENTITY::SET_ENTITY_HEALTH(p, 0, Entity{}, FALSE, FALSE);  // not as a blow of yours: the game reddened the edges of the picture for a second then
    if (ENTITY::GET_ENTITY_HEALTH(p) > 0 && !dead(p)) PED::APPLY_DAMAGE_TO_PED(p, 100000, 0, game::me(), FALSE, 0u);
}
void setup(Dead& z) {  // it never boxes, dodges, flees or takes cover by itself: what it does, it does here
    const Ped& p = z.p;
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
    PED::SET_PED_KEEP_TASK(p, TRUE);
    for (const int a : {0, 1, 2, 3, 7, 23, 43}) PED::SET_PED_COMBAT_ATTRIBUTES(p, a, FALSE);
    PED::SET_PED_FLEE_ATTRIBUTES(p, 0x7FF, FALSE);
    PED::SET_PED_CONFIG_FLAG(p, 209, TRUE);  // no deadly hits of the game's own: a head counts for more here
    if (const uint32_t fists = WEAPON::_GET_DEFAULT_UNARMED_WEAPON_HASH(p)) WEAPON::SET_CURRENT_PED_WEAPON(p, fists, TRUE, 0, FALSE, FALSE, 0);
    ENTITY::SET_ENTITY_MAX_HEALTH(p, kCushion);
    ENTITY::SET_ENTITY_HEALTH(p, kCushion, Entity{}, FALSE, FALSE);
    PED::SET_PED_CAN_RAGDOLL(p, FALSE);
    PED::SET_PED_CAN_RAGDOLL_FROM_PLAYER_IMPACT(p, FALSE);
    vh::invoke<void>(0x988D727BD996A138ull, p, kNoFall);  // SET_RAGDOLL_BLOCKING_FLAGS
    vh::invoke<void>(0x31DD415D8CC3782Bull, p);           // DISABLE_PED_INJURED_ON_GROUND_BEHAVIOUR
    z.was = ENTITY::GET_ENTITY_HEALTH(p);
    zattack::ready(p, z.runner);
}
void go(const Dead& z, const Ped& me) { TASK::TASK_GO_TO_ENTITY(z.p, me, -1, 0.9f, z.runner ? kRunnerPace : z.hurry ? std::max(kHurryPace, z.pace) : z.pace); }
bool dressed(const Ped& p) {  // they dress themselves at random, now and then in nothing. Not known: taken as dressed
    std::vector<metaped::Worn> on_;
    if (!metaped::worn(p, &on_) || on_.empty()) return true;
    for (const metaped::Worn& w : on_) {
        const std::string n = metaped::name(w.cat);
        for (const char* k : {"pants", "shorts", "skirts", "dress", "costume", "cycling"}) if (const size_t l = strlen(k); n.size() >= l && !n.compare(n.size() - l, l, k)) return true;
    }
    return false;
}
int g_group = 0;            // still to come of the group that is coming now
double g_groupNext = 0;
Vector3 g_groupAt{};
bool g_groupPlaced = false;
void makeOne(uint32_t epoch) {  // worker fiber
    const auto off_ = [epoch] { return epoch != g_epoch || g_state != kWave; };
    Vector3 at;
    const Wave w = waveOf(g_wave, g_level);
    const bool first = g_queue == w.count, early = g_queue > w.count - 3;  // the first ones start nearer, and one of them runs: a wave begins at once
    if (off_() || g_queue <= 0 || g_models.empty() || !(placeFor(&at, g_groupPlaced ? &g_groupAt : nullptr, early) || placeFor(&at, g_groupPlaced ? &g_groupAt : nullptr) || placeFor(&at, nullptr))) { g_spawnNext = util::now() + 0.2; return; }
    const uint64_t key = g_models[size_t(rand()) % g_models.size()];
    Dead z;
    if (!game::loadModel(key, 3000) || !game::createHelperPed(key, game::vec(at.x, at.y, at.z + 0.1f), faceTo(at, game::coords(game::me())), &z.p) || !game::exists(z.p)) {
        if (++g_fails == 20) util::log("survive: twenty in a row couldn't be made");
        g_spawnNext = util::now() + 0.5;
        return;
    }
    if (off_()) return gone(z.p);
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(z.p, TRUE, TRUE);
    ENTITY::SET_ENTITY_VISIBLE(z.p, FALSE);
    bool good = false;
    for (int i = 0; i < 6 && !good; ++i) { WAIT(i ? 40 : 0); if (off_() || !game::exists(z.p)) return gone(z.p); good = dressed(z.p); }
    if (!good) return gone(z.p);
    if (flat(at, game::coords(game::me())) < 60.f && visible(at)) return gone(z.p);  // you turned round meanwhile
    g_fails = 0;
    z.heavy = g_heavies > 0 && !(first && g_wave > 1) && (rnd(0.f, 1.f) < 0.3f || g_heavies >= g_queue);
    z.runner = !z.heavy && ((first && g_wave > 1) || rnd(0.f, 1.f) < w.runners);
    z.pace = (z.heavy ? kHeavyPace : w.pace) * rnd(0.92f, 1.08f);
    z.hp = float(w.health) * (z.heavy ? kHeavyHealth : 1.f);
    z.last = at, z.next = util::now() + 2.0 + rnd(0.f, 1.f);
    setup(z);
    ENTITY::SET_ENTITY_VISIBLE(z.p, TRUE);
    go(z, game::me());
    g_heavies -= z.heavy;
    --g_queue;
    ++g_made;
    g_z.push_back(z);
    if (!g_groupPlaced) g_groupPlaced = true, g_groupAt = at, g_from[1] = g_from[0], g_from[0] = faceTo(game::coords(game::me()), at);
    --g_group;
}
void spawnTick(double now) {
    if (g_state != kWave || g_busy || g_queue <= 0 || standing() >= kMostAlive || now < g_spawnNext) return;
    if (g_group <= 0) {  // twos and threes, each from another side
        if (now < g_groupNext && g_groupNext - now < 20.0 && standing()) return;
        g_group = std::min(g_queue, groupOf(g_wave)), g_groupNext = now + groupEvery(g_wave), g_groupPlaced = false;
    }
    g_busy = true;
    g_spawnNext = now + 0.1;
    const uint32_t epoch = g_epoch;
    if (!jobs::post("Zombie City Survival", [epoch] { makeOne(epoch); g_busy = false; })) g_busy = false, g_spawnNext = now + 1.0;
}
void drop(const Vector3& at);  // ported_survive_shop.inl
void gain(int n) {
    if (g_until[kDouble] > util::now()) n *= 2;
    g_points += n, g_run.earned += n;
    if (util::now() - g_gain.at > 0.45) g_gain.n = 0;
    g_gain.n += n, g_gain.at = util::now();
}
void kill(Dead& z, bool head, bool blade, bool quiet) {
    if (z.down) return;
    z.down = true, z.diedAt = util::now();
    zattack::drop(z.p);
    if (!game::exists(z.p)) return;
    finishOff(z.p);
    ++g_run.kills, g_run.heads += head;
    if (quiet) return;
    gain(z.heavy ? kForHeavy : blade ? kForBlade : head ? kForHead : kForKill);
    const Vector3 at = game::coords(z.p);
    drop(game::vec(at.x, at.y, at.z - 1.f));
}
void woundTick(double now, const Ped& me) {  // every other of them each tick: what your shots have cost
    static size_t s_half = 0;
    s_half ^= 1;
    const uint32_t held = engine::weapon::held(toHandle(me));
    const int kind = held ? weapons::nocatKindOf(held) : 4;
    for (size_t i = s_half; i < g_z.size(); i += 2) {
        Dead& z = g_z[i];
        if (z.down) continue;
        if (!game::exists(z.p)) { z.down = true, z.diedAt = 0; ++g_queue; g_heavies += z.heavy; continue; }  // the game took it: another one comes
        const int hp = ENTITY::GET_ENTITY_HEALTH(z.p);
        if (hp >= z.was) { z.was = hp; if (hp > 0) continue; }
        const bool head = headHit(z.p), blade = kind >= 2 && flat(game::coords(z.p), game::coords(me)) < 3.2f;
        const float lost = float(z.was - hp) * (head ? kHead : 1.f) * (blade ? 2.5f : 1.f) * std::pow(kSharpRounds, float(g_rounds));
        const bool again_ = now - std::exchange(z.hit, now) < 0.12;  // fire bites every tick: no points for each
        if (hp <= 0 || g_until[kOneHit] > now || (z.hp -= lost) <= 0.f) { kill(z, head, blade, false); continue; }
        if (!again_) gain(kForHit);
        ENTITY::SET_ENTITY_HEALTH(z.p, kCushion, Entity{}, FALSE, FALSE);
        z.was = ENTITY::GET_ENTITY_HEALTH(z.p);
    }
}
void limp(const Ped& p, uint32_t least, uint32_t most) {  // as Ragdoll Now asks for it (extras_player.cpp)
    constexpr uint64_t kLimp = 0x54B629567F80CD9Aull;
    alignas(16) uint32_t ask[32] = {0x4349E22Bu, least, most};
    if (game::nativeOk(kLimp)) vh::invoke<BOOL>(kLimp, p, ask);
}
void knockDown() {
    if (!g_perk[kFeet]) limp(game::me(), 900, 1700);
}
bool moveAway(Dead& z, const Ped& me, double now) {  // a straggler starts again somewhere nearer, never before your eyes
    z.again = now + 1.0;
    Vector3 to;
    if (visible(game::vec(z.last.x, z.last.y, z.last.z - 1.f)) || !(placeFor(&to, nullptr, true) || placeFor(&to, nullptr))) return false;
    util::log("survive: one stood at %.1f %.1f %.1f, %.0f m from you: it comes from %.1f %.1f now", z.last.x, z.last.y, z.last.z, flat(z.last, game::coords(me)), to.x, to.y);
    ENTITY::FREEZE_ENTITY_POSITION(z.p, FALSE);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(z.p, game::vec(to.x, to.y, to.z + 1.f), FALSE, FALSE, FALSE, -1.0f);
    ENTITY::SET_ENTITY_HEADING(z.p, faceTo(to, game::coords(me)));
    z.last = game::vec(to.x, to.y, to.z + 1.f), z.on = {}, z.lead = 0, z.next = now + 2.0, z.hurry = true;
    ++g_moved;
    go(z, me);
    return true;
}
void step(Dead& z) { TASK::TASK_GO_TO_COORD_ANY_MEANS(z.p, z.to, z.runner ? kRunnerPace : kHurryPace, Entity{}, FALSE, 0u, 0.f); }
void bareHands(Dead& z, double now) {  // never a gun or a blade, whoever hands one out (Riot Mode, the menu's own rows)
    const uint32_t held = engine::weapon::held(toHandle(z.p)), fists = WEAPON::_GET_DEFAULT_UNARMED_WEAPON_HASH(z.p);
    if (!held || held == fists) return;
    WEAPON::SET_CURRENT_PED_WEAPON(z.p, fists, TRUE, 0, FALSE, FALSE, 0);
    if (now < z.strip) return;
    z.strip = now + 5.0;
    jobs::post("Zombies", [p = z.p] { if (game::exists(p) && !(p == game::me())) weapons::clearGuns(p); });
}
void think(Dead& z, const Ped& me, const Vector3& you, double now, int left) {
    const Vector3 at = z.last = game::coords(z.p);
    const float d = flat(at, you), way = wayFrom(at, d);
    if (d < 3.5f || way < z.on.way - 1.5f || z.on.when > now || (flat(at, z.on.at) > 3.f && flat(you, z.on.you) > 3.f)) z.on = {way, at, you, now};
    const double stands = now - z.on.when;  // for so long it hasn't come nearer
    if (left <= kLastRun && !z.runner && !z.heavy) z.runner = true, zattack::ready(z.p, true), z.next = 0;  // the last ones come running
    if ((d > kFarOff || at.z < 146.f || stands > kNewPlace) && now >= z.again && moveAway(z, me, now)) return;
    if (stands > kNewWay && now > z.lead + 2.0 && nextStep(at, &z.to)) z.lead = now + 6.0, ++g_led, step(z);  // the game's own way doesn't work: the known one, step by step
    if (z.lead > 0 && now >= z.lead) z.lead = -1, z.next = now + 1.8, go(z, me);
    if (const bool far_ = d > (z.hurry ? kHurryFar : kHurryFar + 8.f); far_ != z.hurry) { z.hurry = far_; if (!z.runner && z.lead <= 0) go(z, me), z.next = now + 1.8; }
    const bool level = std::fabs(at.z - you.z) < 1.1f;
    if (d < 2.9f && level && now >= z.bite && g_state == kWave) {
        if (zattack::strike(z.p, me)) {
            z.bite = now + rnd(1.5f, 2.3f), z.next = now + 1.7;
            if (z.heavy && d < 1.7f) g_blowAt = now + 0.9;
            return;
        }
        z.bite = now + 0.35;
        if (d > 0.95f && now >= z.next) go(z, me), z.next = now + 1.2;
    } else if (z.lead > 0) {
        if (flat(at, z.to) < 1.8f && nextStep(at, &z.to)) step(z);
    } else if (now >= z.next) {
        z.next = now + 1.8;
        if (d < 1.2f && level) TASK::TASK_TURN_PED_TO_FACE_ENTITY(z.p, me, 1000, 0.f, 0.f, 0.f);
        else if (ENTITY::GET_ENTITY_SPEED(z.p) < 0.25f) go(z, me);
    }
}
void deadTick(double now, const Ped& me) {
    wayTick(now);
    woundTick(now, me);
    static double s_was = 0, s_owed = 0;
    s_owed = std::min(5.0, s_owed + double(g_z.size()) * std::clamp(now - s_was, 0.0, 0.2) / 0.4);  // each two and a half times a second, spread out
    s_was = now;
    const Vector3 you = game::coords(me);
    const int left = standing() + g_queue;
    for (int n = int(s_owed); n > 0 && !g_z.empty(); --n) {
        s_owed -= 1.0;
        if (g_turn >= g_z.size()) g_turn = 0;
        Dead& z = g_z[g_turn];
        if (z.down) {  // the fallen lie for a while, then they're gone, best while nobody looks
            const bool there = game::exists(z.p);
            float x, y;
            const double lies = now - z.diedAt;
            if (there && !z.sure && lies > 0.3) { z.sure = true; if (!dead(z.p)) PED::APPLY_DAMAGE_TO_PED(z.p, 100000, 0, game::me(), FALSE, 0u), util::log("survive: one had to be put down twice"); }
            if (there && g_z.size() > 50 && lies > 10.0 && z.faded < 4) ENTITY::SET_ENTITY_ALPHA(z.p, 255 - 60 * ++z.faded, FALSE);  // too many of them: the oldest fade
            if (!there || z.faded >= 4 || (lies > 6.0 && !game::worldToScreen(game::coords(z.p), &x, &y))) { gone(z.p); g_z.erase(g_z.begin() + long(g_turn)); continue; }
        } else if (game::exists(z.p)) bareHands(z, now), think(z, me, you, now, left);
        ++g_turn;
    }
    // One after the other on "Clear the Street": two a tick.
    for (int i = 0; g_clearing && i < 2; ++i) {
        const auto one = std::find_if(g_z.begin(), g_z.end(), [](const Dead& z) { return !z.down; });
        if (one == g_z.end()) { g_clearing = false; break; }
        kill(*one, false, false, true);
    }
    // You stand on something they can't climb: after a while they pull you off it.
    int under = 0;
    for (const Dead& z : g_z) under += !z.down && flat(z.last, you) < 3.f && you.z - z.last.z > 1.15f && you.z - z.last.z < 6.f;
    if (under < 2) g_perchSince = 0;
    else if (!g_perchSince) g_perchSince = now;
    else if (now - g_perchSince > 8.0) g_perchSince = 0, hurt(20.f), knockDown();
    static double s_groan = 0;
    if (now >= s_groan || s_groan - now > 20) {  // their own voices
        s_groan = now + rnd(2.f, 5.f);
        std::vector<Ped> who;
        for (const Dead& z : g_z) if (!z.down && flat(z.last, you) < 35.f) who.push_back(z.p);
        if (!who.empty()) groan(who[size_t(rand()) % who.size()]);
    }
}
void deadGone() {
    zattack::off();
    for (const Dead& z : g_z) gone(z.p);
    g_z.clear();
    g_turn = 0, g_perchSince = 0, g_clearing = false, g_group = 0, g_groupNext = 0;
}
