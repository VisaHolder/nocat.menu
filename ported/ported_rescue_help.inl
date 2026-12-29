// The medics, the ambulance and the helicopter. Part of ported_rescue.cpp (RealDeath, src/rescue: medic, ambulance, helicopter;
// the errands for the stretcher from its d9d6732).
constexpr uint64_t kMaleMedic = 0x7462BBDCEB2B8C3Bull, kFemaleMedic = 0x8EB4DCF5D5E5A2D4ull;
constexpr uint32_t kInspect = 0x0E726ECFu, kKneel = 0x1A9338C9u;  // what they do beside you
constexpr float kSide = 0.9f;                                     // one on each side of you

// The model's own uniform, asked for again: the game may bring them half dressed.
void dress(const Ped& p) {
    jobs::post("Dressing the medics", [p] {
        if (!game::exists(p) || !looks::supported()) return;
        const uint32_t worn = uint32_t(MISC::_0xC876053467457493(p));
        std::vector<uint32_t> ids;
        if (!worn || !looks::list(p, &ids)) return;
        for (size_t i = 0; i < ids.size(); ++i) if (ids[i] == worn) { looks::wear(p, int(i)); return; }
    });
}

class Medic {
public:
    enum Step { kAway, kComing, kReady, kLeavingCar, kWalking, kTreating, kReturning, kBoarding, kDone, kFailed, kGoing, kThere };
    bool call(uint64_t model, const Vector3& p, float heading, Vehicle ride = {}, int seat = 0) {
        dismiss();
        why.clear();
        home_ = p;
        car_ = ride;
        seat_ = seat;
        if (!(id_ = spawn(false, model, p, heading))) { fail("the game refused this medic"); return false; }
        enter(kComing);
        return true;
    }
    void sitIn(const Vehicle& v, int seat) { car_ = v; seat_ = seat; PED::SET_PED_INTO_VEHICLE(body(), v, seat); }
    void board(int seat) {
        if (!car_.valid() || !body().valid()) return;
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(body(), FALSE, FALSE);
        sitIn(car_, seat);
        enter(kDone);
    }
    void help(const Ped& who, uint32_t scenario, float side) {
        if (step == kFailed || !body().valid()) return;  // died or went on the way here
        patient_ = who;
        care_ = scenario;
        turn_ = side;
        walkTime_ = 8000 + uint64_t(flat(at(body()), at(patient_)) * 600.f);
        moved_ = errand_ = lost = false;
        getOut();
    }
    void goTo(const Vector3& p, float pace) {  // walks there and stays
        if (step == kFailed || !body().valid()) return;
        errand_ = true;
        lost = false;
        goal_ = p;
        pace_ = pace;
        TASK::CLEAR_PED_TASKS(body(), FALSE, FALSE);
        getOut();
    }
    void putAt(const Vector3& p, float heading) {
        if (step == kFailed || !body().valid()) return;
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(body(), FALSE, FALSE);
        place(body(), p, heading);
        ENTITY::PLACE_ENTITY_ON_GROUND_PROPERLY(body(), FALSE);
        lost = false;
        enter(kThere);
    }
    void bringTo(const Ped& who, float way) {  // while the screen is black: beside you, on that side
        if (step == kFailed || step == kTreating || !body().valid()) return;
        const Vector3 p = beside(at(who), way, 0, kSide);
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(body(), FALSE, FALSE);
        place(body(), p, headingTo(p, at(who)));
        ENTITY::PLACE_ENTITY_ON_GROUND_PROPERLY(body(), FALSE);
        patient_ = who;
        if (!care_) care_ = kInspect;
        lost = errand_ = false;
        moved_ = true;
        walkTime_ = 8000;
        enter(kWalking);
    }
    void keepTreating(bool on) { staying_ = on; }
    void sendBack() {
        staying_ = false;
        if (body().valid() && (step == kTreating || step == kGoing || step == kThere)) goBack();
    }
    void update() {
        if (step == kAway || step == kDone || step == kFailed) return;
        const Ped p = body();
        if (!p.valid() || !game::exists(p)) {
            if (step != kComing || !coming(id_)) fail(step == kComing ? "the medic didn't appear" : "the medic disappeared");
            return;
        }
        if (dead(p)) return fail("the medic died");
        const uint64_t passed = g_now - since_;
        switch (step) {
        case kComing:
            if (car_.valid()) sitIn(car_, seat_);
            ENTITY::SET_ENTITY_ALPHA(p, 255, FALSE);
            ENTITY::SET_ENTITY_VISIBLE(p, TRUE);
            ENTITY::SET_ENTITY_INVINCIBLE(p, TRUE);  // a rotor, a car or a stray bullet would end the rescue; they go away with it
            calm(p);
            dress(p);
            return enter(kReady);
        case kLeavingCar:
            if (!seated(p) && passed > 500) return enter(errand_ ? kGoing : kWalking);
            if (passed > 8000) { TASK::CLEAR_PED_TASKS_IMMEDIATELY(p, FALSE, FALSE); enter(errand_ ? kGoing : kWalking); }
            return;
        case kWalking:
            if (g_now >= nextWalk_) {
                nextWalk_ = g_now + 4000;
                const Vector3 c = at(patient_);
                spot_ = beside(c, headingTo(c, at(p)) + turn_, 0, kSide);
                walkTo(p, spot_, 2.f);
            }
            if (flat(at(p), spot_) < 0.6f || (flat(at(p), at(patient_)) < kSide + 0.9f && speed(p) < 0.3f)) {
                const float facing = headingTo(at(p), at(patient_));
                TASK::CLEAR_PED_TASKS(p, FALSE, FALSE);
                ENTITY::SET_ENTITY_HEADING(p, facing);
                TASK::TASK_START_SCENARIO_IN_PLACE_HASH(p, care_, -1, TRUE, 0u, facing, FALSE);
                enter(kTreating);
            } else if (stray(p, at(patient_), passed) && (moved_ || g_now - lostAt_ > 5000)) {  // the screen going black for it didn't come (g_cutAt)
                if (moved_) return goBack();
                say("a medic is put beside you");
                lost = false;
                moved_ = true;  // a fence or a wall between you: once, straight to you
                TASK::CLEAR_PED_TASKS_IMMEDIATELY(p, FALSE, FALSE);
                place(p, beside(at(patient_), headingTo(at(patient_), at(p)) + turn_, 0, kSide), headingTo(at(p), at(patient_)));
                since_ = g_now;
                nextWalk_ = 0;
            }
            return;
        case kTreating:
            if (passed > 6000) { helped = true; if (!staying_) goBack(); }
            return;
        case kGoing: {
            const float left = flat(at(p), goal_);
            if (left < 0.6f || (left < 1.8f && passed > 1000 && speed(p) < 0.3f)) return enter(kThere);
            if (g_now >= nextWalk_) { nextWalk_ = g_now + 4000; walkTo(p, goal_, pace_); }
            stray(p, goal_, 0);
            return;
        }
        case kReturning:
            if (g_now >= nextWalk_) { nextWalk_ = g_now + 6000; walkTo(p, home_, 1.f); }
            if (flat(at(p), home_) < 1.8f || passed > walkTime_) enter(kDone);
            return;
        case kBoarding:
            if (game::exists(car_) && Entity(VEHICLE::GET_PED_IN_VEHICLE_SEAT(car_, seat_)) == p) return enter(kDone);
            if (passed > 14000) { if (game::exists(car_)) PED::SET_PED_INTO_VEHICLE(p, car_, seat_); enter(kDone); }
            return;
        default: return;
        }
    }
    void dismiss() {
        unwant(id_);
        id_ = 0;
        car_ = patient_ = Entity{};
        helped = staying_ = errand_ = lost = noWay = false;
        step = kAway;
    }
    Ped body() const { return entity(id_); }
    bool finished() const { return step == kDone || step == kFailed; }
    Step step = kAway;
    bool helped = false;
    bool lost = false;  // no way to where they should go, or a long one round: whoever sees it lets the screen go black and puts them there
    bool noWay = false;  // known before: the helicopter stands somewhere you can't be reached from
    std::string why;

private:
    void enter(Step s) { step = s; since_ = bestAt_ = g_now; nextWalk_ = 0; best_ = 1e6f; lost = false; }
    bool stray(const Ped& p, const Vector3& to, uint64_t passed) {
        const float left = flat(at(p), to);
        if (left < best_ - 0.5f) { best_ = left; bestAt_ = g_now; }
        bool now = left > best_ + 8 || g_now - bestAt_ > 9000 || passed > walkTime_ || (noWay && !moved_ && left > 5 && g_now - since_ > 4000);
        if (now && !std::exchange(lost, true)) { lostAt_ = g_now; say(util::fmt("a medic gets no closer than %.0f m, now %.0f m away", best_, left)); }
        return lost;
    }
    void fail(const char* reason) { const bool did = helped; dismiss(); helped = did; why = reason; step = kFailed; say(why); }  // treated is treated
    void getOut() {
        if (!car_.valid() || !seated(body())) return enter(errand_ ? kGoing : kWalking);
        TASK::TASK_LEAVE_ANY_VEHICLE(body(), 0, 0);
        enter(kLeavingCar);
    }
    void goBack() {
        const Ped p = body();
        TASK::CLEAR_PED_TASKS(p, FALSE, FALSE);
        if (!car_.valid() || !game::exists(car_)) return enter(kReturning);
        TASK::TASK_ENTER_VEHICLE(p, car_, 10000, seat_, 2.f, 0);
        enter(kBoarding);
    }
    uint32_t id_ = 0, care_ = 0;
    uint64_t since_ = 0, nextWalk_ = 0, walkTime_ = 0, bestAt_ = 0, lostAt_ = 0;
    float best_ = 1e6f;
    Vehicle car_{};
    Ped patient_{};
    int seat_ = 0;
    float turn_ = 0;
    Vector3 home_{}, spot_{}, goal_{};
    float pace_ = 1;
    bool moved_ = false, staying_ = false, errand_ = false;
};
struct Crew { Vehicle car{}; Medic* pusher = nullptr; Medic* helper = nullptr; bool fromBehind = false; };  // for the stretcher

