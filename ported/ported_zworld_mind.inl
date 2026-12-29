// Zombie World: what a zombie sees, hears and does. Included by ported_zworld.cpp. Each thinks about twice a second, a few each tick.
struct Noise { Vector3 at; float reach; double when; bool you; };
std::vector<Noise> g_noises;
struct You { Vector3 at{}; float loud = 0, speed = 0; bool car = false, low = false, down = false, night = false; int room = 0; double shot = -1e9, boom = 0; } g_you;
size_t g_turn = 0;
int g_near50 = 0;  // how many stand in the street within 50 m, in the open to your eyes
bool road(const Vector3& at, Vector3* out, float* heading);
bool lane(const Vector3& from, float yaw, float ahead, float side, Vector3* out);
bool openTo(const Vector3& you, const Vector3& at);
void blow(const Dead& z);  // ported_zworld_horde.inl

// ---- sides: the survivors get their orders from feud.h. Between you and them nothing is set: the game draws its marks over enemies ----
double g_hateNext = 0;
void hateTick(double now) {
    if (g_surv_.empty() || (now < g_hateNext && g_hateNext - now < 3.0)) return;
    g_hateNext = now + 2.0;
    for (const Survivor& s : g_surv_) if (!s.down && game::exists(s.p) && nocat::feud::teamOf(s.p) < 0) nocat::feud::join(s.p, nocat::feud::kZombies, 1, true);  // back from a riot
    nocat::feud::round(nocat::feud::kZombies, now, nocat::feud::kLeaveYou);
}
// Nothing in their hands, ever. The menu's own ways to hand out weapons pass them by (in src/); whatever else reaches one is put down at once
// and taken off them, before they fall with it.
bool carriesArms(const Ped& p) { const uint32_t w = engine::weapon::held(toHandle(p)); return w && w != uint32_t(WEAPON::_GET_DEFAULT_UNARMED_WEAPON_HASH(p)); }
void bareHands(Dead& z, double now) {
    if (!carriesArms(z.p)) return;
    WEAPON::SET_CURRENT_PED_WEAPON(z.p, WEAPON::_GET_DEFAULT_UNARMED_WEAPON_HASH(z.p), TRUE, 0, FALSE, FALSE, 0);
    if (now < z.strip && z.strip - now < 10.0) return;
    z.strip = now + 5.0;
    ++g_count.disarmed;
    const Ped p = z.p;
    jobs::post("Zombies", [p] { if (game::exists(p) && !(p == game::me())) weapons::clearGuns(p); });
}
void harmless(const Ped& p) {  // it never boxes, blocks, dodges, shoots or takes cover by itself: what it does, it does here
    for (const int a : {0, 1, 2, 3, 7, 23, 43}) PED::SET_PED_COMBAT_ATTRIBUTES(p, a, FALSE);
    PED::SET_PED_FLEE_ATTRIBUTES(p, 0x7FF, FALSE);
    if (const uint32_t fists = WEAPON::_GET_DEFAULT_UNARMED_WEAPON_HASH(p)) WEAPON::SET_CURRENT_PED_WEAPON(p, fists, TRUE, 0, FALSE, FALSE, 0);
}

