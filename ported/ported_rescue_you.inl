// What happens to you: lying there, being left alone, the ride, the hospital. Part of ported_rescue.cpp (RealDeath, src/rescue and src/world:
// down, truce, ride, admission, fade, eyes, hospitals; the list of controls: src/input/buttons.cpp).

// ---- what our own switches hold: given back exactly as they are now ----
void safe(const Ped& p, bool on) {
    if (!p.valid() || !game::exists(p)) return;
    if (on) return ENTITY::SET_ENTITY_INVINCIBLE(p, TRUE);
    if (p == game::me() && (::player::state().god || noclip::active())) return;  // God Mode and Noclip keep their own
    ENTITY::SET_ENTITY_INVINCIBLE(p, FALSE);
}
void ragdollBack(const Ped& p) { PED::SET_PED_CAN_RAGDOLL(p, ::player::state().noRagdoll ? FALSE : TRUE); }
void setHealth(const Ped& p, int percent) {
    const int most = std::max(1, int(PED::GET_PED_MAX_HEALTH(p)));
    ENTITY::SET_ENTITY_HEALTH(p, std::max(1, most * std::clamp(percent, 1, 100) / 100), Entity{}, FALSE, FALSE);
}
bool* wantedLock() {  // Lock Wanted Level: with it on, the stars are yours to keep
    for (int m = 0; m < ui::menuCount(); ++m) for (ui::Item& i : ui::get(m).items) if (i.label == "Lock Wanted Level" && i.b) return i.b;
    return nullptr;
}
void blockControls() {  // the menu still reads everything
    pads::keepCameraPad(false);
    static const char* const k[] = {"INPUT_MOVE_LR", "INPUT_MOVE_UD", "INPUT_ENTER", "INPUT_ATTACK", "INPUT_AIM", "INPUT_LOOK_BEHIND", "INPUT_NEXT_CAMERA", "INPUT_SPECIAL_ABILITY", "INPUT_OPEN_WHEEL_MENU",
                                    "INPUT_SELECT_WEAPON", "INPUT_VEH_EXIT", "INPUT_VEH_ACCELERATE", "INPUT_VEH_BRAKE", "INPUT_VEH_MOVE_LR", "INPUT_VEH_MOVE_UD", "INPUT_VEH_HORN", "INPUT_VEH_ATTACK", "INPUT_VEH_AIM",
                                    "INPUT_VEH_SELECT_NEXT_WEAPON", "INPUT_VEH_SELECT_PREV_WEAPON", "INPUT_VEH_HANDBRAKE", "INPUT_VEH_CIN_CAM", "INPUT_VEH_RADIO_WHEEL", "INPUT_RADIO_WHEEL", "INPUT_PHONE",
                                    "INPUT_HUD_SPECIAL", "INPUT_DETONATE", "INPUT_CONTEXT", "INPUT_JUMP", "INPUT_DUCK"};
    for (const char* c : k) for (const int group : {0, 2}) PAD::DISABLE_CONTROL_ACTION(group, util::joaat(c), TRUE);
}

// ---- the black screen ----
struct Fade {
    static constexpr uint32_t kOurs = 0x5D3A7710u;
    bool wanted = false;
    void out(int ms) { if (!std::exchange(wanted, true)) CAM::_0xF9D89F596FC8A650(int(kOurs), ms, 0, 0, 0, FALSE, 0, 0); }
    void in(int ms) { if (std::exchange(wanted, false)) CAM::_0x4CEEDCC24AA10604(int(kOurs), ms, 0); }
    static bool black() { return yes(CAM::IS_SCREEN_FADED_OUT()); }
} g_fade;

// ---- lying there ----
constexpr uint32_t kPassedOut = 0x25ABA0AFu;  // the game's own "passed out on the ground"
class Down {
public:
    void start(const Ped& p) {
        ped_ = p;
        since_ = next_ = limp_ = g_now;
        rising_ = 0;
        scene_ = ::player::state().noRagdoll;
        safe(p, true);
        if (!scene_) PED::SET_PED_CAN_RAGDOLL(p, TRUE);
        update();
    }
    void update() {
        if (!ped_.valid()) return;
        if (rising_) { if (g_now >= rising_) letGo(); return; }
        if (g_now < next_) return;
        next_ = g_now + 300;
        safe(ped_, true);
        if (scene_) {  // No Ragdoll is on, or something else keeps you on your feet
            if (!yes(PED::IS_PED_USING_ANY_SCENARIO(ped_, TRUE)) && g_now >= again_) { again_ = g_now + 4000; TASK::TASK_START_SCENARIO_IN_PLACE_HASH(ped_, kPassedOut, -1, TRUE, 0u, game::heading(ped_), FALSE); }
            return;
        }
        if (yes(PED::IS_PED_RAGDOLL(ped_))) limp_ = g_now;
        else if (g_now - limp_ > 3000) { scene_ = true; again_ = 0; return; }
        alignas(16) uint32_t ask[32] = {0x4349E22Bu, 700, 900};  // relax; short ones, again and again, so getting up never waits
        vh::invoke<BOOL>(0x54B629567F80CD9Aull, ped_, ask);
    }
    void getUp(int percent) {
        if (!on()) return;
        if (scene_) TASK::CLEAR_PED_TASKS(ped_, FALSE, FALSE);
        else PED::SET_PED_CAN_RAGDOLL(ped_, FALSE);
        setHealth(ped_, percent);
        rising_ = g_now + 1500;
    }
    void letGo(bool keepSafe = false) {
        if (ped_.valid() && game::exists(ped_)) {
            if (scene_ && !rising_) TASK::CLEAR_PED_TASKS(ped_, FALSE, FALSE);
            ragdollBack(ped_);
            if (!keepSafe) safe(ped_, false);
        }
        ped_ = Ped{};
        rising_ = 0;
    }
    bool on() const { return ped_.valid() && !rising_; }
    bool busy() const { return ped_.valid(); }

private:
    Ped ped_{};
    uint64_t since_ = 0, next_ = 0, limp_ = 0, again_ = 0, rising_ = 0;
    bool scene_ = false;
} g_down;

