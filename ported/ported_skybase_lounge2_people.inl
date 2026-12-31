// The skybase: who is in the lounge, and a drink at the bar. Included by ported_skybase_lounge2.inl.
// Each guest does what the game's own people do at such a place (its scenarios, with their glass and their idles). A seat's point is the one the game's files
// give for that very chair (its ytyp); the front of the seat is where you look. Whoever stops, or is pushed off, begins again.
struct Guest {
    Ped p{};
    int which = 0, step = 0, tries = 0, missed = 0;
    double asked = 0, began = 0, next = 0, looked = 0, said = -1e9;
    bool coming = false, hears = false;
} g_guests[kLoungePeople];
const GuestRow& rowOf(const Guest& g) { return kGuestRows[&g - g_guests]; }
bool isNew(const Guest& g) { return &g - g_guests >= kNamed; }  // one of the guests of _cast
constexpr int kNamedOutfit[kNamed] = {-1, 3, 1, -1, -1, -1, 2};  // which outfit of the model, as skybase_faces shows them; -1: any, as the game makes them
int outfitOf(const Guest& g) { const int i = int(&g - g_guests); return i == 0 ? castOutfit(kCastBar, g.which) : isNew(g) ? castOutfit(kCastGuests + i - kNamed, g.which) : kNamedOutfit[i]; }
// For a guest without a name to come, the game must have kNewWant places beyond kPoolKeep. To stay, less is enough: a store's screen takes some only while it is open.
constexpr int kNewWant = 12, kStayFree = 40, kLastFree = 20;  // free places: below kStayFree they go when you don't look, below kLastFree at once
int freeNow() { const ScriptPool s = scriptPool(); return s.size ? s.size - s.used : 9999; }
bool guestRoom(const Guest& g) { return scriptRoom(isNew(g) ? kNewWant : 1); }
const char* modelOf2(const Guest& g) { return g.which < 3 ? rowOf(g).models[g.which] : nullptr; }
bool sitsNow(const Guest& g) { return rowOf(g).sits && rowOf(g).does[std::min(g.step, 2)] != kStandDrink; }
Vector3 atOf(const Guest& g, bool seat) { const GuestRow& r = rowOf(g); const float* q = seat ? r.seat : r.stand; return from(r.place, q[0], q[1], q[2]); }
float yawOf(const Guest& g, bool seat) { const GuestRow& r = rowOf(g); return kPlaces[r.place].yaw + (seat ? r.seat[3] : r.stand[3]); }
void guestsGone() {
    for (Guest& g : g_guests) {
        if (g.asked && !g.p.valid() && modelOf2(g)) game::releaseModel(util::modelKey(modelOf2(g)));
        if (g.p.valid()) gone(g.p);
        const bool coming = g.coming;
        g = Guest{}, g.coming = coming;  // its job ends that
    }
}
bool calStarts(double now);  // _cal: on the sofa with the pad, in the game's own pose for it. False: not (yet)
bool calPlays();
void padAsk();
bool padIn();
void guestDoes(Guest& g, double now) {  // from anywhere: nothing waits
    g.began = now;
    if (&g - g_guests == kCal && calStarts(now)) return;
    const GuestRow& r = rowOf(g);
    const uint32_t what = g.hears && r.music ? r.music : r.does[std::min(g.step, 2)];
    const bool sit = sitsNow(g);
    const Vector3 at = toWorld(atOf(g, sit));
    const float yaw = facing(yawOf(g, sit));
    if (sit) return void(TASK::TASK_START_SCENARIO_AT_POSITION(g.p, what, at, yaw, -1, g.tries & 1, TRUE, 0, -1.f, FALSE));
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g.p, at, FALSE, FALSE, FALSE, -1.0f), ENTITY::SET_ENTITY_HEADING(g.p, yaw);
    if (game::nativeOk(0xEDD6EAB0ADB4ABC9ull)) TASK::TASK_START_SCENARIO_IN_PLACE_HASH(g.p, what, -1, TRUE, 0, yaw, FALSE);
    else TASK::TASK_STAND_STILL(g.p, -1);
}
void nextModel(Guest& g) { if (g.which < 2 && rowOf(g).models[g.which + 1]) ++g.which; g.asked = 0; }  // the last one is asked for again: who has a name is never somebody else
bool guestReady(Guest& g, double now) {  // the model in? Doesn't wait; the next one, or the same again, after 10 s
    const char* name = modelOf2(g);
    if (g.p.valid() || !name) return false;
    const uint64_t key = util::modelKey(name);
    if (!g.asked) g.asked = now;
    if (modelIn(key)) return true;
    if (now - g.asked > 10.0) util::log("skybase: %s: %s did not come in 10 s, time %d; asked again", rowOf(g).who, name, ++g.missed), game::releaseModel(key), nextModel(g);
    return false;
}
void guestMake(Guest& g) {  // worker fiber, the model is in
    const int epoch = g_epoch;
    Ped p;
    const char* name = modelOf2(g);
    if (!name) return;
    const bool ok = standAt(name, atOf(g, false), yawOf(g, false), &p, outfitOf(g));
    if (epoch != g_epoch || !g_on) { if (ok) gone(p); return; }
    if (!ok) { util::log("skybase: %s was not made as %s, time %d; tried again", rowOf(g).who, name, ++g.missed), nextModel(g), g.next = util::now() + 3.0; return; }
    if (rowOf(g).sits) for (const Made& m : g_made) {  // not pushed off by the seat
        const int part = g_plan[size_t(m.piece)].part;
        if (part == part2(kBarStool) || part == lounge(kSofaBlack) || part == lounge(kChairShell) || part == lounge(kChairTufted)) ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(p, m.o, FALSE);
    }
    g.p = p, g.step = g.tries = 0;
    guestDoes(g, util::now());
    util::log("skybase: %s is there (%s)", rowOf(g).who, name);
}
void loungeAsk() { padAsk(); for (Guest& g : g_guests) guestReady(g, util::now()); }  // the models, as early as can be
double g_satAt = 0;  // they sit down in the 0.8 s after it
constexpr double kGuestWait = kFloats ? 9.0 : 5.0, kNewWait = 12.0;  // at most so long for those with a name; no other is begun later than kNewWait
bool pieceDone() { return g_restDone || (g_making.empty() && g_lending.empty() && !open_(2)); }
void loungeIn() {  // worker fiber, behind the black: who has a name first, all of them; then the others, as far as there is room when the pieces are in. Who is late comes in guestTick, unseen
    const double t0 = util::now();
    const auto named = [] { int n = 0; for (int i = 0; i < kNamed; ++i) n += g_guests[i].p.valid(); return n; };
    while (named() < kNamed && util::now() - t0 < kGuestWait && !g_cancel) {
        for (int i = 0; i < kNamed && !g_cancel; ++i) {
            Guest& g = g_guests[i];
            if (g.p.valid() || g.coming || !modelOf2(g) || (i == kCal && !padIn() && util::now() - t0 < 4.0)) continue;
            beat(14.0);
            if (guestReady(g, util::now()) && guestRoom(g)) guestMake(g);
        }
        if (named() < kNamed) beat(14.0), pause(0.05);
    }
    const double t1 = util::now();
    int others = 0;
    while (!g_cancel && !pieceDone() && util::now() - t0 < kNewWait) beat(14.0), pause(0.05);
    for (bool open = true; open && !g_cancel;) {  // round and round: who isn't loaded yet is asked for again, till all are in or the time is up
        open = false;
        for (int i = kNamed; i < kLoungePeople && !g_cancel && util::now() - t0 < kNewWait; ++i) {
            Guest& g = g_guests[i];
            if (g.p.valid() || g.coming || !modelOf2(g) || !guestRoom(g)) continue;  // no room: nothing to wait for
            open = true, beat(14.0);
            if (util::now() >= g.next && guestReady(g, util::now())) guestMake(g), others += g.p.valid();
        }
        if (open) beat(14.0), pause(0.05);
    }
    util::log("skybase: behind the black: %d of %d with a name after %.1f s, %d of %d others after %.1f s", named(), kNamed, t1 - t0, others, kLoungePeople - kNamed, util::now() - t0);
    g_satAt = util::now();
}
bool outOfSight(const Vector3& room) {  // not on the screen, or behind you
    for (const float z : {0.2f, 1.7f}) { float x, y; if (game::worldToScreen(toWorld(v3(room.x, room.y, floorOf(room.z) + z)), &x, &y) && x > -0.06f && x < 1.06f && y > -0.06f && y < 1.06f) return false; }
    return true;
}
void guestTick(double now, const Vector3& you) {
    for (Guest& g : g_guests) {
        if (now < g.next && g.next - now < 4.0) continue;
        g.next = now + 0.5;
        if (!g.p.valid()) {  // who is late still comes. With a name: when you don't look, or from below, where the floor is between. Without: only far off and never on the screen
            const Vector3 at = atOf(g, false);
            if (isNew(g) && (!guestRoom(g) || std::hypot(at.x - you.x, at.y - you.y) < 8.f || !outOfSight(at))) continue;
            if (g.coming || !guestReady(g, now) || jobs::queued() || !guestRoom(g) || (!outOfSight(at) && !(at.z - you.z > 3.f && std::hypot(at.x - you.x, at.y - you.y) > 8.f))) continue;
            g.coming = true;
            Guest* who = &g;
            if (!jobs::post("Guest", [who] { if (g_on && !g_going && !g_leaving && !g_fly.on && !who->p.valid()) guestMake(*who); who->coming = false; })) g.coming = false;
            continue;
        }
        if (!game::exists(g.p)) { g.p = Ped{}, g.asked = 0; continue; }
        if (const int left = isNew(g) ? freeNow() : 9999; isNew(g) && (left < kStayFree || refsRoom() < 4) && (left < kLastFree || outOfSight(toRoom(game::coords(g.p)))) && std::none_of(&g + 1, g_guests + kLoungePeople, [](const Guest& x) { return x.p.valid(); })) {  // it gets tight: the last to come goes first, one at a time
            util::log("skybase: little room left, %d places: %s goes", left, rowOf(g).who);
            gone(g.p), g.p = Ped{}, g.asked = 0, g.next = now + 3.5;
            continue;
        }
        const GuestRow& row = rowOf(g);
        const bool sit = sitsNow(g);
        const Vector3 r = toRoom(game::coords(g.p)), want = atOf(g, sit);
        const bool upset = yes(PED::IS_PED_FLEEING(g.p)) || yes(PED::IS_PED_IN_COMBAT(g.p, Entity{})), off_ = std::hypot(r.x - want.x, r.y - want.y) > (sit ? 1.1f : 0.8f) || std::fabs(r.z - kPlaces[row.place].z - 1.f) > 0.8f;
        const bool plays = &g - g_guests == kCal && calPlays(), idle = now - g.began > 5.0 && !plays && !yes(PED::IS_PED_USING_ANY_SCENARIO(g.p, TRUE)), music = row.music && g.hears != jukeOnNow();
        if (upset || idle || ((off_ || music) && now - g.began > 3.0)) {
            if (idle && ++g.tries > 1 && g.step < 2) util::log("skybase: %s: %08X doesn't take here", row.who, row.does[g.step]), ++g.step, g.tries = 0;
            if (idle && g.tries > 6) g.next = now + 3.5;  // nothing takes: not every half second
            g.hears = jukeOnNow();
            TASK::CLEAR_PED_TASKS_IMMEDIATELY(g.p, FALSE, FALSE), calm(g.p);
            guestDoes(g, now);
        }
        const float away = std::hypot(you.x - r.x, you.y - r.y);
        if (away < 3.2f && now - g.looked > 6.0) clerkLooks(g.p, 2600), g.looked = now;
        if (away < 2.0f && now - g.said > 70.0 && !loungeBusy()) clerkSays(g.p, isNew(g) || &g == g_guests ? kCastHello : kClerkGreets), g.said = now;
    }
}