void noise(const Vector3& at, float reach, double now, bool you = true) {
    for (Noise& n : g_noises) if (n.you == you && game::dist(n.at, at) < 8.f && n.reach <= reach + 1.f) { n = {at, reach, now, you}; return; }
    if (g_noises.size() >= 8) g_noises.erase(g_noises.begin());
    g_noises.push_back({at, reach, now, you});
}
void loud(const Vector3& at, double now) {  // much noise in a short time can bring a horde sooner, never two close together
    Horde& h = g_horde;
    h.loud = now - h.loudAt > 45.0 ? 1 : h.loud + 1;
    h.loudAt = now, h.noise = at;
    if (h.on || h.loud < 15 || now - h.last < 300.0) return;
    h.loud = 0;
    h.next = std::min(h.next, now + rnd(25.f, 60.f));
}
void youTick(double now, const Ped& me, bool down) {
    g_you.at = game::coords(me);
    g_you.down = down;
    const Vehicle v = game::vehicle();
    const float speed = g_you.speed = ENTITY::GET_ENTITY_SPEED(game::mover());
    g_you.car = v.valid();
    if (yes(PED::IS_PED_SHOOTING(me)) && now - g_you.shot > 0.4) g_you.shot = now, noise(g_you.at, 80.f, now), loud(g_you.at, now);
    static double s_next = 0;
    if (now >= s_next || s_next - now > 2.0) {
        s_next = now + 0.4;
        g_you.low = !g_you.car && game::nativeOk(0x4A3A181499F79EF6ull) && yes(PED::IS_PED_DUCKING(me));
        g_you.room = INTERIOR::GET_INTERIOR_FROM_ENTITY(me);
        const int h = CLOCK::GET_CLOCK_HOURS();
        g_you.night = h >= 20 || h < 6;
        if (now >= g_you.boom && yes(FIRE::IS_EXPLOSION_IN_SPHERE(-1, g_you.at, 60.f))) g_you.boom = now + 1.5, noise(g_you.at, 100.f, now), loud(g_you.at, now), g_horde.loud += 4;
        for (Survivor& s : g_surv_) if (!s.down && now >= s.loud && game::exists(s.p) && yes(PED::IS_PED_SHOOTING(s.p))) s.loud = now + 15.0, noise(game::coords(s.p), 25.f, now, false);  // their fight, not the street's
    }
    g_you.loud = down ? 0.f : g_you.car ? (speed > 2.f ? 35.f : 0.f) : g_you.low ? 0.f : speed > 5.5f ? 22.f : speed > 3.f ? 14.f : 0.f;
    g_noises.erase(std::remove_if(g_noises.begin(), g_noises.end(), [now](const Noise& n) { return now - n.when > 2.0 || n.when > now + 1; }), g_noises.end());
}
bool sees(const Dead& z, const Entity& who, const Vector3& at, const Vector3& there, float range) {
    const float d = game::dist(at, there);
    if (d > range) return false;
    if (d > 2.f) {
        const float h = game::heading(z.p);
        if ((-std::sin(h) * (there.x - at.x) + std::cos(h) * (there.y - at.y)) / std::max(0.1f, flat(at, there)) < 0.34f) return false;  // 70 degrees to each side
    }
    Entity what;
    const int hit = game::ray(game::vec(at.x, at.y, at.z + 0.6f), game::vec(there.x, there.y, there.z + 0.4f), z.p, false, nullptr, &what);
    if (hit < 0) return d < 12.f;  // this ViceHook has no rays
    return hit == 0 || what == who || (what.valid() && (yes(ENTITY::IS_ENTITY_A_PED(what)) || what == game::vehicle()));  // others in the way hide nobody
}
void putAt(const Entity& e, const Vector3& at, float heading);
int roomOf(const Vector3& floor);
void walkTo(Dead& z, const Vector3& at, float pace) { TASK::TASK_GO_TO_COORD_ANY_MEANS(z.p, footing(at), pace, Entity{}, FALSE, 0u, 0.f); z.walk = 0; }
void slow(Dead& z, double now) {
    if (now < z.walk) return;
    z.walk = now + 1.0;
    if (!kOwnWalks) nocat::ported_better::zombieWalk(z.p, !(z.runner && z.mind == kChase));
}
void setMind(Dead& z, Mind m, double now) { z.mind = m, z.since = z.moved = now, z.rest = false; }
const Vector3* roomSpot(int room);  // ported_zworld_spawn.inl
bool pavement(const Vector3& at, Vector3* out);
void recycle(double now);
void travel(double now);
bool onTheWay(const Dead& z, float d, double now);
// Nobody has noticed anything: they shuffle about without an aim. A way of a few meters, sometimes a stop of a second or two, then another way.
void head(Dead& z, const Vector3& at, const Vector3& want, double now) {
    const Vector3 to = footing(want);
    z.goal = to, z.last = at, z.moved = now, z.rest = false;
    z.next = now + 5.0 + flat(at, to) / 0.4;  // the slowest walk takes about that
    TASK::TASK_GO_TO_COORD_ANY_MEANS(z.p, to, z.horde ? 1.4f : 1.f, Entity{}, FALSE, 0u, 0.f);
    z.walk = 0;
}
void leg(Dead& z, const Vector3& at, double now) {
    Vector3 to = ring(at, 4.f, 11.f);
    if (z.room) {
        to = ring(at, 1.5f, 3.f);  // a room whose floor nobody has read
        for (int i = 0; i < 6; ++i) if (const Vector3* s = roomSpot(z.room); s && flat(*s, at) > 1.5f) { to = *s; break; }
        return head(z, at, to, now);
    }
    const float d = flat(at, g_you.at);
    if (z.stuck) return head(z, at, ring(at, 3.f, 8.f), now);  // something is in the way: anywhere else
    if (z.horde) {  // together to where it was loud, then apart
        const float far_ = flat(at, g_horde.to);
        if (far_ < 9.f) z.horde = false, z.herd = int(size_t(rand())) + 1;
        else {
            const float step = std::min(far_, 24.f);
            const Vector3 way = game::vec(at.x + (g_horde.to.x - at.x) / far_ * step, at.y + (g_horde.to.y - at.y) / far_ * step, at.z);
            Vector3 p;
            if (g_city) return head(z, at, citySpot(way, 0.f, 12.f, &p) && flat(p, g_horde.to) < far_ ? p : way, now);
            return head(z, at, pavement(ring(way, 0.f, 4.f), &p) && flat(p, g_horde.to) < far_ ? p : way, now);
        }
    }
    if (g_near50 < (g_city ? 18 : 6) && !g_you.car && d > (g_city ? 38.f : 45.f) && d < 125.f) {  // it's empty around you: some drift your way, not at you
        Vector3 about;
        if (g_city ? !citySpot(g_you.at, 12.f, 34.f, &about) : !lane(g_you.at, faceTo(g_you.at, at), rnd(24.f, 40.f), rnd(-6.f, 6.f), &about)) about = ring(g_you.at, 26.f, 42.f);  // the road near you
        const float far_ = std::max(1.f, flat(at, about)), step = std::min(far_, 22.f);
        return head(z, at, game::vec(at.x + (about.x - at.x) / far_ * step, at.y + (about.y - at.y) / far_ * step, at.z), now);
    }
    // Some along the road, some on the pavement; who belongs together goes roughly the same way.
    for (const Dead& o : g_z) if (&o != &z && o.herd == z.herd && !o.down && o.mind == kIdle && !o.rest && flat(o.goal, at) < 20.f && flat(o.goal, at) > 3.f && rnd(0.f, 1.f) < 0.7f) return head(z, at, ring(o.goal, 1.2f, 3.f), now);
    const float r = rnd(0.f, 1.f);
    Vector3 p;
    if (g_city) return head(z, at, citySpot(at, 3.f, 19.f, &p) ? p : to, now);
    if (r < 0.45f && lane(at, rnd(0.f, 6.28f), rnd(5.f, 14.f), rnd(-7.f, 7.f), &p) && flat(p, at) < 25.f && flat(p, at) > 3.f) to = p;
    else if (r < 0.8f && pavement(ring(at, 6.f, 14.f), &p) && flat(p, at) < 25.f && flat(p, at) > 3.f && std::fabs(p.z - at.z) < 6.f) to = p;
    head(z, at, to, now);
}
void rest(Dead& z, double now, double seconds) {
    z.rest = true, z.next = now + seconds;
    TASK::TASK_STAND_STILL(z.p, int(seconds * 1000) + 700);
}
void idle(Dead& z, const Vector3& at, double now) {
    setMind(z, kIdle, now);
    z.prey = Ped{};
    z.you = false, z.comes = true, z.stuck = 0;
    leg(z, at, now);
}
void roam(Dead& z, const Vector3& at, double now) {
    if (z.rest) { if (now >= z.next) leg(z, at, now); return; }
    if (flat(at, z.last) > 0.35f) z.last = at, z.moved = now, z.stuck = 0;
    if (flat(at, z.goal) < 1.2f || now >= z.next) return !z.horde && rnd(0.f, 1.f) < 0.45f ? rest(z, now, rnd(0.8f, 1.9f)) : leg(z, at, now);
    if (now - z.moved < 2.2) return;
    if (++z.stuck % 4) return leg(z, at, now);
    z.moved = now + 4.0;  // hemmed in on every side: the game's own strolling finds a way out
    TASK::TASK_WANDER_STANDARD(z.p, 10.f, 10);
    z.walk = 0;
}
void go(Dead& z, const Entity& prey, float upTo = 1.1f) {
    TASK::TASK_GO_TO_ENTITY(z.p, prey, -1, upTo, z.runner ? 2.6f : 1.f);
    z.walk = 0;
}
void think(Dead& z, double now, const Ped& me) {
    const Vector3 at = game::coords(z.p);
    if (g_walk) { if (z.mind != kIdle) idle(z, at, now); slow(z, now); return roam(z, at, now); }  // peaceful: they notice nobody
    const float sharp = kSharp[std::clamp(g_sense, 0, 2)];
    // what they notice
    const float d = game::dist(at, g_you.at), range = (g_you.night ? 15.f : 25.f) * (g_you.low ? 0.5f : 1.f) * (g_you.car ? 1.3f : 1.f) * sharp;
    const bool saw = !g_unseen && !g_you.down && !player::state().invisible && !player::state().everyoneIgnore && sees(z, me, at, g_you.at, range);
    const float walls = z.room != g_you.room ? 0.5f : 1.f;
    const bool heard = d < g_you.loud * sharp * walls;
    if (saw) {
        if (z.mind != kChase) { if (z.mind != kCome && z.mind != kLook) ++g_count.noticed; }
        z.sensed = now, z.goal = g_you.at, z.prey = me, z.you = z.comes = true;
        if (z.mind != kChase && (z.mind != kLook || now >= z.next)) {
            if (z.mind == kIdle) {  // first the head turns
                setMind(z, kLook, now);
                z.next = now + rnd(0.7f, 1.6f);
                return TASK::TASK_TURN_PED_TO_FACE_ENTITY(z.p, me, 1500, 0.f, 0.f, 0.f);
            }
            setMind(z, kChase, now);
            z.next = now + 3.0;
            go(z, me);
        }
    } else {
        Vector3 from = g_you.at;
        double when = heard ? now : -1e9;
        bool you = heard, comes = true;
        for (const Noise& n : g_noises) {
            const float reach = n.reach * sharp * (z.room ? 0.6f : 1.f), far_ = game::dist(n.at, at);
            if (n.when <= z.heard + 0.01 || far_ >= reach) continue;
            from = n.at, when = now, you = you || n.you;
            comes = heard || far_ < reach * 0.4f || rnd(0.f, 1.f) < 0.5f;  // the near ones all, of the rest about half
        }
        if (when > 0) {
            z.heard = now;
            if (!comes && z.mind != kIdle) return slow(z, now);
            z.sensed = now;
            const float moved = flat(from, z.goal);
            z.goal = from;
            z.you = z.you || you;
            if (z.mind == kIdle) {
                z.you = you, z.comes = comes;
                ++g_count.noticed;
                setMind(z, kLook, now);
                z.next = now + rnd(0.8f, 1.7f);
                return TASK::TASK_TURN_PED_TO_FACE_COORD(z.p, from, 1800);
            }
            if (z.mind == kSearch || (z.mind == kCome && now - z.since > 2.0 && moved > 4.f)) { setMind(z, kCome, now); walkTo(z, from, z.runner ? 2.f : 1.f); }
        } else if (z.mind == kIdle && (!g_surv_.empty() || !g_follow.empty())) {  // a survivor right beside them
            const auto take = [&](const Ped& p) {
                if (!game::exists(p) || dead(p) || !sees(z, p, at, game::coords(p), 12.f * sharp)) return false;
                z.prey = p, z.sensed = now, z.you = false;
                setMind(z, kChase, now);
                z.next = now + 3.0;
                go(z, p);
                return true;
            };
            bool took = false;
            for (const Survivor& s : g_surv_) if (!took && !s.down) took = take(s.p);
            for (const Ped& p : g_follow) if (!took) took = take(p);
        }
    }
    slow(z, now);
    // what they do
    switch (z.mind) {
    case kIdle: roam(z, at, now); break;
    case kLook:
        if (now < z.next) break;
        if (!z.comes) {  // only wondered; some shuffle a few steps that way
            const float d_ = std::max(1.f, flat(at, z.goal)), step = std::min(d_, rnd(4.f, 9.f));
            const Vector3 to = game::vec(at.x + (z.goal.x - at.x) / d_ * step, at.y + (z.goal.y - at.y) / d_ * step, at.z);
            idle(z, at, now);
            if (!z.room && rnd(0.f, 1.f) < 0.5f) head(z, at, to, now);
            break;
        }
        setMind(z, kCome, now);
        walkTo(z, z.goal, z.runner ? 2.f : 1.f);
        break;
    case kCome:
        if (now - z.sensed > z.patience) { ++g_count.lost; idle(z, at, now); break; }  // on the way there too: only a new sight or sound keeps them going
        if (flat(at, z.last) > 0.35f) z.last = at, z.moved = now;
        if (flat(at, z.goal) < 2.2f || now - z.moved > 2.4) {  // there, or no way there
            setMind(z, kSearch, now);
            z.next = now + rnd(0.8f, 1.8f);
            TASK::TASK_STAND_STILL(z.p, 6000);
        }
        break;
    case kSearch:
        if (now - z.sensed > z.patience) { ++g_count.lost; idle(z, at, now); break; }
        if (now >= z.next) { z.next = now + rnd(4.f, 6.f); walkTo(z, ring(z.goal, 3.f, 7.f), 1.f); }
        break;
    case kChase: {
        const bool you = z.prey == me;
        if (!game::exists(z.prey) || (you ? g_you.down : dead(z.prey))) { idle(z, at, now); break; }
        const Vector3 there = you ? g_you.at : game::coords(z.prey);
        const float away = game::dist(at, there);
        if (!you && away < 16.f) z.sensed = now, z.goal = there;
        if (heard && you) z.sensed = now, z.goal = g_you.at;
        if (now - z.sensed > 3.0 && away > 4.f) {  // out of sight: to the last place they knew
            setMind(z, kCome, now);
            walkTo(z, z.goal, z.runner ? 2.f : 1.f);
            break;
        }
        const bool level = std::fabs(at.z - there.z) < 1.4f, reach = away < (kOwnWalks ? 2.9f : 1.9f) && level && !yes(PED::IS_PED_RAGDOLL(z.p)) && !(you && g_you.car);
        if (reach && now >= z.bite) {
            const int how = attack(z.p, z.prey);
            if (how != 0) z.struck = now;
            if (how > 0) { z.bite = now + rnd(1.6f, 2.4f), z.next = now + 1.8, g_count.bites += you; if (you) blow(z); break; }  // its own, with the harm it does
            z.bite = now + (how < 0 ? rnd(1.5f, 2.2f) : 0.4f);  // 0: it can't reach from here, closer
            if (how < 0 && !(you && player::state().god)) {
                const int most = ENTITY::GET_ENTITY_MAX_HEALTH(z.prey, FALSE);
                PED::APPLY_DAMAGE_TO_PED(z.prey, std::max(2, most * (you ? 5 : 12) / 100), 0, z.p, FALSE, 0u);
                g_count.bites += you;
                if (you) blow(z);
            }
            if (away > 0.9f) go(z, z.prey, 0.6f), z.next = now + 1.5;
        } else if (you && g_you.car && away < 5.f && now >= z.next) {  // round your car, not like posts beside it
            z.next = now + rnd(2.5f, 4.5f);
            walkTo(z, ring(there, 2.f, 4.5f), 1.f);
        } else if (now >= z.next) {
            z.next = now + 2.0;
            if (away < 1.3f) TASK::TASK_TURN_PED_TO_FACE_ENTITY(z.p, z.prey, 1200, 0.f, 0.f, 0.f);
            else if (ENTITY::GET_ENTITY_SPEED(z.p) < 0.25f) go(z, z.prey, 0.8f);
        }
        break;
    }
    }
}
bool ownFreed(const Ped& p);  // ported_zworld_own.inl
bool free(Dead& z, const Vector3& at, double now) {  // not somebody else's for now: Freeze Traffic & Peds, a power that throws them
    if (!g_walk && nocat::feud::teamOf(z.p) < 0) {  // Riot Mode or Street War is over: one of ours again. While it lasts they are a side of it that bites (hunt)
        nocat::feud::join(z.p, nocat::feud::kZombies, 0, false);
        PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(z.p, TRUE);
        harmless(z.p);
        idle(z, at, now);
        return true;
    }
    const bool frozen = game::nativeOk(kIsFrozen) && yes(vh::invoke<BOOL>(kIsFrozen, z.p));
    if (frozen && ownFreed(z.p)) return true;  // taken for one of the city's own: it isn't
    if (frozen || yes(PED::IS_PED_RAGDOLL(z.p))) { z.moved = now; return false; }
    if (!g_walk && z.mind != kChase && yes(PED::IS_PED_IN_COMBAT(z.p, game::me())) && !g_you.down) {  // sent after you by something else: Whole City Hates You
        setMind(z, kChase, now);
        z.prey = game::me(), z.you = true, z.sensed = now, z.next = now + 3.0;
        go(z, z.prey);
    }
    return true;
}
// Nobody dead just stands there: who hasn't got a metre away in three seconds and strikes nobody gets another way, the next time one out of your sight another place.
void nudge(Dead& z, const Vector3& at, double now) {
    if (z.stood <= 0 || game::dist(at, z.mark) > 1.f) { z.mark = at, z.stood = now; if (now - z.nudged > 20.0) z.nudges = 0; return; }
    if (now - z.stood < 3.0 || z.d > 95.f || now - z.struck < 3.5 || (z.mind != kIdle && now - z.since < 2.0)) return;
    if (now - z.stood < 4.6 && ENTITY::GET_ENTITY_SPEED(z.p) > 0.25f) return;  // it has just set out
    z.stood = now - 0.6, z.nudged = now;
    if (++z.nudges >= 2 && !visible(game::vec(at.x, at.y, at.z - 1.f))) {
        Vector3 to;
        const Vector3* s = z.room ? roomSpot(z.room) : nullptr;
        bool ok = z.room ? s != nullptr : g_city ? citySpot(g_you.at, 25.f, 75.f, &to) : pavement(ring(g_you.at, 35.f, 85.f), &to) && roomOf(to) == 0 && std::fabs(to.z - g_you.at.z) < 15.f;
        if (s) to = *s;
        if (ok && flat(to, g_you.at) > (z.room ? 3.f : 20.f) && !visible(to)) {
            putAt(z.p, game::vec(to.x, to.y, to.z + 1.f), rnd(0.f, 6.28f));
            const Vector3 there = game::coords(z.p);
            z.mark = there, z.stood = now, z.nudges = 0;
            return idle(z, there, now);
        }
    }
    if (z.mind == kChase) { z.next = now + 2.5; return walkTo(z, ring(game::exists(z.prey) ? game::coords(z.prey) : at, 2.f, 6.f), 1.f); }
    if (z.nudges % 2 == 0) { if (z.mind != kIdle) setMind(z, kIdle, now); z.rest = false, z.goal = at, z.goal.x += 60.f, z.moved = now + 4.0, z.next = now + 6.0; TASK::TASK_WANDER_STANDARD(z.p, 10.f, 10); z.walk = 0; return; }
    z.stuck = 1;
    if (z.mind != kIdle) setMind(z, kIdle, now), z.prey = Ped{}, z.you = false, z.comes = true;
    leg(z, at, now);
}
void sendAfter(const Ped& p, const Ped& foe, double now) {  // Riot Mode, Street War: this one is its enemy
    const bool you = foe == game::me();
    if (you && (g_unseen || g_you.down || player::state().invisible || player::state().everyoneIgnore)) return;
    for (Dead& z : g_z) {
        if (!(z.p == p) || z.down) continue;
        const bool same = z.mind == kChase && z.prey == foe;
        if (z.mind == kChase && !same && now - z.since < 4.0) return;
        z.sensed = now, z.goal = game::coords(foe), z.you = you;
        if (same) return;
        z.prey = foe;
        setMind(z, kChase, now);
        z.next = now + 3.0;
        return go(z, foe);
    }
}
void mindTick(double now, const Ped& me, bool down) {
    youTick(now, me, down);
    travel(now);
    if (g_z.empty()) return;
    static double s_was = 0, s_owed = 0;
    s_owed = std::min(8.0, s_owed + double(g_z.size()) * std::clamp(now - s_was, 0.0, 0.2) / 0.5);
    s_was = now;
    const size_t each = size_t(s_owed);
    s_owed -= double(each);
    for (size_t k = 0; k < each && !g_z.empty(); ++k) {
        if (g_turn >= g_z.size()) g_turn = 0;
        const size_t i = g_turn;
        Dead& z = g_z[i];
        if (!game::exists(z.p)) { g_z.erase(g_z.begin() + long(i)); continue; }
        ++g_turn;
        if (z.p == me || bodyguards::isBodyguard(z.p)) {  // you play as one, or one works for you now: yours
            attackDrop(z.p);
            const Hash group = PED::GET_PED_RELATIONSHIP_GROUP_HASH(z.p);
            const bool theirs = nocat::feud::teamOf(z.p) == nocat::feud::kZombies && !bodyguards::isBodyguard(z.p);
            nocat::feud::leave(z.p, nocat::feud::kZombies);
            if (group && !theirs) PED::SET_PED_RELATIONSHIP_GROUP_HASH(z.p, group);
            nocat::ported_better::zombieWalk(z.p, false);
            g_z.erase(g_z.begin() + long(i));
            continue;
        }
        if (yes(ENTITY::IS_ENTITY_ATTACHED(z.p))) { z.stood = 0; continue; }  // held by a power, stuck to the ball
        const Vector3 at = game::coords(z.p);
        const float d = z.d = flat(at, g_you.at);
        if (!z.down && dead(z.p)) z.down = true, z.diedAt = now, attackDrop(z.p);
        float x, y;
        const bool shown = game::worldToScreen(at, &x, &y);
        const bool far_ = d > (z.room ? 110.f : 135.f) || (d > 100.f && !shown && g_you.speed > 12.f);
        const bool lost = g_city && (!zp::within(at) || at.z < 140.f);  // over the edge
        if (far_ && !lost && onTheWay(z, d, now)) continue;  // it is put near you again in a moment
        if (far_ || lost || (z.down && !shown && (now - z.diedAt > 60.0 || d > 70.f))) {
            attackDrop(z.p);
            gone(z.p);
            g_z.erase(g_z.begin() + long(i));
            continue;
        }
        if (z.down) continue;
        if (d > 95.f) z.stood = 0;
        if ((d > (g_city ? 40.f : 60.f) && z.mind == kIdle && !z.horde && (z.skip = !z.skip))) continue;
        bareHands(z, now);
        if (free(z, at, now)) think(z, now, me), nudge(z, at, now);
        else z.mark = at, z.stood = now;
    }
    static double s_next = 0;
    if (now < s_next && s_next - now < 3.0) return;
    s_next = now + 1.0;
    recycle(now);
    g_near50 = 0;
    int rays = 0;
    for (const Dead& z : g_z) {  // six are enough to know
        if (!g_city && (g_near50 >= 6 || rays >= 14)) break;
        if (z.down || z.room || !game::exists(z.p)) continue;
        const Vector3 at = game::coords(z.p);
        if (g_city) { g_near50 += flat(at, g_you.at) < 40.f; continue; }
        if (flat(at, g_you.at) < 50.f) ++rays, g_near50 += openTo(g_you.at, game::vec(at.x, at.y, at.z - 0.8f));
    }
    for (size_t i = g_surv_.size(); i-- > 0;) {
        Survivor& s = g_surv_[i];
        const bool there = game::exists(s.p);
        if (there && !s.down && dead(s.p)) s.down = true, s.diedAt = now;
        const Vector3 at = there ? game::coords(s.p) : Vector3{};
        if (there && flat(at, g_you.at) < 150.f && !(s.down && now - s.diedAt > 60.0 && !visible(at)) && g_surv) continue;
        if (there) gone(s.p);
        g_surv_.erase(g_surv_.begin() + long(i));
    }
}