// ---- nobody bothers you ----
class Truce {
public:
    void start(const Ped& p) { ped_ = p; next_ = nextStars_ = until = 0; update(); }
    void update() {
        if (!on()) return;
        if (until && g_now >= until) return end();
        if (g_now < next_) return;
        next_ = g_now + 1000;
        PLAYER::SET_POLICE_IGNORE_PLAYER(ped_, TRUE);
        PLAYER::SET_EVERYONE_IGNORE_PLAYER(ped_, TRUE);
        static bool* s_lock = wantedLock();
        if (!(s_lock && *s_lock) && g_now >= nextStars_ && PLAYER::GET_PLAYER_WANTED_LEVEL(ped_) > 0) { nextStars_ = g_now + 8000; ::player::nocatClearStars(); }
        for (const Ped& p : game::nearbyPeds(80.f, 64)) {
            if (p == ped_ || dead(p) || !game::streetEntity(p) || game::spawnedByKerosene(p) || !yes(PED::IS_PED_IN_COMBAT(p, ped_))) continue;  // not a story's cast, not your bodyguards
            TASK::CLEAR_PED_TASKS(p, FALSE, FALSE);
            if (!seated(p)) TASK::TASK_WANDER_STANDARD(p, 40000.f, 0);
        }
    }
    void end() {
        if (!on()) return;
        if (game::exists(ped_)) {
            const bool you = ped_ == game::me();
            PLAYER::SET_POLICE_IGNORE_PLAYER(ped_, you && ::player::state().policeIgnore ? TRUE : FALSE);
            PLAYER::SET_EVERYONE_IGNORE_PLAYER(ped_, you && ::player::state().everyoneIgnore ? TRUE : FALSE);
        }
        ped_ = Ped{};
        until = 0;
    }
    bool on() const { return ped_.valid(); }
    uint64_t until = 0;  // 0: until it's ended

private:
    Ped ped_{};
    uint64_t next_ = 0, nextStars_ = 0;
} g_truce;

// ---- first person in the back: the game's own view, else a camera at your head ----
class Eyes {
public:
    void open(const Ped& p) { close(); ped_ = p; had_ = first(); held_ = 0; open_ = true; update(); }
    bool ready() const { return held_ >= 5; }
    void own() {
        close();
        const Vector3 where = at(ped_);
        cam_ = CAM::CREATE_CAMERA_WITH_PARAMS(0x019286A9u, where, look(), 65.f, TRUE, 2);
        if (cam_ < 0 || !yes(CAM::DOES_CAM_EXIST(cam_))) { cam_ = -1; say("no camera for the ride"); return; }
        CAM::ATTACH_CAM_TO_ENTITY(cam_, ped_, head(), TRUE);
        CAM::SET_CAM_NEAR_CLIP(cam_, 0.12f);
        CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
    }
    void update() {
        if (open_) {
            if (first()) { ++held_; return; }
            held_ = 0;
            _UNNAMED::_0xF800DCFF50A3EC2B(TRUE);
        } else if (cam_ >= 0) CAM::SET_CAM_ROT(cam_, look(), 2, FALSE);
    }
    void close() {
        if (std::exchange(open_, false) && !had_) _UNNAMED::_0xF800DCFF50A3EC2B(FALSE);
        if (const int old = std::exchange(cam_, -1); old >= 0) {
            CAM::SET_CAM_ACTIVE(old, FALSE);
            CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
            CAM::DESTROY_CAM(old, FALSE);
        }
    }
    bool any() const { return open_ || cam_ >= 0; }

private:
    static bool first() { return yes(CAM::_0x6BA55EF6A2A154F5()); }
    static Vector3 look() { const Vector3 r = CAM::GET_GAMEPLAY_CAM_ROT(2); return game::vec(std::clamp(r.x, -1.48f, 1.48f), 0, r.z); }
    Vector3 head() const {
        const Vector3 p = at(ped_), b = PED::GET_PED_BONE_COORDS(ped_, 31086, Vector3{});
        if (const float away = dist(b, p); !(away >= 0.2f && away <= 2.f)) return game::vec(0, 0.12f, 0.62f);
        const float h = game::heading(ped_), s = std::sin(h), c = std::cos(h), x = b.x - p.x, y = b.y - p.y;
        return game::vec(c * x + s * y, c * y - s * x + 0.12f, b.z - p.z + 0.06f);
    }
    Ped ped_{};
    int cam_ = -1, held_ = 0;
    bool open_ = false, had_ = false;
} g_eyes;

