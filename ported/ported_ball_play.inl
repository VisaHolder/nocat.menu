// Rolling Ball, a round: GTAmari's mod/main.lua, StackOwOFlow, a68d692 (MIT). The ball isn't physics: this owns its place and turn. Each frame it
// moves the ball, turns it by distance over radius, puts it on the ground with a ray down and stops it at walls with rays ahead. What sticks has
// its collision off and rides on the ball. Every thing remembers where it was, and stop() gives each one back by itself.
constexpr double kRadius = 0.425;        // when the ball can't be measured
constexpr double kFeet = 1.0;            // your position is about 1 m above your feet
constexpr size_t kMostItems = 120;       // shown on the ball; after that the smallest go inside it and still count
constexpr size_t kFullLook = 70;         // down to this many the smallest make room when the game's numbers get low
constexpr size_t kMostCopies = 90;       // pieces of split rows that stand there
constexpr double kFull = 20.5;           // m of radius: just past the last goal nothing more is taken (the original once crashed at 57 m)
constexpr int kHandlesLow = 420, kHandlesOut = 330, kSpare = 60;
constexpr int kEverything = kWorld | kCars | kThings;

struct Item {
    Entity e, original;                  // original: e is only a copy of it, and it waits, hidden, where it was
    int pin = 0;                         // the original's then
    D d;
    uint64_t model = 0;
    V pos, rot;                          // home
    V off, offRot;                       // on the ball
    double out = 0, grown = 0;
    bool ped = false, frozen = false, lost = false, unseen = false, piece = false, copy = false;
};
using P = std::shared_ptr<Item>;
struct Home { P item; V pos; Entity again; int pin = 0; };
struct Loose { P item; double until = 0; };
struct Round {
    int coming = 0;                      // the ball is being made
    Ped me;
    Entity ball;
    V pos, vel, stood, safe, camAt;
    M rot;
    double radius = kRadius, least = kRadius, base = kRadius, tall = kRadius, angle = 0, pace = 0;
    double core = kRadius, coreTo = kRadius, scale = 1;  // the ball itself is drawn with this radius and always touches the ground
    bool inflates = false;
    double level = 0, ground = 0;        // the height you're on, and what is under the ball
    bool hasGround = false, sea = false, lifts = false, hasSafe = false;
    double seaTop = 0, seaBed = 0;
    std::vector<P> items, buried;
    std::vector<Loose> loose;            // knocked off. They still go home at the end
    std::vector<Home> homes;
    size_t home = 0, look = 0;
    int count = 0;
    std::unordered_set<uint64_t> refused, twins;  // models the game can't attach at all, or only a copy of
    int twinId = 0;
    P twin;
    Sweep sweep;
    int kind = 0;
    std::vector<Piece> close, fit, gone, copies;  // map pieces around; those the ball can take now; taken ones; stand-ins for split rows
    std::set<std::pair<uint64_t, uint32_t>> taken;
    std::unordered_map<uint64_t, bool> rows;      // true once its copies stand there
    int copyId = 0;
    Piece copying;
    uint64_t splitRow = 0;
    std::vector<Piece> split;
    size_t splitAt = 0;
    int splitId = 0;
    double reach = 0;
    double last = 0, nextScan = 0, nextMap = 0, nextFit = 0, nextBury = 0, nextCopy = 0, nextHome = 0, nextPolice = 0, hitAt = -10, lastHit = -10;
    int hits = 0;
    double frame = 16, slow = 0;
    Goal goal;
    bool full = false;
    // finding a way
    double thinAt = -1, plowUntil = -1, triedAt = -1, sideUntil = -1, outUntil = -1, wedgeAt = -1, backUntil = -1, roundAt = -10;
    int side = 0;
    V triedPos, outWay, wedgePos, backFrom;
    std::vector<V> trail, crumbs;
    // the camera
    int cam = 0;
    double camRadius = 0, camBack = 0, tilt = 0, up = 0, tiltAt = 0;
    double stopHeld = 0;
    // for the checks
    double startedAt = 0, work = 0, workMost = 0, walked = 0;
    int frames = 0;
};
Round b;
bool g_want = false, g_on = false, g_clock = true;
double g_now = 0;
uint32_t g_ticks = 0;                    // the menu's frames, for the checks
bool g_auto = false;                     // the lab rolls by itself
double g_autoWay = 0, g_autoTurn = 0;

V corePos() { return {b.pos.x, b.pos.y, b.pos.z - (b.inflates ? std::max(0.0, b.radius - b.scale * b.base) : 0.0)}; }
bool hold(const Entity& e, const V& off, const V& rot) { return attach(e, b.ball, off * (1 / b.scale), rot); }

