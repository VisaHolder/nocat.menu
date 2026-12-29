// Tests for the changes in src/ (lists the game hands out, bodyless car, unique looks, clothes, flee bits, keys, ride height). No rows, nothing runs in the player's build.
// Sources: licenses/ported/corefix.txt.
#include "kerosene.h"
#include "../nocat/feud.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>


// ==== feud.h: who is whose enemy ====
namespace nocat::ported_zworld { bool on(); bool mine(const Entity& e); void hunt(const Ped& p, const Ped& foe); }  // Zombie World: they bite
namespace nocat::feud {
namespace {
constexpr uint32_t kCops = 0xA49E591Cu;
struct Kept { Ped p, foe; int team, side; Hash own; bool fights; double at; int tries = 0; bool drawn = false; };  // tries, drawn: until their gun is in their hands
std::vector<Kept> g_kept;
Hash g_group[kTeams][4] = {};
Hash g_you[kTeams] = {};  // your group, while it is their enemy
bool low(BOOL b) { return (b & 0xFF) != 0; }
bool up(const Ped& p) { return game::exists(p) && !low(ENTITY::IS_ENTITY_DEAD(p)) && !engine::ped::isKilled(toHandle(p)); }
void relate(int how, Hash a, Hash b) { PED::SET_RELATIONSHIP_BETWEEN_GROUPS(how, a, b); PED::SET_RELATIONSHIP_BETWEEN_GROUPS(how, b, a); }
void make(int team) {  // again is harmless: the same name gives the same group
    static const char* const kNames[kTeams] = {"NOCAT_CROWD_", "NOCAT_RIOT_", "NOCAT_DEAD_"};
    for (int s = 0; s < kSides[team]; ++s) {
        const Hash name = util::joaat((std::string(kNames[team]) + char('A' + s)).c_str());
        alignas(16) uint32_t out[4] = {};
        PED::ADD_RELATIONSHIP_GROUP(int(name), reinterpret_cast<Any>(out));
        g_group[team][s] = out[0] ? out[0] : name;
    }
    for (int a = 0; a < kSides[team]; ++a) for (int b = a + 1; b < kSides[team]; ++b) relate(5, g_group[team][a], g_group[team][b]);  // 5: hate
}
std::vector<Ped> g_bare;  // to be given one gun by itself, which waits: a job (at most 24 a round)
void armBare() {
    if (g_bare.empty()) return;
    std::vector<Ped> who = g_bare;
    g_bare.clear();
    if (who.size() > 24) who.resize(24);
    jobs::post("Guns for the crowd", [who] {
        // weapons::giveTo tries a person who can't take one for seven seconds, and everyone else waited. Here each is asked once, all at the same time.
        static const uint32_t kGuns[] = {0x5875B5DCu, 0x9B877501u, 0x298D4E30u};  // Klose K17, VF5, Duke 556: Gang Against Police's
        const auto kept = [](const Ped& p) { return std::any_of(g_kept.begin(), g_kept.end(), [&](const Kept& k) { return k.p == p; }) && up(p); };  // the mode may be off by now
        for (size_t i = 0; i < who.size(); ++i)
            if (kept(who[i])) vspawn::giveItemRaw(who[i], kGuns[i % 3], 1ull | (0xFFFFFFFFull << 32), 0xE4DF46D5ull << 32, 0, nullptr);  // one, "default", into a free place (weapons.cpp)
        std::vector<char> has(who.size());
        int got = 0;
        for (int f = 0; f < 45 && got < int(who.size()); ++f) {
            WAIT(0);
            for (size_t i = 0; i < who.size(); ++i) {
                if (has[i] || !kept(who[i]) || !low(WEAPON::IS_PED_CARRYING_WEAPON(who[i], kGuns[i % 3]))) continue;
                has[i] = 1, ++got;
                if (const uint32_t ammo = WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON(who[i], kGuns[i % 3])) WEAPON::SET_PED_AMMO_BY_TYPE(who[i], ammo, 240, 0);
                WEAPON::SET_CURRENT_PED_WEAPON(who[i], kGuns[i % 3], TRUE, 0, FALSE, FALSE, 0);
            }
        }
        util::log("feud: %d of %zu without a gun got one", got, who.size());
    });
}
bool ready(Kept& k) {  // Riot Mode and Street War: people given a gun leave it put away, and fought with their fists (0 of 36 fired)
    if (k.drawn) return true;
    if (engine::weapon::isGun(engine::weapon::held(toHandle(k.p)))) { k.drawn = true, k.foe = Ped{}; return true; }  // a new order: with the gun now
    if (k.tries >= 8) return true;  // none to be had: fists
    ++k.tries;
    for (const uint32_t w : weapons::carriedList(k.p)) if (engine::weapon::isGun(w)) { WEAPON::SET_CURRENT_PED_WEAPON(k.p, w, TRUE, 0, FALSE, FALSE, 0); return k.tries > 3; }
    if (k.tries == (k.team == kRiot ? 1 : 2)) g_bare.push_back(k.p);  // Street War: the set gave this one nothing. Riot Mode gives no set: with one, most took no gun after it
    return k.tries > 4;
}
// Zombie World's zombies are side A of a war or a riot, alone; everybody else shares the others.
int firstSide(int team) { return team != kZombies && nocat::ported_zworld::on() ? 1 : 0; }
void count(int team, const Ped* but, int n[4]) {  // the living, without Zombie World's
    for (const Kept& k : g_kept) if (k.team == team && !(but && k.p == *but) && up(k.p) && !nocat::ported_zworld::mine(k.p)) ++n[k.side];
}
int fewest(int team, const int n[4]) { int s = firstSide(team); for (int o = s + 1; o < kSides[team]; ++o) if (n[o] < n[s]) s = o; return s; }
void balance(int team) {  // people fall, leave and come, and Zombie World starts and ends: one goes over at a time while a side has three more than another
    if (team == kZombies) return;
    int n[4] = {};
    count(team, nullptr, n);
    const int first = firstSide(team), to = fewest(team, n);
    int from = first;
    for (int s = first; s < kSides[team]; ++s) if (n[s] > n[from]) from = s;
    if (first && n[0]) from = 0;  // Zombie World came on meanwhile: that side is the zombies' now
    else if (n[from] - n[to] < 3) return;
    for (Kept& k : g_kept) {
        if (k.team != team || k.side != from || !up(k.p) || nocat::ported_zworld::mine(k.p)) continue;
        k.side = to, k.foe = Ped{}, k.at = 0;
        for (Kept& o : g_kept) if (o.foe == k.p) o.foe = Ped{};  // may be a friend now: they choose again
        return;
    }
}
void back(const Kept& k) {
    if (!game::exists(k.p)) return;
    if (k.own) PED::SET_PED_RELATIONSHIP_GROUP_HASH(k.p, k.own);  // the dead too
    if (!k.fights || !up(k.p)) return;
    for (int f : {7, 23, 43}) PED::SET_PED_COMBAT_ATTRIBUTES(k.p, f, FALSE);  // can't be read: the game faults when a passer-by is asked
    if (k.own == kCops) for (int f : {13, 22}) PED::SET_PED_COMBAT_ATTRIBUTES(k.p, f, TRUE);
}
}  // namespace
void join(const Ped& p, int team, int side, bool fights) {
    if (!game::exists(p)) return;
    if (!g_group[team][0]) make(team);
    auto k = std::find_if(g_kept.begin(), g_kept.end(), [&](const Kept& x) { return x.p == p; });
    if (k == g_kept.end()) k = g_kept.insert(k, Kept{p, Ped{}, team, side, PED::GET_PED_RELATIONSHIP_GROUP_HASH(p), false, 0});
    const bool bites = team != kZombies && nocat::ported_zworld::mine(p);
    if (bites) side = 0;
    else if (side < 0) { int n[4] = {}; count(team, &p, n); side = fewest(team, n); }
    else if (firstSide(team)) side = 1 + side % (kSides[team] - 1);
    k->team = team, k->side = side, k->at = 0, k->foe = Ped{};
    PED::SET_PED_RELATIONSHIP_GROUP_HASH(p, g_group[team][side]);
    if (!fights) return;
    k->fights = true;
    if (bites) return;
    for (int f : {7, 23, 43}) PED::SET_PED_COMBAT_ATTRIBUTES(p, f, TRUE);  // always fights, armed people too, never runs from a fight
    PED::SET_PED_COMBAT_ATTRIBUTES(p, 8, FALSE);                           // doesn't always flee
    if (k->own == kCops) for (int f : {13, 22}) PED::SET_PED_COMBAT_ATTRIBUTES(p, f, FALSE);  // no arrests
    PED::SET_PED_ACCURACY(p, 45);
}
void leave(const Ped& p, int team) {
    const auto k = std::find_if(g_kept.begin(), g_kept.end(), [&](const Kept& x) { return x.p == p && x.team == team; });
    if (k == g_kept.end()) return;
    back(*k);
    g_kept.erase(k);
}
int teamOf(const Ped& p) { for (const Kept& k : g_kept) if (k.p == p) return k.team; return -1; }
void end(int team) {
    for (const Kept& k : g_kept) if (k.team == team) back(k);
    g_kept.erase(std::remove_if(g_kept.begin(), g_kept.end(), [team](const Kept& k) { return k.team == team; }), g_kept.end());
    if (!g_group[team][0]) return;
    for (int a = 0; a < kSides[team]; ++a) {
        if (g_you[team]) relate(0, g_group[team][a], g_you[team]);
        for (int b = a + 1; b < kSides[team]; ++b) relate(0, g_group[team][a], g_group[team][b]);
    }
    for (int a = 0; a < kSides[team]; ++a) { PED::REMOVE_RELATIONSHIP_GROUP(g_group[team][a]); g_group[team][a] = 0; }
    g_you[team] = 0;
}
void round(int team, double now, You you) {
    g_kept.erase(std::remove_if(g_kept.begin(), g_kept.end(), [](const Kept& k) { return !game::exists(k.p); }), g_kept.end());
    if (!g_group[team][0]) return;
    balance(team);
    const Ped me = game::me();
    std::vector<Kept*> up_;
    std::vector<Vector3> at;
    const Ped* one[4] = {};
    for (Kept& k : g_kept) {
        if (k.team != team || !up(k.p)) continue;
        if (PED::GET_PED_RELATIONSHIP_GROUP_HASH(k.p) != g_group[team][k.side]) PED::SET_PED_RELATIONSHIP_GROUP_HASH(k.p, g_group[team][k.side]);  // the game puts them back now and then
        if (!one[k.side]) one[k.side] = &k.p;
        up_.push_back(&k);
        at.push_back(game::coords(k.p));
    }
    bool enemies = true;
    for (int a = 0; a < kSides[team]; ++a)
        for (int b = 0; b < kSides[team]; ++b)
            if (a != b && one[a] && one[b]) enemies = enemies && int(PED::GET_RELATIONSHIP_BETWEEN_PEDS(*one[a], *one[b])) == 5;
    if (!enemies) {
        static double s_told = -1e9;
        if (now - s_told > 60.0) { s_told = now; util::log("feud: the sides of %d weren't enemies, made again", team); }
        make(team);
    }
    const Hash yours = you != kLeaveYou && game::exists(me) ? PED::GET_PED_RELATIONSHIP_GROUP_HASH(me) : 0;
    if (yours != g_you[team]) {
        for (int a = 0; a < kSides[team]; ++a) {
            if (g_you[team]) relate(0, g_group[team][a], g_you[team]);
            if (yours && (team != kZombies || !a)) relate(5, g_group[team][a], yours);  // of the zombies' two sides only the zombies
        }
        g_you[team] = yours;
    }
    const bool youUp = yours && up(me);
    const Vector3 mine = youUp ? game::coords(me) : Vector3{};
    for (size_t i = 0; i < up_.size(); ++i) {  // one order, kept until that one is down: a new one makes them start aiming all over again
        Kept& k = *up_[i];
        const bool bites = team != kZombies && nocat::ported_zworld::mine(k.p);
        if (!k.fights || (!bites && (team != kZombies || k.side) && !ready(k))) continue;
        const bool holds = !bites && k.foe.valid() && up(k.foe) && !(k.foe == me && !youUp) && game::dist(at[i], game::coords(k.foe)) < 130.f;
        if (holds && low(PED::IS_PED_SHOOTING(k.p))) k.at = now;
        if (holds && now >= k.at && now - k.at < (team == kZombies ? 4.0 : 10.0)) continue;
        Ped foe;
        float best = 120.f;
        for (size_t o = 0; o < up_.size(); ++o)
            if (up_[o]->side != k.side) if (const float d = game::dist(at[i], at[o]); d < best) best = d, foe = up_[o]->p;
        if (youUp && (bites || you == kNearestYou ? game::dist(at[i], mine) < best : rand() % 4 == 0)) foe = me;
        if (!foe.valid()) continue;
        if (bites) { nocat::ported_zworld::hunt(k.p, foe); continue; }
        k.foe = foe;
        k.at = now;
        PED::REGISTER_TARGET(k.p, foe, FALSE);
        TASK::TASK_COMBAT_PED(k.p, foe, 0, 0, 0, 0);
    }
    armBare();
}
}  // namespace nocat::feud

namespace nocat::ported_corefix {
void install() {}
void tick(double) {}
void off() { for (int t = 0; t < feud::kTeams; ++t) feud::end(t); }  // each row ends its own; this is for whatever is left

}  // namespace nocat::ported_corefix