// ---- the ride ----
class Ride {
public:
    enum Step { kAway, kDarkening, kBoarding, kSeated, kInside, kLeaving, kOver };
    void start(const Ped& p, std::function<bool(const Ped&, int)> takeAlong) {
        ped_ = p;
        take_ = std::move(takeAlong);
        looking_ = false;
        hurry = false;
        g_fade.out(250);
        enter(kDarkening);
    }
    void update() {
        if (step == kAway || step == kOver) return;
        const uint64_t passed = g_now - since_;
        blockControls();
        g_eyes.update();
        switch (step) {
        case kDarkening:
            if (!Fade::black() && passed < 1500) return;
            g_down.letGo(true);
            safe(ped_, true);
            TASK::CLEAR_PED_TASKS_IMMEDIATELY(ped_, FALSE, FALSE);
            return enter(kBoarding);
        case kBoarding:
            if (passed < 200) return;
            if (take_(ped_, 1)) return enter(kSeated);
            say("no seat for you in the back");
            return enter(kOver);
        case kSeated:
            if (passed < 500) return;
            if (!seated(ped_)) { say("you didn't get into the seat"); return enter(kOver); }
            if (!std::exchange(looking_, true)) return g_eyes.open(ped_);
            if (!g_eyes.ready()) {
                if (passed < 1200) return;
                g_eyes.own();
            }
            g_fade.in(500);
            return enter(kInside);
        case kInside:
            if (passed < 10000 && !hurry && seated(ped_)) return;
            say(util::fmt("the ride is over after %.1f s", double(passed) / 1000.0));
            g_fade.out(800);
            return enter(kLeaving);
        case kLeaving:
            if (!Fade::black() && passed < 1500) return;
            g_eyes.close();
            return enter(kOver);
        default: return;
        }
    }
    void finish() { g_eyes.close(); step = kAway; take_ = nullptr; }  // the hospital goes on in the dark
    void stop() {
        g_eyes.close();
        if (step != kAway && step != kDarkening && game::exists(ped_) && seated(ped_)) {
            TASK::CLEAR_PED_TASKS_IMMEDIATELY(ped_, FALSE, FALSE);
            const Vector3 p = at(ped_);  // moved off the seat too: cleared tasks alone leave you sitting there
            place(ped_, beside(p, game::heading(ped_), 0, 3.f), game::heading(ped_));
        }
        step = kAway;
        take_ = nullptr;
    }
    Step step = kAway;
    bool hurry = false;

private:
    void enter(Step s) { step = s; since_ = g_now; }
    std::function<bool(const Ped&, int)> take_;
    Ped ped_{};
    uint64_t since_ = 0;
    bool looking_ = false;
} g_ride;

// ---- the hospital ----
struct Spot { Vector3 p; float heading; bool indoors; };
struct Hospital { const char* name; bool bed; float x, y, z, heading; bool indoors; };
constexpr Hospital kHospitals[] = {
    {"Vice City Hospital", true, -1075.74f, 958.43f, 13.50f, 1.614f, true},       {"Brooks Health Care", false, -1670.69f, -2259.84f, 6.06f, 5.547f, false},
    {"St. Vitus Medical Center", false, 1026.33f, 2078.16f, 3.06f, 3.185f, true}, {"Belville Hospital", false, -1416.05f, 2868.56f, 11.00f, 3.189f, false},
    {"Ambrosia Hospital", false, -2916.67f, 4487.53f, 23.51f, 4.637f, false},     {"Key Lento Medical Offices", false, -2722.38f, -6127.39f, 4.90f, 3.090f, false},
    {"Capri Regional Medical Center", false, -6861.14f, -111.03f, 6.68f, 4.080f, false}};