class Ambulance {
public:
    enum Step { kAway, kComing, kBoarding, kDriving, kHelping, kLeaving, kGone, kFailed };
    bool call(const Ped& who) {
        dismiss();
        patient_ = who;
        const Vector3 p = at(patient_);
        const Road stop = nearestRoad(p);
        Road r;
        const struct { float away, height; } kTries[] = {{100, 12}, {100, 60}, {200, 60}, {400, 60}};
        for (const auto& t : kTries) if (!r.ok) r = hiddenRoad(p, t.away, t.height);
        if (!r.ok) { fail("there's no road for the ambulance to start from"); return false; }
        target_ = stop.ok && std::fabs(stop.p.z - p.z) < 12.f ? stop.p : p;
        called_ = g_now;
        stopping_ = asked_ = crewed_ = carrying_ = false;
        if (!(id_ = spawn(true, util::modelKey("ambulance"), game::vec(r.p.x, r.p.y, r.p.z + 0.5f), r.heading))) { fail("the game refused the ambulance"); return false; }
        say(util::fmt("ambulance called, %.0f m away, stops %.0f m from you", flat(r.p, p), flat(target_, p)));
        enter(kComing);
        return true;
    }
    void update() {
        if (step == kAway || step == kGone || step == kFailed) return;
        const Vehicle v = car();
        if (!v.valid() || !game::exists(v)) {
            if (step != kComing || !coming(id_)) fail(step == kComing ? "the ambulance didn't appear" : "the ambulance disappeared");
            return;
        }
        if (step != kComing) { driver_.update(); medic_.update(); }
        if (dead(v)) return fail("the ambulance is wrecked");
        if (step != kComing && driver_.step == Medic::kFailed) return fail("the driver is gone");
        switch (step) {
        case kComing: return crew();
        case kBoarding:
            if (medic_.step == Medic::kFailed) return fail("the medic is gone");
            if (driver_.step == Medic::kReady && medic_.step == Medic::kReady) setOff();
            return;
        case kDriving: return drive();
        case kHelping:
            if (medic_.finished() && driver_.finished()) leave();
            return;
        case kLeaving: {
            const float away = flat(at(v), at(game::me()));
            if (away > 200 || (away > 60 && !inView(v)) || g_now - since_ > 90000) { dismiss(); step = kGone; }
            return;
        }
        default: return;
        }
    }
    bool takingLong() const { return step == kDriving && !stopping_ && left() > 45 && (left() > startedAt_ + 50 || g_now - called_ > 40000); }
    void callOff() { if (step == kDriving) leave(); }
    bool takeAlong(const Ped& you, int seat) {
        const Vehicle v = car();
        if ((step != kHelping && step != kLeaving) || !v.valid() || !game::exists(v)) return false;
        if (seat < 1 || seat > seats(v) - 2) return false;
        driver_.board(-1);
        medic_.board(0);
        PED::SET_PED_INTO_VEHICLE(you, v, seat);
        carrying_ = true;
        leave();
        return true;
    }
    void dismiss() {
        mark_.hide();
        if (car().valid() && game::exists(car())) siren(false);
        medic_.dismiss();
        driver_.dismiss();
        unwant(id_);
        id_ = 0;
        crewed_ = carrying_ = false;
        step = kAway;
    }
    bool here() const { return step == kHelping; }
    bool treated() const { return driver_.helped || medic_.helped; }
    Crew crewNow() { return {car(), &driver_, &medic_, true}; }
    bool over() const { return step == kLeaving || step == kGone || step == kFailed; }
    Vehicle car() const { return entity(id_); }
    Step step = kAway;

private:
    void enter(Step s) { step = s; since_ = g_now; nextLook_ = nextLine_ = 0; }
    void fail(const char* why) { dismiss(); step = kFailed; say(why); }
    void crew() {
        if (std::exchange(crewed_, true)) return;
        const Vehicle v = car();
        const Vector3 p = at(v);
        const float h = game::heading(v);
        vh::invoke<void>(0x6641A3E95C5A9BCFull, v, 0x7F996E99u);  // its paint
        if (driver_.call(kMaleMedic, beside(p, h, -2.5f, 1), h) && medic_.call(kFemaleMedic, beside(p, h, 2.5f, 1), h)) return enter(kBoarding);
        fail("no crew for the ambulance");
    }
    void setOff() {
        const Vehicle v = car();
        driver_.sitIn(v, -1);
        medic_.sitIn(v, 0);
        VEHICLE::SET_VEHICLE_ENGINE_ON(v, TRUE, TRUE, FALSE);
        siren(true);
        PED::SET_DRIVER_ABILITY(driver_.body(), 1.f);
        PED::SET_DRIVER_AGGRESSIVENESS(driver_.body(), 0.5f);
        head();
        enter(kDriving);
        closest_ = startedAt_ = left();
        closerSince_ = g_now;
    }
    void head() {
        TASK::TASK_VEHICLE_DRIVE_TO_COORD(driver_.body(), car(), target_, left() < 45 ? 9.f : 26.f, 1, 0u, kRush, 11.f, -1.f);
        TASK::SET_DRIVE_TASK_DRIVING_STYLE(driver_.body(), Hash(kRush));
    }
    void siren(bool on) { VEHICLE::_0x1B9107B9A2DDFF65(car(), on ? TRUE : FALSE); }
    float left() const { const Vector3 p = at(car()); return std::min(flat(p, target_), flat(p, at(patient_))); }
    void stopHere() { stopping_ = true; VEHICLE::BRING_VEHICLE_TO_HALT(car(), 10.f, 3, FALSE, FALSE); }
    void drive() {
        const Vehicle v = car();
        const float away = left(), fast = speed(v);
        mark_.show(at(v));
        if (g_now >= nextLine_) { nextLine_ = g_now + 5000; say(util::fmt("ambulance %.0f m to go at %.0f km/h, siren %d", away, fast * 3.6f, yes(VEHICLE::IS_VEHICLE_SIREN_ON(v)))); }
        if (away < 22 && !stopping_) stopHere();
        if (stopping_ && fast < 2) {
            say(util::fmt("ambulance here after %.1f s", double(g_now - called_) / 1000.0));
            VEHICLE::SET_VEHICLE_HAS_MUTED_SIRENS(v, TRUE);
            medic_.help(patient_, kInspect, kSide);
            driver_.help(patient_, kKneel, -kSide);
            return enter(kHelping);
        }
        if (g_now - called_ > 90000) return fail("the ambulance didn't get to you");
        if (g_now >= nextLook_) {
            nextLook_ = g_now + 1000;
            if (!yes(VEHICLE::IS_VEHICLE_SIREN_ON(v))) siren(true);
            if (away < 45) TASK::SET_DRIVE_TASK_CRUISE_SPEED(driver_.body(), 9.f);
        }
        if (away < closest_ - 5) { closest_ = away; closerSince_ = g_now; }
        else if (g_now - closerSince_ > 5000) { again(away); closest_ = left(); closerSince_ = g_now; }
    }
    void again(float away) {  // no closer for 5 s: the medics walk, or it's put on a road nearer to you while you don't look
        const Vehicle v = car();
        const Vector3 p = at(patient_);
        Road r;
        if (away >= 65 && !inView(v)) r = hiddenRoad(p, 50, 60, true);
        if (r.ok && flat(r.p, p) > away - 15) r.ok = false;
        if (away < 65 || (!r.ok && asked_ && away < 200)) { say(util::fmt("ambulance no closer at %.0f m, the medics walk", away)); return stopHere(); }
        asked_ = true;
        if (r.ok) place(v, game::vec(r.p.x, r.p.y, r.p.z + 0.5f), r.heading);
        say(util::fmt("ambulance no closer at %.0f m, %s", away, r.ok ? "put on a nearer road" : "asked again"));
        head();
    }
    void leave() {
        const Vehicle v = car();
        siren(carrying_);
        if (carrying_) VEHICLE::SET_VEHICLE_HAS_MUTED_SIRENS(v, FALSE);
        mark_.hide();
        TASK::TASK_VEHICLE_DRIVE_WANDER(driver_.body(), v, carrying_ ? 20.f : 14.f, Hash(carrying_ ? kRush : 786603), TRUE);
        say(carrying_ ? "the ambulance drives off with you" : "the ambulance drives off");
        enter(kLeaving);
    }
    static constexpr int kRush = 786468 | 0x200;  // around the traffic, on the other side of the road too
    uint32_t id_ = 0;
    Medic driver_, medic_;
    Mark mark_;
    Ped patient_{};
    Vector3 target_{};
    uint64_t since_ = 0, nextLook_ = 0, nextLine_ = 0, called_ = 0, closerSince_ = 0;
    float closest_ = 0, startedAt_ = 0;
    bool stopping_ = false, asked_ = false, crewed_ = false, carrying_ = false;
};

