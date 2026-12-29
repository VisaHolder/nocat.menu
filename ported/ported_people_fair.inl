// Fair Self-Defense. Included by ported_people.cpp.
// Someone who hits you, or goes for you, while you've done nothing is an attacker. From then on until 18 s after the last of it you're defending yourself:
// what you do isn't seen, reported or answered, and a single star goes. Hurt anyone else, or police, and it ends at once; people who fight back because you
// started it never count. Who hurt whom is read from health going down plus the game's "last damaged by", which is only read here, never cleared:
// Damage Taken and Hit Markers use the same record.
namespace fair {
constexpr uint64_t kNoReports = 0x69669A8B7D0EE1EDull, kNoWitnesses = 0xB59B3DEC8EFBB72Bull, kNoReaction = 0x7B8DBF7F6AEE79EDull;  // (you, on): _SUPPRESS_WITNESS_REPORTS_FOR_PED, _SUPPRESS_WITNESSES_FOR_PED, _SUPPRESS_LAW_REACTIONS_TO_PED
constexpr float kFights = 60.f, kHits = 120.f;
constexpr double kGrace = 18, kFoeFor = 45, kProvokedFor = 90, kRevoked = 12;
enum Kind { kNobody, kSomeone, kCop };
struct Person {
    Ped p;
    Kind kind = kNobody;
    int hp = 0;
    bool dead = false, foe = false;
    double seen = 0, foeAt = -999, provoked = -999, deadFoe = -999, hitYou = -999;  // provoked, deadFoe: until then
};
bool g_on = false;
std::vector<Person> g_known;
Ped g_you, g_held;  // who you are, who has the flags
double g_until = 0, g_revoked = 0, g_angry = -999, g_fired = -999, g_foeAlive = -999, g_hurtAt = -999, g_brawl = -999, g_next = 0, g_again = 0, g_scanned = 0;
bool g_prior = false, g_fresh = true;  // stars you had for something else
int g_hp = 0;
float g_armour = 0;
int g_starsTaken = 0;  // for the tests

bool ready() {
    static const bool ok = game::nativeOk(kNoReports) && game::nativeOk(kNoWitnesses) && game::nativeOk(kNoReaction);
    return ok;
}
void flags(const Ped& p, bool on) {
    for (const uint64_t n : {kNoReports, kNoWitnesses, kNoReaction})
        if (on || n != kNoReports || !*ported::quiet() || !(p == game::me())) vh::invoke<void>(n, p, BOOL(on ? TRUE : FALSE));  // No Crime Reports holds that one too
}
void shield(const Ped& me, bool on, double now) {
    if (g_held.valid() && (!on || !(g_held == me))) { if (game::exists(g_held)) flags(g_held, false); g_held = Ped{}; g_again = 0; }
    if (!on || (now < g_again && g_again - now < 2.0)) return;
    g_again = now + 1.0;
    flags(me, true);
    g_held = me;
}
void stop() {
    shield(Ped{}, false, 0);
    g_known.clear();
    g_you = Ped{};
    g_until = g_revoked = g_next = 0;
    g_angry = g_fired = g_foeAlive = g_hurtAt = g_brawl = -999;
    g_prior = false;
    g_fresh = true;
}
void refresh(double now) { if (!g_prior && now >= g_revoked) g_until = std::max(g_until, now + kGrace); }
void revoke(const Ped& me, double now) {
    g_until = 0;
    g_revoked = now + kRevoked;
    shield(me, false, now);
}
void provoke(Person& s, double now) { s.provoked = now + kProvokedFor; s.foe = false; }
void tag(Person& s, double now) {
    if (now < s.provoked) return;
    s.foe = true;
    s.foeAt = g_foeAlive = now;
    refresh(now);
}
Person* known(const Ped& p) { for (Person& s : g_known) if (s.p == p) return &s; return nullptr; }
bool byPed(const Entity& victim, const Entity& who) { return yes(ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(victim, who, TRUE, TRUE)); }

void scan(double now, const Ped& me) {
    const int stars = PLAYER::GET_PLAYER_WANTED_LEVEL(me);
    if (g_fresh) g_prior = stars > 0, g_fresh = false;
    else if (stars >= 2) { g_prior = true; if (now < g_until || g_held.valid()) revoke(me, now); }
    else if (!stars) g_prior = false;

    const Vehicle car = game::driverSeat() ? game::vehicle() : Vehicle{};
    struct Fact { size_t i; float d; bool byYou, hitYou; };
    std::vector<Fact> facts;
    for (const Near& n : around(kHits)) {
        Person* s = known(n.p);
        const int hp = ENTITY::GET_ENTITY_HEALTH(n.p);
        const bool gone = dead(n.p);
        if (!s) {  // the first look is only where they start from
            Person add;
            add.p = n.p, add.hp = hp, add.dead = gone, add.seen = now;
            add.kind = !stranger(n.p) ? kNobody : cop(n.p) ? kCop : kSomeone;
            g_known.push_back(add);
            s = &g_known.back();
        }
        s->seen = now;
        if (s->kind == kNobody) continue;
        const bool lost = hp < s->hp || (gone && !s->dead);
        const bool byYou = lost && (byPed(n.p, me) || (car.valid() && byPed(n.p, car)) || (n.d < 4.f && now - g_brawl < 1.0 && !yes(ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_PED(n.p))));  // the last: Super Punch forgets its hits
        s->hp = hp;
        s->dead = gone;
        if (s->kind == kCop) { if (byYou) g_angry = now, revoke(me, now); continue; }
        if (gone && now < s->deadFoe) continue;  // the last shots at an attacker who's down already
        const bool hitYou = s->hitYou >= g_scanned;
        if (now < s->provoked) { if (byYou) g_angry = now, revoke(me, now); continue; }
        if (byYou && !s->foe && !hitYou) { provoke(*s, now); g_angry = now; revoke(me, now); continue; }
        facts.push_back({size_t(s - g_known.data()), n.d, byYou, hitYou});
    }
    const bool started = now - g_angry < 15.0 || now - g_fired < 12.0;  // you did: whoever fights you now has a reason
    for (const Fact& f : facts) {
        Person& s = g_known[f.i];
        if (f.hitYou) {
            if (started && !s.foe) { provoke(s, now); if (f.byYou) revoke(me, now); continue; }
            if (s.dead) { s.deadFoe = now + 10; s.foe = false; g_foeAlive = now; refresh(now); continue; }  // you hit each other at once
            tag(s, now);
        }
        if (f.byYou && s.foe) g_foeAlive = now, refresh(now);
        if (s.dead) { if (s.foe) s.deadFoe = now + 10, s.foe = false; continue; }
        if (f.d > kFights) continue;
        const bool fights = yes(PED::IS_PED_IN_COMBAT(s.p, me)), brawls = yes(PED::IS_PED_IN_MELEE_COMBAT(s.p)) && PED::GET_MELEE_TARGET_FOR_PED(s.p) == me;
        if (s.foe) { if (fights || brawls) tag(s, now); }
        else if (fights || brawls) { if (started) provoke(s, now); else tag(s, now); }
        if (s.foe && now - s.foeAt > kFoeFor) s.foe = false;
        if (s.foe) g_foeAlive = now;
    }
    g_scanned = now;
    g_known.erase(std::remove_if(g_known.begin(), g_known.end(), [&](const Person& s) { return now - s.seen > (now < s.provoked || s.foe ? 60.0 : 5.0); }), g_known.end());

    const bool safe = now < g_until && now >= g_revoked && !g_prior;
    shield(me, safe, now);
    if (safe && stars == 1) {
        PLAYER::CLEAR_PLAYER_WANTED_LEVEL(me);
        ++g_starsTaken;
    } else if (!safe && now >= g_until) g_prior = stars > 0;
}
void tick(double now, const Ped& me) {
    if (!g_on) { if (g_you.valid()) stop(); return; }
    static bool* s_lock = nullptr;
    static bool s_looked = false;
    if (nocat::modes::loading()) return;
    if (!ready() || storyTime() || *ported::quiet() || ::player::state().neverWanted || rowOn("Lock Wanted Level", s_lock, s_looked) || yes(ENTITY::IS_ENTITY_DEAD(me))) {
        if (g_you.valid()) stop();  // nothing to add, or not now
        return;
    }
    const int hp = ENTITY::GET_ENTITY_HEALTH(me);
    const float armour = PED::VI_GET_PED_VITAL(me, 1);
    if (!(g_you == me)) { stop(); g_you = me; g_hp = hp; g_armour = armour; g_scanned = now; }
    if (hp < g_hp || armour < g_armour - 0.5f) {  // at once: Damage Taken forgets who it was a moment later
        g_hurtAt = now;
        if (yes(ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_PED(me))) for (Person& s : g_known) if (s.kind == kSomeone && game::exists(s.p) && byPed(me, s.p)) s.hitYou = now;
    }
    g_hp = hp;
    g_armour = armour;
    if (yes(PED::IS_PED_IN_MELEE_COMBAT(me))) {
        g_brawl = now;
        Person* s = known(PED::GET_MELEE_TARGET_FOR_PED(me));
        if (s && s->kind == kSomeone && !s->dead && !s->foe && now >= s->provoked && now - s->hitYou > 2.0 && !(yes(PED::IS_PED_IN_COMBAT(s->p, me)) && now - g_angry > 15.0)) {
            provoke(*s, now);  // you swing first, before it lands
            g_angry = now;
            revoke(me, now);
        }
    }
    if (yes(PED::IS_PED_SHOOTING(me)) && now - g_foeAlive > 2.5 && now - g_hurtAt > 0.5) g_fired = now;
    if (now < g_next && g_next - now < 1.0) return;
    g_next = now + 0.25;
    scan(now, me);
}
}  // namespace fair