const Hospital& nearest(const Vector3& from) {
    const Hospital* best = &kHospitals[0];
    for (const Hospital& h : kHospitals) if (flat(from, game::vec(h.x, h.y, 0)) < flat(from, game::vec(best->x, best->y, 0))) best = &h;
    return *best;
}
class Admission {
public:
    enum Step { kAway, kDarkening, kLoading, kSettling, kLying, kRising };
    void start(const Ped& p, const Hospital& h, const Spot& fell, int percent, std::function<void()> arrived) {
        ped_ = p;
        to_ = {game::vec(h.x, h.y, h.z), h.heading, h.indoors};
        fell_ = fell;
        bed_ = h.bed;
        lying_ = false;
        percent_ = percent;
        arrived_ = std::move(arrived);
        safe(p, true);
        g_fade.out(800);
        say(util::fmt("to %s", h.name));
        enter(kDarkening);
    }
    void update() {
        if (step == kAway) return;
        const uint64_t passed = g_now - since_;
        blockControls();
        switch (step) {
        case kDarkening:
            if (!Fade::black() && passed < 1500) return;
            lying_ = bed_;
            return load(to_);
        case kLoading:
            if (loaded(passed)) return arrive();
            if (passed < 8000) return;
            say("the hospital didn't load in time");
            if (std::exchange(lying_, false)) return load(fell_);  // the bed's room isn't there: where you fell
            return arrive();
        case kSettling:
            _UNNAMED::_0xE18B647351886512(goal_.heading, lying_ ? -0.65f : -0.1f, 0.f, FALSE);  // the camera behind you, or down at the bed
            if (passed < (lying_ ? 3000u : 1200u)) return;
            if (passed < 11000 && !yes(ENTITY::HAS_COLLISION_LOADED_AROUND_POSITION(goal_.p))) return;  // never through the floor
            g_fade.in(1500);
            if (lying_) return enter(kLying);
            ENTITY::FREEZE_ENTITY_POSITION(ped_, FALSE);
            return enter(kRising);
        case kLying:
            if (passed < 6000) return;
            ENTITY::FREEZE_ENTITY_POSITION(ped_, FALSE);
            TASK::CLEAR_PED_TASKS(ped_, FALSE, FALSE);
            return enter(kRising);
        case kRising:
            if (passed < 3000) return;
            return finish();
        default: return;
        }
    }
    void stop() {
        if (step == kAway) return;
        if ((step == kLying || step == kSettling) && game::exists(ped_)) TASK::CLEAR_PED_TASKS(ped_, FALSE, FALSE);
        finish();
    }
    bool busy() const { return step != kAway; }
    bool holds() const { return focused_ || interior_; }
    Step step = kAway;

private:
    void enter(Step s) { step = s; since_ = g_now; }
    void load(const Spot& s) {
        goal_ = s;
        loadDone();
        focused_ = true;
        STREAMING::SET_FOCUS_POS_AND_VEL(goal_.p, Vector3{});
        STREAMING::NEW_LOAD_SCENE_START_SPHERE(goal_.p, 60.f, 0);
        enter(kLoading);
    }
    bool loaded(uint64_t passed) {
        STREAMING::REQUEST_COLLISION_AT_COORD(goal_.p);
        if (passed < 2500 && !yes(STREAMING::IS_LOAD_SCENE_LOADED())) return false;
        if (goal_.indoors && !interior_) {
            const int i = INTERIOR::GET_INTERIOR_AT_COORDS(goal_.p);
            if (i && yes(INTERIOR::IS_VALID_INTERIOR(i))) { interior_ = i; INTERIOR::PIN_INTERIOR_IN_MEMORY(i); }
        }
        return yes(ENTITY::HAS_COLLISION_LOADED_AROUND_POSITION(goal_.p)) && (!goal_.indoors || (interior_ && yes(INTERIOR::IS_INTERIOR_READY(interior_))));
    }
    void loadDone() {
        if (std::exchange(focused_, false)) { STREAMING::NEW_LOAD_SCENE_STOP(); STREAMING::CLEAR_FOCUS(); }
        if (const int i = std::exchange(interior_, 0)) INTERIOR::UNPIN_INTERIOR(i);
    }
    void arrive() {
        say(util::fmt("at the hospital after %.1f s, %s", double(g_now - since_) / 1000.0, lying_ ? "in bed" : "on your feet"));
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(ped_, FALSE, FALSE);
        ENTITY::FREEZE_ENTITY_POSITION(ped_, TRUE);
        const float facing = goal_.heading + (lying_ && game::lead() == 0 ? kPi : 0.f);  // Lucia lies down the other way round
        place(ped_, goal_.p, facing);
        WEAPON::SET_CURRENT_PED_WEAPON(ped_, 0xA2719263u, TRUE, 0, FALSE, FALSE, 0);  // empty hands
        setHealth(ped_, percent_);
        if (lying_) TASK::TASK_START_SCENARIO_IN_PLACE_HASH(ped_, kPassedOut, -1, FALSE, 0u, facing, FALSE);
        if (arrived_) arrived_();
        arrived_ = nullptr;
        enter(kSettling);
    }
    void finish() {
        if (game::exists(ped_)) {
            if (!(ped_ == game::me() && ::player::state().freeze)) ENTITY::FREEZE_ENTITY_POSITION(ped_, FALSE);
            safe(ped_, false);
        }
        loadDone();
        g_fade.in(1500);
        arrived_ = nullptr;
        step = kAway;
    }
    std::function<void()> arrived_;
    Ped ped_{};
    Spot to_{}, fell_{}, goal_{};
    uint64_t since_ = 0;
    int interior_ = 0, percent_ = 50;
    bool bed_ = false, lying_ = false, focused_ = false;
} g_admission;

// ==== the stretcher ====
// The stretcher: one medic fetches it from the vehicle, both lay you on it and push you to the doors. Part of ported_rescue.cpp (RealDeath, Daimy,
// d9d6732, MIT: src/rescue/stretcher.cpp and steering.cpp). Its settings page and its other ways to lie are left out; the licence is in licenses/ported/worldfix.txt.
float turnBetween(float from, float to) { return std::remainder(to - from, 2 * kPi); }