class Helicopter {
public:
    enum Step { kAway, kLooking, kComing, kBoarding, kFlying, kHelping, kLeaving, kGone, kFailed };
    bool call(const Ped& who) {  // it looks for a place first, over some frames
        dismiss();
        flew = false;
        patient_ = who;
        called_ = g_now;
        search_.start(at(patient_));
        enter(kLooking);
        return true;
    }
    bool looking() const { return step == kLooking; }
    bool coming_() const { return step >= kComing && step <= kFlying; }
    void update() {
        if (step == kAway || step == kGone || step == kFailed) return;
        if (step == kLooking) return look();
        const Vehicle v = car();
        if (!v.valid() || !game::exists(v)) {
            if (step != kComing || !coming(id_)) fail(step == kComing ? "the helicopter didn't appear" : "the helicopter disappeared");
            return;
        }
        if (step != kComing) { pilot_.update(); medic_.update(); helper_.update(); }
        if (dead(v)) return fail("the helicopter is wrecked");
        if (step != kComing && pilot_.step == Medic::kFailed) return fail("the pilot is gone");
        switch (step) {
        case kComing:
            if (std::exchange(held_, true)) return crew();
            ENTITY::FREEZE_ENTITY_POSITION(v, TRUE);  // it hangs there until the crew sits in it
            ENTITY::SET_ENTITY_INVINCIBLE(v, TRUE);    // ours from the start to the end: no shot and no lamp post ends the rescue
            place(v, start_, headingTo(start_, spot_));
            return;
        case kBoarding:
            if (medic_.step == Medic::kFailed || helper_.step == Medic::kFailed) return fail("a medic is gone");
            if (pilot_.step == Medic::kReady && medic_.step == Medic::kReady && helper_.step == Medic::kReady) setOff();
            return;
        case kFlying: return approach();
        case kHelping:
            if (g_now >= nextLine_) {
                nextLine_ = g_now + 5000;
                const Vector3 p = at(patient_);
                say(util::fmt("helicopter stands %.1f m from where it landed; medics %.0f and %.0f m from you", dist(at(v), down_), medic_.body().valid() ? flat(at(medic_.body()), p) : -1.f, helper_.body().valid() ? flat(at(helper_.body()), p) : -1.f));
            }
            if (medic_.finished() && helper_.finished()) leave(false);
            return;
        case kLeaving: {
            const float away = flat(at(v), at(game::me()));
            if (away > 900 || (away > 150 && !inView(v)) || g_now - since_ > 90000) { dismiss(); step = kGone; }
            return;
        }
        default: return;
        }
    }
    bool takeAlong(const Ped& you, int seat) {
        const Vehicle v = car();
        if ((step != kHelping && step != kLeaving) || !v.valid() || !game::exists(v)) return false;
        const int first = firstSeat();
        if (first == 0 || seat < 1 || seat > seats(v) - 2) return false;
        medic_.board(seat == first ? 0 : first);
        helper_.board(seat == first + 1 ? 0 : first + 1);
        PED::SET_PED_INTO_VEHICLE(you, v, seat);
        leave(true);
        return true;
    }
    void dismiss() {
        mark_.hide();
        helper_.dismiss();
        medic_.dismiss();
        pilot_.dismiss();
        unwant(id_);
        id_ = 0;
        held_ = false;
        step = kAway;
    }
    bool here() const { return step == kHelping; }
    bool treated() const { return medic_.helped || helper_.helped; }
    Crew crewNow() { return {car(), &helper_, &medic_, false}; }
    bool over() const { return step == kLeaving || step == kGone || step == kFailed; }
    Vehicle car() const { return entity(id_); }
    Step step = kAway;
    bool flew = false;

private:
    void enter(Step s) { step = s; since_ = g_now; nextLine_ = 0; }
    void fail(const char* why) { dismiss(); step = kFailed; say(why); }
    void look() {
        search_.tick();
        if (search_.running) return;
        if (!search_.found) return fail(("nowhere to land: " + search_.told()).c_str());
        const Vector3 p = at(patient_);
        spot_ = search_.place;
        start_ = hiddenSky(spot_, 300, 60);
        if (!(id_ = spawn(true, util::modelKey("swift"), start_, headingTo(start_, spot_)))) return fail("the game refused the helicopter");
        say(util::fmt("helicopter called, %.0f m away, lands %.0f m from you and %.0f m higher, %s: %s", flat(start_, p), flat(spot_, p), spot_.z - p.z, search_.way ? "a clear way to you" : "no way to you", search_.told().c_str()));
        enter(kComing);
    }
    int firstSeat() const { return seats(car()) > 3 ? 1 : 0; }
    void crew() {
        const Vehicle v = car();
        const float h = headingTo(start_, spot_);
        vh::invoke<void>(0x6641A3E95C5A9BCFull, v, 0x158960E7u);  // the hospital's colors
        const int first = firstSeat();
        if (pilot_.call(kMaleMedic, beside(start_, h, -4, 2), h, v, -1) && medic_.call(kMaleMedic, beside(start_, h, -4, -2), h, v, first) &&
            helper_.call(kFemaleMedic, beside(start_, h, 4, -2), h, v, first + 1)) return enter(kBoarding);
        fail("no crew for the helicopter");
    }
    void setOff() {
        const Vehicle v = car();
        say(util::fmt("helicopter takes off after %.1f s", double(g_now - called_) / 1000.0));
        ENTITY::FREEZE_ENTITY_POSITION(v, FALSE);
        VEHICLE::SET_VEHICLE_ENGINE_ON(v, TRUE, TRUE, FALSE);
        VEHICLE::_0xEF04CB3267A60B06(v);  // rotor at full speed
        VEHICLE::SET_VEHICLE_FORWARD_SPEED(v, 15.f, FALSE);
        PED::SET_DRIVER_ABILITY(pilot_.body(), 1.f);
        flew = true;
        lowering_ = false;
        landedAt_ = 0;
        fly(spot_, 18, 30.f);
        enter(kFlying);
        closest_ = stillAt_ = 10000;
        closerSince_ = stillSince_ = g_now;
    }
    void fly(const Vector3& to, int mission, float fast) {  // 4 there, 18 land there
        TASK::TASK_HELI_MISSION(pilot_.body(), car(), Entity{}, Entity{}, to, mission, fast, 4.f, -1.f, 30, -1.f, 0, Vector3{}, Vector3{});
    }
    void approach() {
        const Vehicle v = car();
        const Vector3 p = at(v);
        const float away = flat(p, spot_), up = ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(v, FALSE);
        mark_.show(p);
        if (landedAt_) {  // down: the engine is off, and it stands fast before anyone gets out
            const uint64_t passed = g_now - landedAt_;
            if (passed < 1200 || (passed < 4000 && speed(v) > 0.3f)) return;
            ENTITY::FREEZE_ENTITY_POSITION(v, TRUE);
            down_ = p;
            medic_.noWay = helper_.noWay = !search_.way;
            medic_.help(patient_, kInspect, kSide);
            helper_.help(patient_, kKneel, -kSide);
            return enter(kHelping);
        }
        if (g_now >= nextLine_) { nextLine_ = g_now + 5000; say(util::fmt("helicopter %.0f m to go, %.1f m up at %.0f km/h", away, up, speed(v) * 3.6f)); }
        if (std::fabs(up - stillAt_) > 0.15f) { stillAt_ = up; stillSince_ = g_now; }
        // brought down onto a hedge, a car or a wall it stays some metres up and rocks a little: that's as good as landed, the medics get out there
        const bool rests = lowering_ && away < 25 && up < 7.f && g_now - closerSince_ > 6000;
        if ((up < 3.5f && away < 150 && g_now - stillSince_ > 1200) || rests) {
            say(util::fmt("helicopter landed after %.1f s, %.0f m from you", double(g_now - called_) / 1000.0, flat(p, at(patient_))));
            TASK::CLEAR_PED_TASKS(pilot_.body(), FALSE, FALSE);  // else the pilot goes on flying
            VEHICLE::SET_VEHICLE_ENGINE_ON(v, FALSE, FALSE, TRUE);
            landedAt_ = g_now;
            return;
        }
        if (g_now - called_ > 90000) return fail("the helicopter didn't get to you");
        if (lowering_) {
            const auto drift = [&](float d) { return up > 3.5f ? std::clamp(d / 2, -3.f, 3.f) : 0.f; };
            return ENTITY::SET_ENTITY_VELOCITY(v, game::vec(drift(spot_.x - p.x), drift(spot_.y - p.y), -std::clamp(up * 0.4f, 1.f, 5.f)));
        }
        const float left = away + up;
        if (left < closest_ - 3) { closest_ = left; closerSince_ = g_now; }
        else if (g_now - closerSince_ > 10000) {
            lowering_ = away < 25;
            say(util::fmt("helicopter no closer at %.0f m and %.0f m up, %s", away, up, lowering_ ? "brought down" : "asked again"));
            if (!lowering_) fly(spot_, 18, 30.f);
            closest_ = left;
            closerSince_ = g_now;
        }
    }
    void leave(bool dark) {  // dark: you're in it and the screen is black, so the rotor turns at once
        const Vehicle v = car();
        mark_.hide();
        if (pilot_.body().valid() && !seated(pilot_.body())) PED::SET_PED_INTO_VEHICLE(pilot_.body(), v, -1);
        ENTITY::FREEZE_ENTITY_POSITION(v, FALSE);
        VEHICLE::SET_VEHICLE_ENGINE_ON(v, TRUE, dark ? TRUE : FALSE, FALSE);
        if (dark) VEHICLE::_0xEF04CB3267A60B06(v);
        fly(beside(spot_, headingTo(spot_, start_), 0, 1500, 120), 4, 40.f);
        say("the helicopter flies off");
        enter(kLeaving);
    }
    uint32_t id_ = 0;
    Medic pilot_, medic_, helper_;
    Mark mark_;
    Ped patient_{};
    LandingSearch search_;
    Vector3 start_{}, spot_{}, down_{};
    uint64_t since_ = 0, nextLine_ = 0, called_ = 0, closerSince_ = 0, stillSince_ = 0, landedAt_ = 0;
    float closest_ = 0, stillAt_ = 0;
    bool held_ = false, lowering_ = false;
};