// ---- putting things back ----
void putBack(Item& i) {
    if (i.piece) return dropCopy(i.e);  // the piece itself comes back with all the others
    if (i.copy) {
        dropCopy(i.e);
        const Entity own = held(i.original, i.pin);
        if (exists(own)) show(own, true);
        return letGo(i.pin);
    }
    i.e = held(i.e, i.pin);
    if (exists(i.e)) {
        detach(i.e, i.pin <= 0);  // people and cars awake
        move(i.e, i.pos);
        turn(i.e, i.rot);
        show(i.e, true);
        if (i.frozen) freeze(i.e, false);
    }
    letGo(i.pin);
}
bool inAThing(const V& at) {  // would you stand in something that has come back?
    for (const Piece& p : b.gone) if (holds(p, at)) return true;
    const auto in_ = [&](const P& i) { return !i->piece && bulk(i->d) > 0.5 && dist(i->pos, at) < longest(i->d) + 2 && inBox(at, i->pos, i->rot, i->d, 0.3); };
    for (const P& i : b.items) if (in_(i)) return true;
    for (const P& i : b.buried) if (in_(i)) return true;
    for (const Loose& l : b.loose) if (in_(l.item)) return true;
    return false;
}
int g_leftHidden = 0;  // map pieces still hidden after the last round: 0
void stop(const char* why) {
    g_want = false;
    if (!g_on) return;
    g_on = false;  // first, so nothing brings us back here
    ++g_epoch;
    if (b.cam) {
        CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
        CAM::DESTROY_CAM(b.cam, FALSE);
        b.cam = 0;
    }
    swept(&b.sweep);
    if (exists(b.me) && !::player::state().noRagdoll) PED::SET_PED_CAN_RAGDOLL(b.me, TRUE);
    for (Home& h : b.homes) {  // a new one the game made takes the place of a thing it forgot
        if (!h.again.valid()) continue;
        const Entity own = held(h.item->copy ? h.item->original : h.item->e, h.item->pin), again = held(h.again, h.pin);
        if (exists(again) && (h.item->lost || !exists(own))) show(again, true);
        letGo(h.pin);
    }
    for (const P& i : b.items) putBack(*i);
    for (const P& i : b.buried) if (!i->lost) putBack(*i);
    for (Loose& l : b.loose) {
        Item& i = *l.item;
        if (!i.copy) {
            i.e = held(i.e, i.pin);
            if (!exists(i.e) || i.e == game::vehicle()) { letGo(i.pin); continue; }  // not the car you just got into
            if (i.pin > 0) attach(i.e, b.ball, {}, {});  // it is awake and would fall over at home: only being let go by the ball puts it to rest
        }
        putBack(i);
    }
    if (b.twin) letGo(b.twin->pin);
    g_leftHidden = city::back();
    for (const Piece& p : b.copies) if (!b.taken.count(p.id())) dropCopy(p.copy);
    for (const Piece& p : b.split) if (p.hasCopy) dropCopy(p.copy);
    for (const Copy& c : g_copies) if (c.e.valid()) dropCopy(c.e);
    g_copies.clear();
    const Ped me = game::me();
    if (b.ball.valid() && me == b.me && alive(me) && !loading() && !yes(PED::IS_PED_IN_ANY_VEHICLE(me, TRUE, FALSE, FALSE)) && inAThing(posOf(me)))
        for (size_t i = b.crumbs.size(); i-- > 0;) if (i == 0 || !inAThing(b.crumbs[i])) { move(me, b.crumbs[i]); break; }  // back out of the house that is there again
    if (b.ball.valid()) dropCopy(b.ball);
    policeBack();
    ended();
    if (why && b.ball.valid()) util::notify("The ball is gone: %s. It was %s across, with %d thing%s", why, sizeText(b.radius).c_str(), b.count, b.count == 1 ? "" : "s");
    b = Round{};
}
void start() {
    if (!begin("Rolling Ball", stop)) { g_want = false; return; }
    const Ped me = game::me();
    if (yes(PED::IS_PED_IN_ANY_VEHICLE(me, TRUE, FALSE, FALSE))) { ended(); g_want = false; util::notify("Get out of the vehicle first"); return; }
    b = Round{};
    ++g_epoch;
    g_copies.clear();
    b.me = me;
    b.angle = game::heading(me);
    b.startedAt = g_now = util::now();
    V at = beside(posOf(me), b.angle, kRadius);
    at.z += kRadius - kFeet;
    b.pos = at;
    b.coming = askCopy(util::modelKey("prop_am_swissball_01a"), at);
    if (!b.coming) { ended(); g_want = false; util::notify("The menu is busy: try again in a moment"); return; }
    g_on = true;
}
void toggle() { if (g_want) start(); else stop("you stopped it"); }
void rollOut() {  // the ball is there
    Entity e;
    const int r = copyDone(b.coming, &e);
    if (!r) return;
    b.coming = 0;
    if (r < 0) { stop(nullptr); util::notify("The game didn't give a ball. Try again"); return; }
    const V p = posOf(b.me);
    uint64_t model = 0;
    const D* d = boxOf(e, kThing, &model);
    b.ball = e;
    b.angle = game::heading(b.me);
    b.radius = b.least = b.base = b.tall = b.core = b.coreTo = d ? longest(*d) / 2 : kRadius;
    b.stood = b.safe = p;
    b.hasSafe = true;
    b.crumbs = {p};
    b.pos = beside(p, b.angle, b.radius);
    b.level = b.ground = p.z - kFeet;
    b.hasGround = true;
    b.pos.z = b.ground + b.radius;
    b.last = b.startedAt = g_now;
    solid(e, false);
    b.stopHeld = -1;  // a button still held from the menu isn't a press
    PED::SET_PED_CAN_RAGDOLL(b.me, FALSE);
    city::mapOk();
    util::notify(g_clock ? "Roll into things smaller than the ball. Make it 2 m in 4 minutes" : "Roll into things smaller than the ball. First goal: 2 m");
}

// ---- what can stick ----
int looseAt(const Entity& e, uint64_t model) {  // knocked off a moment ago: which one, else -1
    for (size_t i = 0; i < b.loose.size(); ++i) {
        Item& l = *b.loose[i].item;
        if (l.model != model) continue;
        if (!l.copy) l.e = held(l.e, l.pin);
        if (sameThing(l.e, e)) return int(i);
    }
    return -1;
}
bool ours(const Entity& e) {  // copies that wait for their turn
    for (const Piece& p : b.copies) if (p.copy == e) return true;
    for (const Piece& p : b.split) if (p.hasCopy && p.copy == e) return true;
    for (const Copy& c : g_copies) if (c.e == e) return true;
    return false;
}
const D* pickable(const Entity& e, Kind kind) {  // its box when the ball can take it now. The cheapest questions first: there can be hundreds around a big ball
    if (e == b.ball || e == b.me) return nullptr;
    uint64_t model = 0;
    const D* d = boxOf(e, kind, &model);
    if (!d || !sticks(*d, b.radius) || b.refused.count(model)) return nullptr;
    if (b.twin && b.twin->model == model && sameThing(held(b.twin->e, b.twin->pin), e)) return nullptr;
    const int l = looseAt(e, model);
    if (l >= 0) return g_now >= b.loose[size_t(l)].until && visible(e) ? d : nullptr;
    if (!visible(e) || (kind == kThing && yes(ENTITY::IS_ENTITY_A_MISSION_ENTITY(e)))) return nullptr;  // the story's own aren't for the ball. The flag can be on for everybody in the street (world.cpp), so people and cars go by stranger() below
    if (attached(e) && (kind != kPed || !yes(ENTITY::IS_ENTITY_ATTACHED_TO_ANY_OBJECT(e)) || onIt(e, b.ball))) return nullptr;  // held or worn by something. People may sit on a chair
    if (kind == kThing) return ours(e) || game::spawnedByKerosene(e) ? nullptr : d;
    const auto stranger = [](const Entity& x) { return game::streetEntity(x) && (!game::spawnedByKerosene(x) || nocat::ported_zworld::mine(x)) && !bodyguards::isBodyguard(toHandle(x)); };
    if (!stranger(e)) return nullptr;  // nobody's own car or helper
    const Ped driver = kind == kCar ? VEHICLE::GET_PED_IN_VEHICLE_SEAT(e, -1) : Ped{};
    return exists(driver) && !stranger(driver) ? nullptr : d;
}
Kind kindOf(const Entity& e) { return yes(ENTITY::IS_ENTITY_A_PED(e)) ? kPed : yes(ENTITY::IS_ENTITY_A_VEHICLE(e)) ? kCar : kThing; }