class Steering {  // the stretcher follows the medic's walk without his swaying
public:
    void start(const Vector3& medic, float facing) {
        at_ = smooth_ = medic;
        fast_ = Vector3{};
        way_ = facing;
        last_ = g_now;
    }
    void follow(const Vector3& medic, float facing) {
        constexpr float calmness = 1.5f, turnSpeed = 2, moving = 0.3f, armRoom = 0.2f, widestTurn = 0.6f;
        const float time = std::min(float(g_now - last_) / 1000.f, 0.1f);
        last_ = g_now;
        const auto ease = [&](float real, float& eased, float& pace) {
            const float behind = real - eased;
            pace += behind * calmness * calmness * time;
            eased += (pace + 2 * calmness * behind) * time;
        };
        ease(medic.x, smooth_.x, fast_.x);
        ease(medic.y, smooth_.y, fast_.y);
        if (std::hypot(fast_.x, fast_.y) > moving) way_ += turnBetween(way_, headingTo(Vector3{}, fast_)) * std::min(turnSpeed * time, 1.f);
        way_ = facing + std::clamp(turnBetween(facing, way_), -widestTurn, widestTurn);
        const float right = std::cos(way_) * (smooth_.x - medic.x) + std::sin(way_) * (smooth_.y - medic.y);
        at_ = beside(medic, way_, std::clamp(right, -armRoom, armRoom), 0);
    }
    Vector3 place() const { return at_; }
    float heading() const { return way_; }

private:
    Vector3 at_{}, smooth_{}, fast_{};
    float way_ = 0;
    uint64_t last_ = 0;
};