// ---- a drink ----
// You walk to the stool and sit down the game's own way, on the point its files give for that stool, with a can in your hand; you get up its own way too, and what
// you still hold is the game's from then on: its own buttons drink it or put it down. The drink goes a little to your head while you sit and is gone soon after.
float g_drunkBefore = -1.f, g_tipsy = 0;  // below 0: not known
int g_stool = -1, g_drinkStep = 0, g_drinkWay = 0, g_tookWay = 0;  // the way that took last time comes first the next time
double g_drinkNext = 0, g_upUntil = 0, g_drinkAsked = 0, g_tipsyNext = 0, g_seatedAt = 0, g_standing = 0;
bool g_served = false, g_can = false;  // you may still hold it
Entity g_seatPoint{};
Vector3 stoolSpot(int i, float x, float y, float z) {  // of a stool's own measure, in the room
    const float a = kStools[i][2] * 0.0174533f, c = std::cos(a), s = std::sin(a);
    return from(kAtBar, kStools[i][0] + x * c - y * s, kStools[i][1] + x * s + y * c, z);
}
Vector3 seatOf(int i) { return stoolSpot(i, 0.f, kStoolSeat[0], kStoolSeat[1]); }
int stoolBy(const Vector3& at) {  // the free one you stand by, or -1
    int best = -1;
    float d = 0.85f;
    if (std::fabs(at.z - kPlaces[kAtBar].z - 1.f) > 0.6f) return -1;  // the other floor
    for (int i = 0; i < 4; ++i) { const Vector3 q = stoolSpot(i, 0.f, 0.15f, 1.f); if (const float is = std::hypot(at.x - q.x, at.y - q.y); is < d) d = is, best = i; }
    return best;
}
float drunkNow(const Ped& p) { return game::nativeOk(0xB965429790489BBDull) ? PED::_GET_PED_DRUNKNESS(p) : 0.f; }
bool holdsCan() { return g_can && game::nativeOk(0x0742F4121381B7F0ull) && yes(TASK::IS_PED_RUNNING_TASK_ITEM_INTERACTION(game::me(), TRUE)); }
void dropPointOf(Entity& p) { if (p.valid() && yes(TASK::DOES_SCENARIO_POINT_EXIST(p))) { alignas(16) Entity e = p; TASK::_DELETE_SCENARIO_POINT(reinterpret_cast<Any>(&e)); } p = Entity{}; }
void canAway() {  // before a game, a match, the way back
    if (holdsCan()) TASK::CLEAR_PED_TASKS_IMMEDIATELY(game::me(), FALSE, FALSE);
    g_can = false;
}
bool onSeat() {
    const Vector3 r = toRoom(game::coords(game::me())), q = seatOf(g_stool);
    return std::hypot(r.x - q.x, r.y - q.y) < 0.15f && std::fabs(r.z - q.z) < 0.15f && yes(PED::IS_PED_USING_ANY_SCENARIO(game::me(), TRUE));
}
void drinkTask(int way, double now) {  // 0 the game's scenario point, 1 its scenario at a place: both walk there. 2: put on it
    const Ped me = game::me();
    const Vector3 at = toWorld(seatOf(g_stool));
    const float yaw = facing(kPlaces[kAtBar].yaw + kStools[g_stool][2] + 180.f);
    g_drinkAsked = now, g_drinkNext = now + (way == 2 ? 4.0 : 9.0);
    if (way == 0 && game::nativeOk(0xBE24A75E6B48BA31ull) && game::nativeOk(0xB4957DE3332519CDull)) {
        dropPointOf(g_seatPoint);
        g_seatPoint = TASK::CREATE_SCENARIO_POINT_HASH(Entity{}, kSitBarDrink, at, yaw, 0, 0.f, TRUE);
        if (g_seatPoint.valid()) return void(TASK::TASK_USE_SCENARIO_POINT(me, g_seatPoint, 0, -1, TRUE, FALSE, 0, FALSE, -1.f, FALSE, FALSE));
    }
    if (way == 0) { g_drinkNext = now; return; }
    TASK::TASK_START_SCENARIO_AT_POSITION(me, kSitBarDrink, at, yaw, -1, way == 1, way == 2, 0, -1.f, FALSE);
}
// Such stools offer the game's own "Sit" too, without a drink: two prompts at one stool. Theirs rests while you are here and is back when you leave.
std::vector<Entity> g_ownSeats;
void ownSeats(bool rest) {
    if (rest == !g_ownSeats.empty() || !game::nativeOk(0x068F2E6F0ACC2970ull) || !game::nativeOk(0xFB06C111111B7D6Cull)) return;
    if (!rest) { for (const Entity& e : g_ownSeats) if (yes(TASK::DOES_SCENARIO_POINT_EXIST(e))) TASK::_SET_SCENARIO_POINT_ACTIVE(e, TRUE); g_ownSeats.clear(); return; }
    for (int i = 0; i < 4; ++i) {
        for (int k = 0; k < 12; ++k) {  // its type has three kinds; what the two switches are for the game doesn't say
            static constexpr uint32_t kKinds[3] = {0x6AA8ED08u, 0xCAC616B9u, 0x1A751DE6u};
            const Entity e = TASK::FIND_SCENARIO_OF_TYPE_HASH(toWorld(seatOf(i)), kKinds[k / 4], 0.9f, k & 1, (k >> 1) & 1);
            if (!e.valid() || !yes(TASK::DOES_SCENARIO_POINT_EXIST(e)) || std::find(g_ownSeats.begin(), g_ownSeats.end(), e) != g_ownSeats.end()) continue;
            TASK::_SET_SCENARIO_POINT_ACTIVE(e, FALSE), g_ownSeats.push_back(e);
            util::log("skybase: the own seat of stool %d rests (kind %d, %d)", i, k / 4, k & 3);
        }
    }
    static size_t s_said = 99;
    if (std::exchange(s_said, g_ownSeats.size()) != g_ownSeats.size()) util::log("skybase: the own seats of %d of the 4 stools rest", int(g_ownSeats.size()));
}
void drinkBegin(int stool, double now) {
    canAway();
    g_l2 = {kDrinking, now}, g_stool = stool, g_drinkStep = 0, g_seatedAt = 0, g_standing = 0;
    if (g_tipsy <= 0.f) g_drunkBefore = drunkNow(game::me());
    if (const Guest& b = g_guests[0]; b.p.valid() && game::exists(b.p)) clerkLooks(b.p, 5000), clerkSays(b.p, kCastHello);
    drinkTask(g_drinkWay, now);
}
void drinkTick(double now) {
    const Ped me = game::me();
    if (g_seatedAt > 0) {  // you sit: until you want up, or something takes you off it
        if (!g_served && !g_standing && now - g_seatedAt > 0.8) {  // who walks there sits with empty hands: the same seat and pose once more, begun with the can
            g_served = true, g_drinkNext = now + 3.0;
            if (g_tookWay < 2) TASK::TASK_START_SCENARIO_AT_POSITION(me, kSitBarDrink, toWorld(seatOf(g_stool)), facing(kPlaces[kAtBar].yaw + kStools[g_stool][2] + 180.f), -1, FALSE, TRUE, 0, -1.f, FALSE);
            return;
        }
        if (yes(PED::IS_PED_USING_ANY_SCENARIO(me, TRUE))) g_drinkNext = std::max(g_drinkNext, now + 1.2);
        else if (now > g_drinkNext) loungeEnd();
        return;
    }
    if (!g_standing && onSeat()) {
        g_seatedAt = now, g_can = true, g_served = false;
        g_tookWay = g_drinkWay + g_drinkStep;
        if (g_tookWay < 2) g_drinkWay = g_tookWay;
        util::log("skybase: on the stool after %.1f s, the way %d", now - g_l2.since, g_tookWay);
        return;
    }
    const bool dead = now - g_drinkAsked > 1.5 && !yes(PED::IS_PED_USING_ANY_SCENARIO(me, TRUE)) && game::nativeOk(0x37863328D6A1C331ull) && !yes(TASK::PED_HAS_USE_SCENARIO_TASK(me));
    if (now < g_drinkNext && !dead) return;
    if (g_standing) return loungeEnd();
    if (const Vector3 is = toRoom(game::coords(me)), by = stoolSpot(g_stool, 0.f, 0.15f, 1.f); std::hypot(is.x - by.x, is.y - by.y) > 1.3f || std::fabs(is.z - by.z) > 0.8f) {  // you walked off: it is given up, nobody fetches you back
        util::log("skybase: the bar: you walked away before you sat");
        return loungeEnd();
    }
    const int way = g_drinkWay + ++g_drinkStep;
    const Vector3 r = into(kAtBar, toRoom(game::coords(me)));
    util::log("skybase: the bar: the way %d did not take (%s), you at %.2f, %.2f, %.2f", way - 1, dead ? "no task" : "too long", r.x, r.y, r.z);
    if (way <= 2) return drinkTask(way, now);
    TASK::CLEAR_PED_TASKS_IMMEDIATELY(me, FALSE, FALSE);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me, toWorld(stoolSpot(g_stool, 0.f, 0.75f, 1.02f)), FALSE, FALSE, FALSE, -1.0f);
    TASK::TASK_START_SCENARIO_IN_PLACE_HASH(me, kStandDrink, -1, TRUE, 0, facing(kPlaces[kAtBar].yaw + 180.f), FALSE);
    g_standing = now, g_seatedAt = now, g_drinkNext = now + 4.0;
    util::log("skybase: you could not sit down at the bar: a drink standing");
}
void sober() {  // as you came, at once
    const Ped me = game::me();
    if (std::exchange(g_tipsy, 0.f) > 0.f && game::exists(me) && game::nativeOk(0xA4FB052CBF9330AAull)) PED::_SET_PED_DRUNKNESS(me, FALSE, 0.f);
}
void tipsyTick(double now) {  // up while you drink, down in half a minute after it; nothing of it when you came drunk already
    if (g_drunkBefore < 0.f || g_drunkBefore > 0.001f || !game::nativeOk(0xA4FB052CBF9330AAull)) return;
    if (now < g_tipsyNext && g_tipsyNext - now < 1.0) return;
    g_tipsyNext = now + 0.25;
    const bool drinks = g_l2.busy == kDrinking && g_seatedAt > 0 && now - g_seatedAt > 6.0;
    if (!drinks && g_tipsy <= 0.f) return;
    g_tipsy = std::clamp(g_tipsy + (drinks ? 0.0030f : -0.0030f), 0.f, 0.35f);
    if (g_tipsy <= 0.f) PED::_SET_PED_DRUNKNESS(game::me(), FALSE, 0.f);
    else PED::_SET_PED_DRUNKNESS(game::me(), TRUE, g_tipsy);
}
void drinkEnd() {
    const Ped me = game::me();
    g_stool = -1, g_seatedAt = 0;
    dropPointOf(g_seatPoint);
    if (!game::exists(me)) return;
    if (g_on && !g_going && !g_leaving && !g_fly.on && !g_unloaded) TASK::CLEAR_PED_TASKS(me, TRUE, FALSE), g_upUntil = util::now() + 5.0;
    else TASK::CLEAR_PED_TASKS_IMMEDIATELY(me, FALSE, FALSE), g_upUntil = 0, g_can = false;
}
void standingTick(double now) {  // you get up by the game's own way; if that hangs, at once
    if (g_upUntil <= 0) return;
    const Ped me = game::me();
    const bool still = g_l2.busy == kNothing && game::exists(me) && alive(me) && yes(PED::IS_PED_USING_ANY_SCENARIO(me, TRUE));
    if (still && now < g_upUntil) return;
    g_upUntil = 0;
    if (still) TASK::CLEAR_PED_TASKS_IMMEDIATELY(me, FALSE, FALSE);
}