// ---- the ball's own size ----
void swell() {  // to where the things on it are
    double sum = 0;
    for (const P& i : b.items) sum += i->out;
    b.coreTo = std::max(b.coreTo, coreFor(b.radius, b.items.empty() ? 0 : sum / double(b.items.size())));
}
void inflate(double dt) {
    if (b.inflates && b.radius != b.tall) b.pos.z += b.radius - b.tall;  // it grew: up at once, its underside stays where it was
    b.tall = b.radius;
    if (b.coreTo < b.radius * kCoreLeast) swell();
    b.coreTo = std::min(b.coreTo, std::max(b.radius, b.least));
    b.core = b.coreTo + (b.core - b.coreTo) * std::exp(-2.5 * dt);
    if (std::fabs(b.core - b.coreTo) < 0.005 * b.coreTo) b.core = b.coreTo;
    const double want = b.core / b.base;
    if (std::fabs(want - b.scale) <= 0.015 * b.scale && !(b.core == b.coreTo && std::fabs(want - b.scale) > 1e-3)) return;
    if (!city::wear(b.ball, float(want - 1))) return;
    b.inflates = true;
    b.scale = want;
    for (const P& i : b.items) {  // everything on it again, or it would move out with the surface
        i->out = lift(&i->off, i->offRot, i->d, b.scale * b.base);
        if (!i->copy && !i->piece) i->e = held(i->e, i->pin);
        if (exists(i->e)) hold(i->e, i->off, i->offRot);
    }
}

// ---- taking things ----
void bury(int at) {  // goes inside the ball: at home, but hidden until the round ends
    if (at < 0 || at >= int(b.items.size())) return;
    const P i = b.items[size_t(at)];
    b.items.erase(b.items.begin() + at);
    if (i->piece) return putBack(*i);
    if (i->copy) {
        dropCopy(i->e);
        i->e = i->original;
        i->copy = false;
        b.buried.push_back(i);
        return;
    }
    i->e = held(i->e, i->pin);
    if (!exists(i->e)) { i->lost = true; return letGo(i->pin); }
    detach(i->e, i->pin <= 0);
    move(i->e, i->pos);
    turn(i->e, i->rot);
    show(i->e, false);
    if (i->pin <= 0) { freeze(i->e, true); i->frozen = true; }  // or it falls through the ground
    b.buried.push_back(i);
}
int smallest(bool copy = false) {  // not one that has just stuck. copy: only one that holds one of the game's places
    int best = -1;
    double least = 0;
    for (int i = 0; i < int(b.items.size()) - 5; ++i) {
        const Item& it = *b.items[size_t(i)];
        if (copy && !it.piece && !it.copy) continue;
        const double l = longest(it.d);
        if (best < 0 || l < least) { best = i; least = l; }
    }
    return best;
}
bool makeRoom() {  // before one more copy
    if (handles() < kHandlesOut) return false;
    if (room(1, kSpare)) return true;
    bury(smallest(true));
    return room(1, kSpare / 2);
}
void counted(const D& d, double share, double* grown, int n = 1) {
    b.radius = grow(b.radius, d, share, grown);
    b.count += n;
    sounds::play(sizeOf(d) > b.radius * 0.5 ? sounds::kThud : sounds::kPop);
    if (b.items.size() > kMostItems) bury(smallest());
}
void forgetHome(const P& i) { if (!b.homes.empty() && b.homes.back().item == i) b.homes.pop_back(); }
void take(const Entity& e, Kind kind, const D& d) {
    const P i = std::make_shared<Item>();
    i->e = e;
    i->d = d;
    i->model = game::modelOf(e);
    i->pin = kind == kThing ? pinOf(e) : 0;
    i->pos = posOf(e);
    i->rot = rotOf(e);
    i->ped = kind == kPed;
    place(corePos(), b.rot, b.radius, i->pos, i->rot, d, &i->off, &i->offRot);
    if (b.inflates) i->out = lift(&i->off, i->offRot, d, b.scale * b.base);
    const int l = looseAt(e, i->model);
    if (l >= 0) {  // it was on the ball before: home is still where it was first found
        const P old = b.loose[size_t(l)].item;
        b.loose.erase(b.loose.begin() + l);
        i->pos = old->pos;
        i->rot = old->rot;
        for (Home& h : b.homes) if (h.item == old) h.item = i;
        letGo(old->copy ? i->pin : old->pin);
        if (old->copy) { i->original = old->original; i->pin = old->pin; i->copy = true; }
    } else if (kind == kThing) b.homes.push_back({i, i->pos, Entity{}, 0});
    if (speck(d, b.radius, b.slow) && !i->copy) {
        b.buried.push_back(i);
        show(e, false);
        if (i->pin <= 0) { freeze(e, true); i->frozen = true; }
        return counted(d, 0.5, &i->grown);
    }
    const bool twin = kind == kThing && !i->copy && b.twins.count(i->model);
    b.items.push_back(i);
    if (!twin) {
        if (kind == kPed) rouse(e);
        solid(e, false);
        if (hold(e, i->off, i->offRot)) return counted(d, 0.5, &i->grown);
        if (attached(e)) detach(e, i->pin <= 0);
        solid(e, true);
    }
    b.items.pop_back();
    if (l >= 0) { b.refused.insert(i->model); b.loose.push_back({i, g_now + 1.5}); return; }  // it still goes home at the end
    if (kind != kThing || i->pin <= 0) b.refused.insert(i->model);
    else {  // the game can't attach it: a copy of it goes on the ball
        b.twins.insert(i->model);
        if (!b.twinId && g_now >= b.nextCopy && makeRoom() && (b.twinId = askCopy(i->model, i->pos))) { b.twin = i; return; }  // (home stays noted)
    }
    forgetHome(i);
    letGo(i->pin);
}
void twinTick() {
    if (!b.twinId) return;
    Entity c;
    const int r = copyDone(b.twinId, &c);
    if (!r) return;
    const P i = b.twin;
    b.twin.reset();
    b.twinId = 0;
    b.nextCopy = g_now + 0.06 + 0.34 * b.slow;
    const Entity own = held(i->e, i->pin);
    bool ok = r > 0 && exists(own) && visible(own) && touches(b.pos, b.radius + 2, i->pos, i->rot, i->d);
    if (ok) {
        turn(c, i->rot);
        place(corePos(), b.rot, b.radius, i->pos, i->rot, i->d, &i->off, &i->offRot);
        if (b.inflates) i->out = lift(&i->off, i->offRot, i->d, b.scale * b.base);
        ok = hold(c, i->off, i->offRot);
        if (!ok) b.refused.insert(i->model);
    } else if (r < 0) b.refused.insert(i->model);
    if (!ok) {
        dropCopy(c);
        b.homes.erase(std::remove_if(b.homes.begin(), b.homes.end(), [&](const Home& h) { return h.item == i; }), b.homes.end());
        return letGo(i->pin);
    }
    show(own, false);
    i->original = own;
    i->e = c;
    i->copy = true;
    b.items.push_back(i);
    counted(i->d, 0.5, &i->grown);
}
void scan() {  // one kind of thing after the other, a bit each frame
    if (b.radius >= kFull) {
        if (!b.full) { b.full = true; util::notify("The ball is as big as it gets. Keep rolling as long as you like"); }
        return swept(&b.sweep);
    }
    if (!b.sweep.on) {
        if (g_now < b.nextScan) return;
        const int left = handles();
        if (left < kHandlesLow && g_now >= b.nextBury && b.items.size() > (left < kHandlesOut ? size_t(5) : kFullLook)) { b.nextBury = g_now + 0.5; bury(smallest()); }
        b.nextScan = g_now + (left < kHandlesOut ? 0.2 : b.radius > 1 ? 0.067 : 0.034);
        if (left < kHandlesOut) return;
        b.kind = b.kind % 3 + 1;
        b.sweep = sweep(b.pos, b.radius * 2 + 2, Kind(b.kind));
    }
    const double began = util::now();
    do {
        Entity e;
        if (!next(&b.sweep, &e)) return swept(&b.sweep);
        if (!exists(e)) continue;
        uint64_t model = 0;
        const D* d = boxOf(e, b.sweep.kind, &model);
        if (!d || !sticks(*d, b.radius) || !touches(b.pos, b.radius, posOf(e), rotOf(e), *d) || !pickable(e, b.sweep.kind)) continue;
        take(e, b.sweep.kind, *d);
    } while (util::now() - began < 0.0015);
}
void lookAfter() {  // one a frame: a person who isn't where they stuck (the game gave them something to do) goes back on the ball
    if (b.items.empty()) return;
    b.look = (b.look + 1) % b.items.size();
    const Item& i = *b.items[b.look];
    if (!i.ped || !exists(i.e)) return;
    if (onIt(i.e, b.ball) && dist(posOf(i.e), corePos()) < len(i.off) + 2) return;
    rouse(i.e);
    solid(i.e, false);
    hold(i.e, i.off, i.offRot);
}
// The game forgets objects it is far from, also those the ball has, and puts a new one in the old place when you come back. So one place at a time is
// looked at, and a new one there is hidden too.
void lookHome() {
    if (b.homes.empty() || g_now < b.nextHome || handles() < kHandlesOut) return;
    b.nextHome = g_now + 0.03;
    b.home = (b.home + 1) % b.homes.size();
    Home& h = b.homes[b.home];
    if (h.item == b.twin || dist(h.pos, b.pos) > 200 + b.radius) return;
    Sweep s = sweep(h.pos, 0.5, kThing);
    Entity e;
    while (next(&s, &e)) {
        if (!exists(e) || game::modelOf(e) != h.item->model || !visible(e) || dist(posOf(e), h.pos) >= 0.3 || attached(e) || ours(e) || looseAt(e, h.item->model) >= 0) continue;
        letGo(h.pin);
        h.again = e;
        h.pin = pinOf(e);
        show(e, false);
    }
    swept(&s);
}
void crash(const V& away, double walk) {  // three hard hits in a row cost what stuck last, the outermost ones
    const int n = lost(std::min(impact(b.vel, away), walk), int(b.items.size()));
    if (!n || g_now < b.hitAt) return;
    b.hitAt = g_now + 0.7;
    sounds::play(sounds::kCrash);
    b.hits = g_now - b.lastHit <= 6 ? b.hits + 1 : 1;
    b.lastHit = g_now;
    if (b.hits < 3) return;
    b.hits = 0;
    for (int k = 0; k < n; ++k) {
        int at = int(b.items.size()) - 1;
        while (at >= 0 && b.items[size_t(at)]->piece) --at;  // a building stays on
        if (at < 0) return;
        const P i = b.items[size_t(at)];
        b.items.erase(b.items.begin() + at);
        if (!i->copy) i->e = held(i->e, i->pin);
        b.loose.push_back({i, g_now + 1.5});
        b.radius = std::max(b.least, shrink(b.radius, i->grown));
        --b.count;
        if (!exists(i->e)) continue;
        const V way = wayOut(away, k), mid = apply(fromEuler(i->rot), (i->d.lo + i->d.hi) * 0.5);
        detach(i->e, true);
        move(i->e, b.pos + way * (b.radius + longest(i->d) / 2 + 0.1) - mid);
        turn(i->e, i->rot);
        if (i->copy) freeze(i->e, false);
        solid(i->e, true);
        PHYSICS::ACTIVATE_PHYSICS(i->e);
        ENTITY::SET_ENTITY_VELOCITY(i->e, out({way.x * 2, way.y * 2, 2}));
    }
}