class Stretcher {
public:
    enum Step { kAway, kComing, kBringing, kWaiting, kDarkening, kSettling, kPushing, kLoading, kOver, kFailed };
    void start(const Crew& with, const Ped& patient) {
        stop();
        crew_ = with;
        person_ = patient;
        stops_.clear();
        measured_ = hurry = putBack_ = byUs_ = stands_ = false;
        room_ = with.fromBehind ? 0.9f : 1.4f;  // further from a helicopter's side
        barIn_ = 0;
        barUp_ = 0.95f;
        size_ = kUsualGurney;
        mattress_ = kUsualMattress;
        measure();
        const Vector3 p = at(person_);
        wayOut(p);
        crew_.pusher->keepTreating(true);
        crew_.helper->keepTreating(true);
        crew_.pusher->goTo(atDoor(crew_.car.valid() ? room_ : 0), 2.f);
        if (!(id_ = spawn(false, util::modelKey("prop_am_gurney_01a"), atDoor(room_ + reach_), out_ - yaw_, true))) return fail("the game refused the stretcher");
        doors(true);
        limit_ = 20000;
        say(util::fmt("stretcher: called, %.0f m from you", flat(door_, p)));
        enter(kComing);
    }
    void carry() {
        if (!ready()) return;
        g_fade.out(250);
        enter(kDarkening);
    }
    void update() {
        if (step == kAway || step == kOver || step == kFailed) return;
        const uint64_t passed = g_now - since_;
        const bool gone = !entity(id_).valid() && !coming(id_), nobody = !crew_.pusher->body().valid();
        if (carrying()) blockControls();
        if (gone || nobody) {
            const char* why = gone ? "the stretcher is gone" : "nobody to push the stretcher";
            if (!carrying()) return fail(why);
            if (step != kLoading) { say(why); g_fade.out(250); enter(kLoading); }
        }
        steer();
        hands();
        if (byUs_) keepBody();
        switch (step) {
        case kComing:
            if (!stands_ && entity(id_).valid()) {  // it touches nothing until it is pushed
                stands_ = true;
                ENTITY::SET_ENTITY_COLLISION(entity(id_), TRUE, TRUE, FALSE);
                OBJECT::PLACE_OBJECT_ON_GROUND_PROPERLY(entity(id_), FALSE, FALSE);
                ENTITY::FREEZE_ENTITY_POSITION(entity(id_), TRUE);
                ENTITY::SET_ENTITY_COLLISION(entity(id_), FALSE, FALSE, FALSE);
            }
            if (passed > limit_) return fail("nobody got to the stretcher");
            if (crew_.pusher->step == Medic::kThere && entity(id_).valid()) bring();
            return;
        case kBringing:
            if (passed > limit_) return fail("the stretcher can't get to you");
            if (crew_.pusher->step != Medic::kThere) return;
            park();
            if (!treated()) crew_.pusher->help(person_, kKneel, 0);
            return enter(kWaiting);
        case kDarkening:
            if (Fade::black() || passed > 1500) layDown();
            return;
        case kSettling:
            if (passed < 700) return;
            g_fade.in(500);
            grab();
            nextStop();
            return enter(kPushing);
        case kPushing: return push(passed);
        case kLoading:
            if (!Fade::black() && passed < 1500) return;
            letGo();
            holding_ = false;
            unwant(std::exchange(id_, 0));
            doors(false);
            return enter(kOver);
        default: return;
        }
    }
    void finish() { step = kAway; }  // the ride goes on from here, in the dark
    void stop(bool dark = false) {   // dark: the hospital comes next
        if (step == kAway) return;
        const bool carried = carrying() || step == kOver;
        if (step != kOver && step != kFailed) {
            letGo();
            unwant(std::exchange(id_, 0));
            doors(false);
            crew_.pusher->sendBack();
            crew_.helper->sendBack();
        }
        if (carried && !dark) { safe(person_, false); g_fade.in(500); }
        holding_ = byUs_ = false;
        step = kAway;
    }
    // While the screen is black: the stretcher stands beside you, the one who pushes it at its end. Where there is room, the door's side first.
    float beThere() {
        const Vector3 p = at(person_);
        const float to = headingTo(p, door_);
        float way = to;
        for (int i = 0; i < 8; ++i) {
            const float w = to + float((i + 1) / 2) * (i % 2 ? kPi / 4 : -kPi / 4);
            const Vector3 from = beside(p, w, 0.5f, 0, 0.8f), near_ = beside(p, w, kNextToYou, 0, 0.8f), end = beside(p, w, kNextToYou, reach_ + 0.5f, 0.8f), foot = beside(p, w, kNextToYou, -length_ / 2, 0.8f);
            if (freeBetween(from, near_) && freeBetween(near_, end) && freeBetween(near_, foot)) { way = w; break; }
        }
        if ((step != kComing && step != kBringing) || !entity(id_).valid()) return way;
        crew_.pusher->putAt(beside(p, way, kNextToYou, reach_), way + kPi);
        grab();
        park();
        if (!treated()) crew_.pusher->help(person_, kKneel, 0);
        enter(kWaiting);
        return way;
    }
    bool arriving() const { return step == kComing && !entity(id_).valid(); }  // its model still loads
    bool ready() const { return step == kWaiting; }
    bool busy() const { return step != kAway && step != kFailed; }
    bool carrying() const { return step >= kDarkening && step <= kLoading; }
    float off() const { return lying_ && entity(id_).valid() ? dist(at(person_), bodySpot()) : -1.f; }  // how far you are from your place on it
    bool hurry = false;
    Step step = kAway;

private:
    static constexpr float kShoulders = 0.22f, kLowestBar = 0.6f, kHighestBar = 1.3f, kUsualMattress = 0.8f, kHalfYourBack = 0.12f, kNextToYou = 1.5f, kBesideGurney = 0.95f;
    static constexpr float kOffTheDoor = 0.3f, kWidestCar = 1.6f, kArms = 0.3f;
    static inline const Bounds kUsualGurney{game::vec(-0.35f, -1, 0), game::vec(0.35f, 1, 1)}, kUsualCar{game::vec(-1.1f, -3, -0.9f), game::vec(1.1f, 3, 1.6f)};
    void enter(Step s) { step = s; since_ = g_now; nextLook_ = 0; }
    bool treated() const { return crew_.pusher->helped || crew_.helper->helped; }
    Vector3 atDoor(float away) const { return beside(door_, out_, 0, away); }
    void measure() {
        const float wide = size_.high.x - size_.low.x, deep = size_.high.y - size_.low.y;
        length_ = std::max(wide, deep);
        reach_ = length_ / 2 - barIn_ + kArms;
        yaw_ = wide > deep ? kPi / 2 : 0;
    }
    void wayOut(const Vector3& patient) {
        if (!crew_.car.valid()) { door_ = at(crew_.pusher->body()); out_ = headingTo(door_, patient); return; }
        const Vector3 p = at(crew_.car);
        const float facing = game::heading(crew_.car);
        Bounds car;
        if (!bounds(crew_.car, &car)) car = kUsualCar;
        if (crew_.fromBehind) { door_ = beside(p, facing, 0, car.low.y); out_ = facing + kPi; return; }
        const float side = std::sin(headingTo(p, patient) - facing) > 0 ? -1.f : 1.f;
        door_ = beside(p, facing, side * std::min(car.high.x, kWidestCar), 0);
        out_ = facing - side * kPi / 2;
    }
    void doors(bool open) const {
        if (!crew_.car.valid() || !game::exists(crew_.car)) return;
        for (const int d : {2, 3}) {
            if (open) VEHICLE::SET_VEHICLE_DOOR_OPEN(crew_.car, d, FALSE, FALSE);
            else VEHICLE::SET_VEHICLE_DOOR_SHUT(crew_.car, d, FALSE);
        }
    }
    void fail(const char* why) {  // you ride along without it
        say(util::fmt("stretcher: %s", why));
        letGo();
        unwant(std::exchange(id_, 0));
        doors(false);
        holding_ = false;
        crew_.helper->keepTreating(false);
        crew_.pusher->keepTreating(false);
        if (treated()) crew_.pusher->sendBack();
        else crew_.pusher->help(person_, kKneel, -kSide);
        if (crew_.helper->helped) crew_.helper->sendBack();
        enter(kFailed);
    }
    void grab() {
        const Entity prop = entity(id_);
        const Ped pusher = crew_.pusher->body();
        if (!prop.valid() || !pusher.valid()) return;
        if (!std::exchange(measured_, true)) {
            const bool found = bounds(prop, &size_);
            if (!found) size_ = kUsualGurney;
            measure();
            say(util::fmt("stretcher: %.2f by %.2f by %.2f m%s", size_.high.x - size_.low.x, size_.high.y - size_.low.y, size_.high.z - size_.low.z, found ? "" : ", a guess"));
        }
        const float up = ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(pusher, FALSE), hip = up > 0.7f && up < 1.3f ? up : 1.f;
        const Vector3 mid = beside(Vector3{}, yaw_, (size_.low.x + size_.high.x) / 2, (size_.low.y + size_.high.y) / 2);
        offset_ = game::vec(-mid.x, reach_ - mid.y, -hip - size_.low.z);
        ENTITY::SET_ENTITY_COLLISION(prop, FALSE, FALSE, FALSE);
        ENTITY::FREEZE_ENTITY_POSITION(prop, TRUE);
        holding_ = true;
        steering_.start(at(pusher), game::heading(pusher));
        steer();
    }
    void steer() {
        const Entity prop = entity(id_);
        const Ped pusher = crew_.pusher->body();
        if (!holding_ || !prop.valid() || !pusher.valid()) return;
        steering_.follow(at(pusher), game::heading(pusher));
        place(prop, beside(steering_.place(), steering_.heading(), offset_.x, offset_.y, offset_.z), steering_.heading() + yaw_);
    }
    void bring() {
        const Vector3 p = at(person_);
        ENTITY::SET_ENTITY_HEADING(crew_.pusher->body(), out_);
        grab();
        crew_.pusher->goTo(beside(p, headingTo(p, door_), kNextToYou, reach_), 2.f);
        limit_ = 20000 + uint64_t(flat(p, door_) * 400.f);
        enter(kBringing);
    }
    Vector3 grip(float side) const { return beside(Vector3{}, -yaw_, side - offset_.x, kArms - offset_.y, size_.low.z + std::min(barUp_, size_.high.z - size_.low.z)); }
    void hands() const {
        if (!holding_ || !entity(id_).valid() || !crew_.pusher->body().valid()) return;
        PED::SET_IK_TARGET(crew_.pusher->body(), 3, entity(id_), -1, grip(-kShoulders), 0, 150, 150);  // the left arm
        PED::SET_IK_TARGET(crew_.pusher->body(), 4, entity(id_), -1, grip(kShoulders), 0, 150, 150);
    }
    void park() {
        const Entity prop = entity(id_);
        holding_ = false;
        ENTITY::FREEZE_ENTITY_POSITION(prop, FALSE);
        ENTITY::SET_ENTITY_COLLISION(prop, TRUE, TRUE, FALSE);
        const bool placed = yes(OBJECT::PLACE_OBJECT_ON_GROUND_PROPERLY(prop, FALSE, FALSE));
        ENTITY::FREEZE_ENTITY_POSITION(prop, TRUE);
        say(util::fmt("stretcher: here, %.1f m from you, on the ground %d", flat(at(prop), at(person_)), int(placed)));
    }
    Vector3 middle(float up = 0) const { const Entity prop = entity(id_); return beside(at(prop), game::heading(prop), (size_.low.x + size_.high.x) / 2, (size_.low.y + size_.high.y) / 2, up); }
    void feelMattress() {
        const Vector3 wheels = middle(size_.low.z);
        bool hit = false;
        Vector3 end{};
        const float up = ray(middle(size_.high.z + 0.5f), wheels, &hit, &end) && hit ? end.z - wheels.z : 0;
        mattress_ = up > 0.3f && up < 1.3f ? up : std::min(kUsualMattress, size_.high.z - size_.low.z);
    }
    void feelBar() {
        const Vector3 wheels = middle(size_.low.z);
        const float ahead = game::heading(entity(id_)) - yaw_;
        for (int i = 0; i < 16; ++i) {
            const float in = 0.02f + 0.03f * float(i);
            const Vector3 from = beside(wheels, ahead, 0, in - length_ / 2, size_.high.z - size_.low.z + 0.3f);
            bool hit = false;
            Vector3 end{};
            const float up = ray(from, game::vec(from.x, from.y, wheels.z + kLowestBar), &hit, &end) && hit ? end.z - wheels.z : 0;
            if (up < kLowestBar || up > kHighestBar) continue;
            barIn_ = in;
            barUp_ = up;
            break;
        }
        say(util::fmt("stretcher: mattress %.2f m up, bar %.2f m up and %.2f m in", mattress_, barUp_, barIn_));
    }
    Vector3 onGurney() const { return game::vec((size_.low.x + size_.high.x) / 2, (size_.low.y + size_.high.y) / 2, size_.low.z + mattress_ + kHalfYourBack); }
    Vector3 bodySpot() const { const Entity prop = entity(id_); const Vector3 s = onGurney(); return beside(at(prop), game::heading(prop), s.x, s.y, s.z); }
    void keepBody() const {
        const Entity prop = entity(id_);
        if (!lying_ || !prop.valid()) return;
        if (!byUs_) return ENTITY::ATTACH_ENTITY_TO_ENTITY(person_, prop, -1, onGurney(), game::vec(kPi / 2, 0, headWay_), FALSE, FALSE, FALSE, TRUE, 2);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(person_, bodySpot(), FALSE, FALSE, FALSE, 0.f);
        ENTITY::SET_ENTITY_ROTATION(person_, game::vec(kPi / 2, 0, game::heading(prop) + headWay_), 2, FALSE);
    }
    void look() {
        if (byUs_ || g_now < nextLook_) return;
        nextLook_ = g_now + 1000;
        const bool attached = yes(ENTITY::IS_ENTITY_ATTACHED(person_));
        if (!attached && !std::exchange(putBack_, true)) return keepBody();
        if (attached && off() <= 0.4f && std::fabs(ENTITY::GET_ENTITY_ROTATION(person_, 2).x) >= 1.f) return;
        say("stretcher: that doesn't hold you, you're moved along with it instead");
        byUs_ = true;
        ENTITY::DETACH_ENTITY(person_, FALSE, FALSE);
        ENTITY::FREEZE_ENTITY_POSITION(person_, TRUE);
        keepBody();
    }
    void layDown() {
        feelMattress();
        feelBar();
        measure();
        const Vector3 from = middle();
        const float pushFrom = reach_ + length_ / 2 + kOffTheDoor;
        if (crew_.fromBehind && crew_.car.valid()) {  // round the ambulance to its back
            const Vector3 car = at(crew_.car);
            const float facing = game::heading(crew_.car), angle = headingTo(car, from) - facing, away = flat(car, from), ahead = std::cos(angle) * away, side = std::sin(angle) > 0 ? -1.f : 1.f;
            Bounds b;
            if (!bounds(crew_.car, &b)) b = kUsualCar;
            if (ahead > b.low.y) stops_.push_back(beside(car, facing, side * (std::min(b.high.x, kWidestCar) + kNextToYou), b.low.y - pushFrom - 1));
        }
        stops_.push_back(atDoor(pushFrom));
        g_down.letGo(true);
        safe(person_, true);
        PED::SET_PED_CAN_RAGDOLL(person_, FALSE);
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(person_, FALSE, FALSE);
        const float ahead = headingTo(from, stops_.front());
        const Vector3 behind = beside(from, ahead, 0, -reach_), next = beside(from, ahead, kBesideGurney, 0);
        crew_.pusher->putAt(game::vec(behind.x, behind.y, at(crew_.pusher->body()).z), ahead);
        if (crew_.helper->body().valid()) crew_.helper->putAt(game::vec(next.x, next.y, at(crew_.helper->body()).z), ahead);
        grab();
        ENTITY::SET_ENTITY_COLLISION(person_, FALSE, FALSE, FALSE);
        PED::SET_PED_CAN_HEAD_IK(person_, FALSE);
        PED::SET_PED_CAN_PLAY_AMBIENT_ANIMS(person_, FALSE);
        lying_ = true;
        headWay_ = -yaw_;
        keepBody();
        enter(kSettling);
    }
    void nextStop() {
        const Vector3 goal = stops_.front();
        const float ahead = headingTo(at(crew_.pusher->body()), goal);
        crew_.pusher->goTo(goal, 1.f);
        crew_.helper->goTo(beside(goal, ahead, kBesideGurney, reach_), 1.f);
    }
    void push(uint64_t passed) {
        const bool late = passed > 30000 || crew_.pusher->lost;
        if (!hurry && !late) {
            look();
            if (crew_.pusher->step != Medic::kThere) return;
            stops_.erase(stops_.begin());
            if (!stops_.empty()) return nextStop();
        }
        say(util::fmt("stretcher: pushed for %.1f s%s", double(passed) / 1000.0, hurry ? ", skipped" : late ? ", no further" : ""));
        g_fade.out(hurry ? 800 : 250);
        enter(kLoading);
    }
    void letGo() {
        if (!std::exchange(lying_, false) || !game::exists(person_)) return;
        if (yes(ENTITY::IS_ENTITY_ATTACHED(person_))) ENTITY::DETACH_ENTITY(person_, FALSE, TRUE);
        ENTITY::SET_ENTITY_ROTATION(person_, game::vec(0, 0, out_ + kPi), 2, FALSE);
        if (!(person_ == game::me() && ::player::state().freeze)) ENTITY::FREEZE_ENTITY_POSITION(person_, FALSE);
        PED::SET_PED_CAN_HEAD_IK(person_, TRUE);
        PED::SET_PED_CAN_PLAY_AMBIENT_ANIMS(person_, TRUE);
        if (!(person_ == game::me() && noclip::active())) ENTITY::SET_ENTITY_COLLISION(person_, TRUE, TRUE, FALSE);
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(person_, FALSE, FALSE);
        ragdollBack(person_);
        ENTITY::PLACE_ENTITY_ON_GROUND_PROPERLY(person_, FALSE);
        byUs_ = false;
    }
    Crew crew_{};
    Ped person_{};
    uint32_t id_ = 0;
    Bounds size_{};
    Vector3 door_{}, offset_{};
    Steering steering_;
    float out_ = 0, yaw_ = 0, length_ = 0, reach_ = 0, mattress_ = 0, barIn_ = 0, barUp_ = 0, headWay_ = 0;
    std::vector<Vector3> stops_;
    uint64_t since_ = 0, nextLook_ = 0, limit_ = 0;
    float room_ = 0.9f;
    bool stands_ = false, measured_ = false, holding_ = false, lying_ = false, putBack_ = false, byUs_ = false;
} g_stretcher;