// ---- taking pieces of the city ----
void stickPiece(const Piece& p, const Entity& copy) {
    const P i = std::make_shared<Item>();
    i->e = copy;
    i->piece = true;
    i->d = p.d;
    i->model = p.key;
    i->pos = p.pos;
    i->rot = p.rot;
    place(corePos(), b.rot, b.radius, p.pos, p.rot, p.d, &i->off, &i->offRot);
    if (b.inflates) i->out = lift(&i->off, i->offRot, p.d, b.scale * b.base);
    if (!hold(copy, i->off, i->offRot)) { b.refused.insert(p.key); dropCopy(copy); return; }
    if (!p.hasCopy && !city::hide(p.e)) { dropCopy(copy); return; }  // the real one can't go: then neither can the copy come
    b.items.push_back(i);
    b.gone.push_back(p);
    b.reach = std::max(b.reach, reachOf(p.d, i->off, i->offRot));
    counted(p.d, kMapGrowth, &i->grown);
}
void swallow(const Piece& p) {  // specks next to the ball: a copy costs time, so it takes them, the whole row, without one
    int n = 0;
    b.rows[p.e] = true;
    if (!city::hide(p.e)) return;
    const Piece first = p;
    for (const Piece& q : b.close) if (q.e == first.e && b.taken.insert(q.id()).second) { ++n; b.gone.push_back(q); }
    counted(first.d, kMapGrowth * n, nullptr, n);
}
// A row of the same piece can only be hidden as a whole. So before the ball gets to it each of its pieces gets a copy in its place, and the ball takes those.
void splitDrop() {
    for (const Piece& p : b.split) if (p.hasCopy) dropCopy(p.copy);
    b.split.clear();
    b.splitRow = 0;
}
void cityTick() {  // copies on their way
    Entity c;
    if (b.copyId) if (const int r = copyDone(b.copyId, &c)) {
        const Piece p = b.copying;
        b.copyId = 0;
        if (r < 0) b.refused.insert(p.key);
        else if (!touches(b.pos, b.radius + 4, p.pos, p.rot, p.d)) { dropCopy(c); b.taken.erase(p.id()); }  // the ball went another way
        else { turn(c, p.rot); stickPiece(p, c); }
    }
    if (!b.splitRow) return;
    if (b.splitId) {
        const int r = copyDone(b.splitId, &c);
        if (!r) return;
        b.splitId = 0;
        Piece& p = b.split[b.splitAt];
        if (r < 0) { b.refused.insert(p.key); return splitDrop(); }
        turn(c, p.rot);
        p.copy = c;
        p.hasCopy = true;
        ++b.splitAt;
        b.nextCopy = std::max(b.nextCopy, g_now + 0.03 + 0.3 * b.slow);
    }
    if (b.splitAt < b.split.size()) {
        if (g_now >= b.nextCopy && !b.copyId) b.splitId = askCopy(b.split[b.splitAt].key, b.split[b.splitAt].pos);
        return;
    }
    if (!city::hide(b.splitRow)) { b.refused.insert(b.split[0].key); return splitDrop(); }
    b.rows[b.splitRow] = true;
    b.copies.insert(b.copies.end(), b.split.begin(), b.split.end());
    b.split.clear();
    b.splitRow = 0;
}
void scanCity() {
    if (b.radius >= kFull) { b.fit.clear(); return; }
    std::vector<Piece> fit;
    for (const std::vector<Piece>* list : {&b.close, &b.copies})
        for (const Piece& p : *list) {
            if (b.taken.count(p.id()) || b.refused.count(p.key)) continue;
            const auto r = b.rows.find(p.e);
            if (!p.hasCopy && r != b.rows.end() && r->second) continue;
            if (pieceFits(p, b.radius, b.level, b.sea, b.seaTop, b.seaBed)) fit.push_back(p);
        }
    b.fit = fit;
    if (b.copyId) b.fit.push_back(b.copying);  // on its way: no wall any more
    size_t waiting = 0;  // stand-ins that aren't on the ball yet
    for (const Piece& p : b.copies) waiting += !b.taken.count(p.id());
    for (const Piece& p : fit) {
        if (!p.hasCopy && speck(p.d, b.radius, b.slow)) {
            if (!b.taken.count(p.id()) && !b.rows.count(p.e) && touches(b.pos, b.radius, p.pos, p.rot, p.d)) swallow(p);
        } else if (p.n > 1 && !p.hasCopy) {
            if (!b.rows.count(p.e) && !b.splitRow && waiting < kMostCopies && room(int(p.n), kSpare) && touches(b.pos, b.radius + 5, p.pos, p.rot, p.d)) {
                b.split = city::row(p.e);
                b.splitAt = 0;
                b.splitId = 0;
                b.rows[p.e] = false;
                if (b.split.size() == p.n) b.splitRow = p.e; else { b.split.clear(); b.refused.insert(p.key); }
                return;
            }
        } else if (touches(b.pos, b.radius, p.pos, p.rot, p.d)) {
            if (p.hasCopy) { b.taken.insert(p.id()); return stickPiece(p, p.copy); }
            if (b.copyId || g_now < b.nextCopy || !makeRoom()) return;
            b.nextCopy = g_now + 0.06 + 0.34 * b.slow;
            if (!(b.copyId = askCopy(p.key, p.pos))) return;
            b.copying = p;
            b.taken.insert(p.id());
            return;
        }
    }
}

// ---- the way ahead ----
bool leftover(const Struck& h, double feet) {  // only the invisible rest of a taken building, or one the ball is about to take? What you could stand on still counts
    if (h.normal.z > 0.7 && std::fabs(h.point.z - feet) < 0.6) return false;
    for (const Piece& p : b.gone) if (holds(p, h.point)) return true;
    for (const Piece& p : b.fit) if (holds(p, h.point)) return true;
    return false;
}
bool solidRay(V from, const V& to, int flags, Struck* h) {  // goes on through what the ball is about to pick up or has just lost, to what is behind it
    const double l = dist(from, to);
    if (l < 1e-6) return false;
    const V dir = (to - from) * (1 / l);
    for (int pass = 0; pass < 12; ++pass) {
        if (!ray(from, to, flags, b.me, h)) return false;
        const Entity e = h->e;
        if (!exists(e)) { if (!leftover(*h, b.stood.z - kFeet)) return true; }
        else if (!(e == b.ball) && !onIt(e, b.ball)) {
            const Kind kind = kindOf(e);
            if (!pickable(e, kind) && looseAt(e, game::modelOf(e)) < 0) return true;
        }
        from = h->point + dir * 0.01;
        if (dot(to - from, dir) <= 0) return false;
    }
    return false;
}
V outward(const Struck& h, const V& dir) { return dot(h.normal, dir) > 0 ? h.normal * -1 : h.normal; }
std::vector<Hit> walls(const V& m) {  // rays ahead and to both sides, at the ball's middle and just over what it can climb
    std::vector<Hit> hits;
    const double l = std::hypot(m.x, m.y);
    if (l < 1e-4) return hits;
    const double ahead = std::atan2(-m.x, m.y);
    double low = climb(b.radius) + 0.02 - b.radius;
    if (b.sea) low = std::min(low + b.radius, b.radius * 0.9);  // half sunk: it climbs from the surface
    double ups[2] = {0, low};
    int n = 1;
    if (b.sea) ups[0] = low; else if (low < 0) n = 2;
    for (int u = 0; u < n; ++u) {
        const double reach = std::sqrt(std::max(0.0, b.radius * b.radius - ups[u] * ups[u]));  // the ball is narrower down there
        const V from = b.pos + V{0, 0, ups[u]};
        bool front = false, sides = false;
        Hit first{};
        for (const double t : {0.0, 0.8, -0.8}) {
            const V dir = forward(ahead + t);
            Struck h;
            if (!solidRay(from, from + dir * (reach + l + 0.1), kEverything, &h) || std::fabs(h.normal.z) >= 0.7) continue;
            const V out_ = outward(h, dir);
            const Hit hit{out_, dot(from - h.point, out_) - reach};
            if (t == 0) { front = true; first = hit; } else { sides = true; hits.push_back(hit); }
        }
        if (!front) continue;
        bool thin = !sides;  // a post or a thin trunk doesn't stop the ball: nothing beside it, on either side
        const V dir = forward(ahead), across = forward(ahead + kPi / 2) * (reach * 0.4);
        Struck h;
        for (const double s : {1.0, -1.0}) if (thin) { const V at = from + across * s; if (solidRay(at, at + dir * (reach + l + 0.1), kEverything, &h)) thin = false; }
        if (thin) b.thinAt = b.last; else hits.insert(hits.begin(), first);
    }
    return hits;
}
bool clearWay(const V& dir, double look) {  // room for the whole width of the ball?
    const double r = b.radius;
    const V side{dir.y, -dir.x, 0};
    double ups[2] = {std::min(0.0, climb(r) + 0.05 - r), 0};
    int n = ups[0] >= 0 ? 1 : 2;
    if (b.sea) { ups[0] = std::min(climb(r) + 0.05, r * 0.9); n = 1; }
    for (int u = 0; u < n; ++u) {
        const double wide = std::sqrt(std::max(0.0, r * r - ups[u] * ups[u])) * 0.95;
        for (const double edge : {0.0, -1.0, 1.0, -0.5, 0.5}) {
            const V from = b.pos + V{0, 0, ups[u]} + side * (edge * wide);
            Struck h;
            if (solidRay(from, from + dir * (std::sqrt(std::max(0.0, r * r - ups[u] * ups[u] - edge * wide * edge * wide)) + look), kEverything, &h) && std::fabs(h.normal.z) < 0.7) return false;
        }
    }
    return true;
}
bool around(V* way) {  // the way past something, as near to where you steer as there is room. It keeps to the side it chose, or it would dither at a corner
    if (g_now < b.outUntil) { *way = b.outWay; return true; }
    static const double kTurns[] = {0.3, 0.6, 0.9, 1.2, 1.5, 1.8, 2.3, 2.8};
    const int kept = g_now < b.sideUntil ? b.side : 0;
    const double look = 0.3 + b.radius * 0.25;
    const auto attempt = [&](int s, V* w) { for (const double t : kTurns) { *w = forward(b.angle + t * s); if (clearWay(*w, look)) return t; } return 0.0; };
    int s = kept ? kept : 1;
    double t = attempt(s, way);
    if (!t || !kept) { V other; const double less = attempt(-s, &other); if (less && (!t || less < t)) { *way = other; t = less; s = -s; } }
    b.sideUntil = t ? g_now + 1.5 : -1;
    b.side = s;
    b.outUntil = -1;
    if (t > 1.6) { b.outWay = *way; b.outUntil = g_now + 0.5; }
    return t > 0;
}
bool plow(bool pushed, double heading) {  // a big ball that gets nowhere against something it can't take goes through it
    if (!pushed || b.radius < 2.5) { b.triedAt = -1; return false; }
    if (g_now < b.plowUntil) return true;
    if (b.triedAt < 0) { b.triedAt = g_now; b.triedPos = b.pos; return false; }
    if (g_now - b.triedAt < 0.6) return false;
    const double got = dot(V{b.pos.x - b.triedPos.x, b.pos.y - b.triedPos.y, 0}, forward(heading));  // sideways along a wall doesn't count
    b.triedAt = g_now;
    b.triedPos = b.pos;
    if (got >= kPace * 0.3 * 0.6) return false;
    b.plowUntil = g_now + 1.5;
    b.triedAt = -1;
    return true;
}
bool backOut(bool pushed, double dt, V* m) {  // wedged: a small ball that gets nowhere rolls back the way it came
    if (b.backUntil > 0) {
        while (!b.trail.empty() && flat(b.trail.back(), b.pos) < 0.15) b.trail.pop_back();
        if (!b.trail.empty() && g_now < b.backUntil && flat(b.pos, b.backFrom) < 1.5 + b.radius) {
            const V to = b.trail.back();
            *m = V{to.x - b.pos.x, to.y - b.pos.y, 0} * std::min(1.0, kPace * dt / flat(to, b.pos));
            return true;
        }
        b.backUntil = b.wedgeAt = b.sideUntil = b.outUntil = -1;
    }
    if (b.trail.empty() || flat(b.trail.back(), b.pos) >= 0.4) { b.trail.push_back(b.pos); if (b.trail.size() > 40) b.trail.erase(b.trail.begin()); }
    if (!pushed || b.radius >= 2.5) { b.wedgeAt = -1; return false; }
    if (b.wedgeAt < 0 || flat(b.wedgePos, b.pos) >= 0.4 + 0.6 * b.radius) { b.wedgeAt = g_now; b.wedgePos = b.pos; }
    else if (g_now - b.wedgeAt >= 1.5) { b.backFrom = b.pos; b.backUntil = g_now + 4; }
    return false;
}

// ---- you ----
V viewRot() { const V r = in(CAM::GET_GAMEPLAY_CAM_ROT(2)); return game::rotIsDegrees() ? r * (kPi / 180) : r; }  // goes on turning while our camera is shown
bool stick(double* heading, double* much, bool* sprint) {
    if (g_auto) { *heading = g_autoWay; *much = 1; *sprint = false; return true; }
    *sprint = false;
    if (ui::isOpen() || ui::textInputActive()) return false;
    double x = 0, y = 0;
    util::Pad p{};
    if (util::padState(&p)) { x = p.lx / 32767.0; y = p.ly / 32767.0; *sprint = (p.buttons & 0x1000) != 0; }
    if (x * x + y * y < 0.04) { x = PAD::GET_CONTROL_NORMAL(0, util::joaat("INPUT_MOVE_LR")); y = -PAD::GET_CONTROL_NORMAL(0, util::joaat("INPUT_MOVE_UD")); }
    const double l = std::hypot(x, y);
    if (!(l >= 0.2)) return false;
    *sprint = *sprint || PAD::GET_CONTROL_NORMAL(0, util::joaat("INPUT_SPRINT")) > 0.5f;
    *heading = wrap(viewRot().z + std::atan2(-x, y));
    *much = std::min(1.0, (l - 0.2) / 0.7);
    return true;
}
V lead(const V& p, double dt, bool swims) {  // you, behind the ball that you drive
    const V ahead = forward(b.angle), from{b.pos.x, b.pos.y, p.z};
    double far_ = b.radius + kGap;
    Struck h;
    if (solidRay(from, from + ahead * -(far_ + 0.3), kWorld, &h) && std::fabs(h.normal.z) < 0.7) far_ = std::max(0.2, std::min(far_, dist(from, h.point) - 0.3));  // a wall behind you: closer to the ball
    V at = from + ahead * -far_;
    const double feet = p.z - kFeet, high = std::max(feet, !b.sea && b.hasGround ? b.ground : feet) + climb(b.radius) + 0.25;  // the ball may be up on something already
    if (swims) { if (!b.sea && b.hasGround) at.z = follow(p.z, std::max(p.z, b.ground + kFeet), dt); }  // the ball is out of the water: up you come after it
    else if (solidRay({at.x, at.y, high}, {at.x, at.y, feet - 4}, kWorld, &h) && h.normal.z > 0.5) at.z = follow(p.z, h.point.z + kFeet, dt);
    move(b.me, at);
    ENTITY::SET_ENTITY_HEADING(b.me, float(b.angle));
    b.stood = at;
    b.level = at.z - kFeet;
    return at;
}
V rescue(const V& p, bool swims) {  // under the map there is nothing to land on: back to where you last had ground under you
    Struck h;
    const bool below = ray(p, p + V{0, 0, -300}, kWorld, b.me, &h);
    double top = 0;
    if (below || swims) { if (below && p.z - h.point.z < 2 * kFeet) { b.safe = p; b.hasSafe = true; } return p; }
    if (!b.hasSafe || p.z > b.safe.z - kFeet || water(p, &top)) return p;
    move(b.me, b.safe);
    b.stood = b.safe;
    b.level = b.safe.z - kFeet;
    return b.safe;
}
void film(const V& p, double dt) {  // behind the ball and you, further away the bigger the ball. The right stick turns it, as always
    const double radius = std::max(b.radius, b.reach / 3.0);  // so a building on the ball swings past in front of it
    const bool fresh = !b.cam;
    if (fresh) {
        b.cam = CAM::CREATE_CAMERA(util::joaat("DEFAULT_SCRIPTED_CAMERA"), FALSE);
        if (b.cam <= 0) { b.cam = 0; return; }
        b.camRadius = radius;
        b.camBack = camDistance(radius);
    }
    b.camRadius = ease(b.camRadius, radius, dt);
    V rot = viewRot();
    const V want{(p.x + b.pos.x) / 2, (p.y + b.pos.y) / 2, b.pos.z - b.radius + 1.2 + b.camRadius};
    b.camAt = fresh || dist(b.camAt, want) > 6 + b.radius * 0.2 ? want : want + (b.camAt - want) * std::exp(-12.0 * dt);
    const V at = b.camAt;
    const double back = ease(b.camBack, camDistance(b.camRadius), dt);
    const auto space = [&](double tilt) {  // how far back it can go when it looks down that much more
        Struck h;
        return solidRay(at, at + camLook(camTilt(rot, tilt)) * -(back + 0.3), kWorld, &h) ? std::min(back, std::max(0.5, dist(at, h.point) - 0.3)) : back;
    };
    if (dt > 0 && g_now >= b.tiltAt) {  // a wall behind it: over the wall rather than into your neck
        b.tiltAt = g_now + 0.25;
        b.up = 0;
        for (const double t : {0.0, 0.3, 0.6, 0.9}) if (space(t) > back * 0.7) { b.up = t; break; }
    }
    b.tilt = ease(b.tilt, b.up, dt);
    rot = camTilt(rot, b.tilt);
    const double clear = space(0);
    b.camBack = clear < b.camBack ? ease(b.camBack, clear, dt, 12) : clear;
    V eye = at + camLook(rot) * -b.camBack;
    if (b.sea) eye.z = p.z < b.seaTop - kDived ? std::min(eye.z, b.seaTop - 0.4) : std::max(eye.z, b.seaTop + 0.4);
    CAM::SET_CAM_COORD(b.cam, out(eye), FALSE);
    CAM::SET_CAM_ROT(b.cam, out(game::rotIsDegrees() ? rot * (180 / kPi) : rot), 2, FALSE);
    const V core = corePos();
    const M own = turned(b.rot);
    for (const P& i : b.items) {  // one that has the camera inside isn't shown
        const bool hide = i->piece && inBox(apply(own, eye - core), i->off, i->offRot, i->d, 1.0);
        if (hide != i->unseen) { see(i->e, !hide); i->unseen = hide; }
    }
    if (!fresh) return;
    CAM::SET_CAM_FOV(b.cam, CAM::GET_GAMEPLAY_CAM_FOV());
    CAM::SET_CAM_ACTIVE(b.cam, TRUE);
    CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
}

// ---- the panel ----
void hud() {
    if (ui::hidden()) return;
    const double want = target(b.goal);
    const float x = ui::PX(28.f), w = ui::PX(250.f), top = 0.30f, h = ui::PY(want > 0 ? 172.f : 136.f);
    ui::rect(x - ui::PX(10.f), top, w + ui::PX(20.f), h, 0x0B0B10C0u);
    ui::rect(x - ui::PX(10.f), top, ui::PX(3.f), h, ui::accent());
    float y = top + ui::PY(28.f);
    ui::text(sizeText(b.radius), x, y, 0.034f, 0xF2F6FFFFu, 0);
    if (want > 0 && g_clock) ui::text(clockText(b.goal.left), x + w, y, 0.026f, b.goal.left <= 30 ? 0xFF4D6DFFu : 0xF2F6FFFFu, 2);
    y += ui::PY(34.f);
    ui::text(util::fmt("%d thing%s", b.count, b.count == 1 ? "" : "s"), x, y, 0.0165f, 0xF2F6FFFFu, 0);
    if (want > 0) {
        ui::text(util::fmt("Goal %.0f m", want * 2), x + w, y, 0.0165f, 0x9AA3B8FFu, 2);
        y += ui::PY(24.f);
        ui::rect(x, y - ui::PY(4.f), w, ui::PY(8.f), 0xFFFFFF28u);
        ui::rect(x, y - ui::PY(4.f), w * float(std::clamp(b.radius / want, 0.0, 1.0)), ui::PY(8.f), ui::accent());
    }
    y += ui::PY(28.f);
    const bool pad = ui::usingPad();
    ui::text((pad ? ui::padButtonName(0x1000) : std::string("Shift")) + "  faster", x, y, 0.0165f, 0x9AA3B8FFu, 0);
    y += ui::PY(26.f);
    ui::text("Hold " + (pad ? ui::padButtonName(0x2000) : std::string("Backspace")) + "  stop", x, y, 0.0165f, 0x9AA3B8FFu, 0);
    if (b.stopHeld > 0) ui::rect(x, y + ui::PY(13.f), w * float(std::min(1.0, b.stopHeld / 0.6)), ui::PY(3.f), ui::accent());
}
bool goalTick(double dt) {  // false: time ran out and the round with it
    const int r = goalStep(&b.goal, b.radius, g_clock ? dt : 0);
    if (r < 0 && g_clock) { sounds::play(sounds::kOver); stop("time's up"); return false; }
    if (r <= 0) return true;
    swell();
    sounds::play(sounds::kGoal);
    const double next_ = target(b.goal);
    if (next_ <= 0) util::notify("You made the last goal! Keep rolling as long as you like");
    else if (g_clock) util::notify("You made it! Next: %.0f m in %s", next_ * 2, clockText(b.goal.left).c_str());
    else util::notify("You made it! Next: %.0f m", next_ * 2);
    return true;
}
bool stopButton(double dt) {
    if (ui::isOpen() || ui::textInputActive()) { b.stopHeld = 0; return false; }
    util::Pad p{};
    const bool down = (util::padState(&p) && (p.buttons & 0x2000)) || ui::keyDown(VK_BACK);
    pads::block(VH_BLOCK_PAD_NAV);  // A, B and the d-pad are the ball's
    if (down && b.stopHeld < 0) return false;  // still held from before the round
    b.stopHeld = down ? b.stopHeld + dt : 0;
    return b.stopHeld >= 0.6;
}

// ---- a frame ----
void step(double dt) {
    const Ped me = b.me;
    V p = posOf(me);
    const bool swims = yes(PED::IS_PED_SWIMMING(me)) || yes(PED::IS_PED_SWIMMING_UNDER_WATER(me));
    if (g_now >= b.nextFit) p = rescue(p, swims);
    double heading = 0, much = 0, off = 0;
    bool sprint = false, pushed = stick(&heading, &much, &sprint);
    const bool dives = swims && b.sea && p.z < b.seaTop - kDived;  // you swim down yourself, the ball comes along
    if (dives) pushed = false;
    const bool drive = !dives && (pushed || b.pace > 0.3);
    V want;
    if (drive) {
        if (pushed) b.angle = steer(b.angle, heading, dt, &off);
        b.pace = paced(b.pace, pushed ? much : 0, sprint, b.radius, off, dt);
        want = b.pos + forward(b.angle) * (b.pace * dt);
    } else {
        b.pace = 0;
        b.angle = swing(b.angle, game::heading(me), b.radius, dt);
        want = beside(p, b.angle, b.radius);
    }
    V m{want.x - b.pos.x, want.y - b.pos.y, 0};
    const double feet = p.z - kFeet, walk = flat(p, b.stood) / dt;
    const bool far_ = dist({want.x, want.y, p.z}, b.pos) > 20 + b.radius * 2;  // you were teleported
    b.stood = p;
    b.level = std::max(feet, b.level - 1.5 * dt);  // after a fall the street isn't suddenly something high up that the ball could take
    if (far_) {
        b.hasGround = false;
        b.trail.clear();
        b.backUntil = b.wedgeAt = -1;
        b.pos = {want.x, want.y, feet + b.radius};
        b.vel = {};
    } else {
        V free_ = m;
        double top = 0;
        const bool wet = water({b.pos.x + m.x, b.pos.y + m.y, p.z}, &top);
        const bool lifts = b.lifts || (b.sea && !swims && feet > b.seaTop);  // you climbed out and the ball is still in it: up it comes, whatever quay is in between
        bool through = drive && plow(pushed, heading);
        V o;
        if (drive && !through && backOut(pushed, dt, &o)) { m = free_ = o; through = true; }
        if (!lifts && !through) m = slide(m, walls(m), drive ? 2.5 * dt : 0);
        V way;
        if (drive && pushed && !lifts && !through && (len(m) < 0.8 * len(free_) || g_now < b.outUntil) && around(&way)) {
            const V r = way * (std::max(b.pace, kPace * 0.8) * dt);
            b.roundAt = g_now;
            m = slide(r, walls(r), 2.5 * dt);
            free_ = m;  // no crash
        }
        if (drive && !lifts && !through && g_now - b.roundAt < 0.4) {  // one smooth line round it, no zigzag
            V r = b.vel * dt;
            r.z = 0;
            r = m + (r - m) * std::exp(-7.0 * dt);
            m = slide(r, walls(r), 2.5 * dt);
        }
        V at{b.pos.x + m.x, b.pos.y + m.y, b.pos.z}, over = at + V{0, 0, b.radius * 0.5};
        const V under = at + V{0, 0, -b.radius - 5};
        if (lifts) over.z = std::max(over.z, feet + 1);
        if (b.sea) over.z = std::max(over.z, b.seaTop + climb(b.radius) + 0.05);  // the edge it climbs is over the water
        Struck h;
        bool hit = solidRay(over, under, kWorld | kThings, &h);
        if (!hit && b.gone.empty()) hit = ray(over, under, kWorld, me, &h);
        double ground = hit ? h.point.z : drive && b.hasGround ? b.ground : feet;
        const bool was = b.sea;
        const double wasTop = b.seaTop, deep = swims && p.z < top - kDived ? p.z : top, floats = deep - b.radius;
        b.sea = false;
        if (wet && (!hit || floats > ground)) { b.sea = true; b.seaTop = top; b.seaBed = hit ? h.point.z : under.z; ground = floats; }
        else if (swims && wet) { b.sea = true; b.seaTop = top; b.seaBed = ground; }
        double low = std::max(b.pos.z - b.radius, b.hasGround ? b.ground : -1e9);  // a ball that has just grown is still sunk in: what it stood on counts
        if (was && drive) low = std::max(low, wasTop);
        if (!lifts && !b.sea && ground - low > climb(b.radius)) {
            if (b.thinAt != b.last && !through) { at = b.pos; m = {}; }
            ground = low;
        }
        b.ground = ground;
        b.hasGround = true;
        crash(m - free_, drive ? (sprint ? b.pace : 0) : walk);  // when you drive, only a sprint into something is a crash
        if (drive) b.pace = std::min(b.pace, len(m) / dt + 1);
        b.vel = m * (1 / dt);
        b.walked += len(m);
        b.rot = spin(b.rot, m, b.radius);
        b.pos = {at.x, at.y, follow(b.pos.z, ground + b.radius, dt)};
        b.lifts = lifts && !b.sea && b.pos.z < ground + b.radius - 0.05;
        V back;
        if (drive) p = lead(p, dt, swims);
        else if (pushBack(p, b.pos, b.radius, &back)) {  // on the ground there: at the same height it could be under a street that rises
            if (!swims && solidRay(back + V{0, 0, 2 + dist(back, p) / 2}, back + V{0, 0, -4}, kWorld | kThings, &h)) back.z = std::max(h.point.z + kFeet, back.z);
            move(me, back);
            b.stood = p = back;
        }
    }
    if (!swims && flat(b.crumbs.back(), p) >= 3 && !b.sea) { b.crumbs.push_back(p); if (b.crumbs.size() > 600) b.crumbs.erase(b.crumbs.begin() + 1); }
    inflate(dt);
    move(b.ball, corePos());
    turn(b.ball, toEuler(b.rot));
    if (b.inflates) city::wear(b.ball, float(b.scale - 1));  // the game puts its own back with every move
    film(p, dt);
    scan();
    twinTick();
    lookAfter();
    lookHome();
    cityTick();
    if (g_now >= b.nextFit) { b.nextFit = g_now + 0.1; scanCity(); }
    city::step();
    if (g_now >= b.nextMap && city::mapOk()) {
        b.nextMap = g_now + 1.0;
        city::begin(float(b.pos.x), float(b.pos.y), float(b.radius + 52));
        b.close = city::near_(b.pos, b.radius + 12, b.radius * 0.15, kMapLongest);
    }
}
void play(double now) {
    if (!g_on) return;
    const double passed = now - g_now;
    g_now = now;
    if (loading() || teleport::busy()) return;  // the modes' own watch ends the round
    const Ped me = game::me();
    if (!exists(me)) return;
    if (!(me == b.me)) return stop("you switched");
    if (!alive(me)) return stop("you went down");
    if (b.coming) return rollOut();
    if (yes(PED::IS_PED_IN_ANY_VEHICLE(me, TRUE, FALSE, FALSE))) return stop("you got into a vehicle");
    if (noclip::active() || freecam::active() || spooner::active()) return stop("another camera or Noclip came on");
    if (!exists(b.ball)) return stop("the game took the ball away");
    const double t = MISC::GET_FRAME_TIME();
    if (t <= 0 && ui::isOpen()) return;  // Freeze Time In Menu: the ball and its clock wait too
    const double dt = std::min(t > 0 && t < 0.25 ? t : passed, 0.05);  // the game's own time
    if (!(dt > 0)) return;
    if (stopButton(dt)) return stop("you stopped it");
    b.frame += (std::min(passed * 1000, 250.0) - b.frame) * 0.05;
    b.slow = slowness(b.slow, b.frame, dt);
    b.last = now;
    if (now >= b.nextPolice) { b.nextPolice = now + 1; noPolice(me); }
    const double began = util::now();
    step(dt);
    if (g_on && goalTick(dt)) hud();
    const double ms = (util::now() - began) * 1000;
    b.work += ms;
    b.workMost = std::max(b.workMost, ms);
    ++b.frames;
}
