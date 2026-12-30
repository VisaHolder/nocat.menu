// Zombie World: what you hear. Included by ported_zworld.cpp. Only what the game itself makes: the wind it blows, the voices of its zombies, a dog of its
// own out of sight, the alarm and the doors of the cars left in the road. Nothing recorded, nothing loaded. Mostly it is quiet.
constexpr uint64_t kAlarmNow = 0x8CE5AE8F25EDCFF7ull;  // START_VEHICLE_ALARM
struct Sounds {
    bool wind = false;
    double gust = 0, groan = 0, dog = 0, alarm = 0, creak = 0, hush = 0, dogOff = 0, alarmOff = 0;
    Ped voice;           // the zombie that may be heard now
    double voiceOff = 0;
    Ped hound;
    Vehicle loud;
    int groans = 0, barks = 0, alarms = 0, creaks = 0, gusts = 0;
} g_sound;
void quietAgain(const Ped& p) { if (game::exists(p)) AUDIO::STOP_PED_SPEAKING(p, TRUE); }
void groan(const Ped& p, double now, int kind) {
    if (g_sound.voice.valid() && !(g_sound.voice == p)) quietAgain(g_sound.voice);
    AUDIO::STOP_PED_SPEAKING(p, FALSE);
    AUDIO::PLAY_PAIN(p, kind, 0.f, FALSE, FALSE);
    AUDIO::STOP_PED_SPEAKING(p, TRUE);  // at once: free for longer it also talks
    g_sound.voice = p, g_sound.voiceOff = now + 3.5;
    ++g_sound.groans;
}
void alarm(const Vehicle& v, double now, double seconds) {
    VEHICLE::SET_VEHICLE_ALARM(v, TRUE);
    if (game::nativeOk(kAlarmNow)) vh::invoke<void>(kAlarmNow, v);
    g_sound.loud = v, g_sound.alarmOff = now + seconds;
    ++g_sound.alarms;
}
void alarmStop() { if (const Vehicle v = std::exchange(g_sound.loud, Vehicle{}); game::exists(v)) VEHICLE::SET_VEHICLE_ALARM(v, FALSE); }
void bark(uint32_t epoch, float away) {  // worker fiber: a dog behind you, out of sight and out of reach, for a few seconds
    const char* const kDogs[] = {"crm_dog_boxerstray_m_00", "crm_dog_carolinastray_m_00", "crm_dog_boxer_m_00"};
    const Vector3 you = game::coords(game::me());
    Vector3 at = along(you, lookYaw() + 3.14159265f + rnd(-0.9f, 0.9f), away);
    float z = 0;
    if (floorUnder(game::vec(at.x, at.y, at.z + 5.f), &z)) at.z = z;
    const uint64_t key = util::modelKey(kDogs[size_t(rand()) % std::size(kDogs)]);
    Ped p;
    if (!game::loadModel(key, 2500)) return;
    const bool ok = game::createHelperPed(key, at, rnd(0.f, 6.28f), &p) && game::exists(p);
    game::releaseModel(key);
    if (!ok) return;
    if (epoch != g_epoch) return gone(p);
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(p, TRUE, TRUE);
    ENTITY::SET_ENTITY_VISIBLE(p, FALSE);
    ENTITY::SET_ENTITY_COLLISION(p, FALSE, FALSE, FALSE);
    ENTITY::FREEZE_ENTITY_POSITION(p, TRUE);
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
    g_sound.hound = p, g_sound.dogOff = util::now() + rnd(3.f, 6.f);
    ++g_sound.barks;
    TASK::TASK_BARK(p, game::me(), FALSE);
}
void houndOff() { if (const Ped p = std::exchange(g_sound.hound, Ped{}); game::exists(p)) gone(p); }
// The game's own sound sets, by the names of its files. That a set counts as loaded says little: one without parts does at once, and so does a name that
// doesn't exist. So each is started once and kept only if the game says it plays, and only while a made-up name does not.
constexpr uint64_t kSetLoad = 0x75974C32670BA685ull, kSetAsk = 0xA8423A60990371F0ull, kSetIn = 0x89AAC13D88289B4Eull, kMake = 0xEA8BDD2E7DA931BAull, kPlay = 0x8EC3AB43B3C128B2ull, kStop = 0x39C7B1995522E6E6ull, kPlays = 0xCC76678D9B79D22Dull, kPut = 0xB05553D0CDF5D425ull;
struct Voice { const char* name; bool bed = false, good = false, bad = false; int place = -1, handle = -1; double check = 0, until = 0; };
Voice g_voices[] = {{"nocat_no_such_set"}, {"horror_bed_apt_1", true}, {"ie_haunted_warehouse", true}, {"metal_stress"}, {"metal_creaking_cyclic"}, {"wolf_howl"}, {"distant_vehicles_sirens"}, {"tree_creaks_dark_mood"}};
double g_bedNext = 0, g_farNext = 0;
bool g_labVoices = false;  // the lab plays them itself
bool setsFit() { static const bool ok = [] { for (const uint64_t n : {kSetLoad, kSetAsk, kSetIn, kMake, kPlay, kStop, kPlays, kPut}) if (!game::nativeOk(n)) return false; return true; }(); return ok; }
bool plays(const Voice& v) { return v.handle >= 0 && yes(vh::invoke<BOOL>(kPlays, v.handle)); }
void hush(Voice& v) { if (v.handle >= 0) vh::invoke<void>(kStop, std::exchange(v.handle, -1), 0); v.check = v.until = 0; }
bool sing(Voice& v, const char* sound, const Vector3& at, double now, double seconds) {  // false: its set isn't there yet
    if (v.place < 0) v.place = vh::invoke<int>(kSetLoad, int(util::joaat(v.name)), BOOL(FALSE));
    if (v.place < 0) { v.bad = true; return false; }
    if (!yes(vh::invoke<BOOL>(kSetIn, v.place))) { vh::invoke<void>(kSetAsk, v.place); return false; }
    alignas(16) uint32_t made[64] = {}, where[64] = {2u};  // 2: at a place, told just below
    v.handle = vh::invoke<int>(kMake, v.place, int(util::joaat(sound)), made);
    if (v.handle < 0) { v.bad = true; return false; }
    vh::invoke<void>(kPut, v.handle, at);
    vh::invoke<void>(kPlay, v.handle, where);
    vh::invoke<void>(kPut, v.handle, at);
    v.check = now + 0.7, v.until = now + seconds;
    return true;
}
Vector3 somewhere(float from, float to) { Vector3 at = ring(g_you.at, from, to); at.z += 6.f; return at; }
void voicesTick(double now) {
    if (g_labVoices || !setsFit()) return;
    bool busy = false;
    for (Voice& v : g_voices) {
        if (v.handle < 0) continue;
        if (v.check > 0 && now >= v.check) {
            v.check = 0;
            const bool on_ = plays(v);
            if (!v.good && !v.bad) {
                util::log("zworld: sound %s: %s", v.name, on_ ? "plays" : "no sound");
                (on_ ? v.good : v.bad) = true;
                if (&v == g_voices && on_) for (Voice& o : g_voices) o.bad = true;  // a name that doesn't exist plays: the answer means nothing
            }
            if (v.bad) { hush(v); continue; }
        }
        if (now >= v.until) { hush(v); continue; }
        busy = busy || !v.bed;
    }
    Voice& none = g_voices[0];
    if (!none.good && !none.bad) { if (none.handle < 0) sing(none, none.name, somewhere(60.f, 90.f), now, 2.0); return; }
    if (none.good || now < std::min(g_bedNext, g_farNext)) return;
    for (const bool bed : {true, false}) {
        double& next = bed ? g_bedNext : g_farNext;
        if (now < next || (!bed && busy)) continue;
        std::vector<Voice*> can;
        for (size_t i = 1; i < std::size(g_voices); ++i) if (g_voices[i].bed == bed && !g_voices[i].bad && g_voices[i].handle < 0) can.push_back(&g_voices[i]);
        if (can.empty()) { next = now + 30.0; continue; }
        Voice& v = *can[size_t(rand()) % can.size()];
        const double long_ = bed ? rnd(70.f, 150.f) : rnd(8.f, 14.f);
        next = sing(v, v.name, bed ? somewhere(28.f, 36.f) : somewhere(55.f, 95.f), now, long_) ? now + long_ + (bed ? rnd(20.f, 60.f) : rnd(40.f, 110.f)) : now + 1.0;
    }
}
void soundBack() {
    for (Voice& v : g_voices) hush(v);
    g_bedNext = g_farNext = 0;
    if (std::exchange(g_sound.wind, false)) weather::windBack();
    if (g_sound.voice.valid()) quietAgain(g_sound.voice);
    houndOff();
    alarmStop();
    if (g_sound.gusts) util::log("zworld: heard: %d groans, %d dogs, %d alarms, %d doors, %d gusts of wind", g_sound.groans, g_sound.barks, g_sound.alarms, g_sound.creaks, g_sound.gusts);
    g_sound = Sounds{};
}
void soundTick(double now) {
    Sounds& s = g_sound;
    if (s.voiceOff > 0 && now > s.voiceOff) s.voiceOff = 0, quietAgain(std::exchange(s.voice, Ped{}));
    if (s.dogOff > 0 && now > s.dogOff) s.dogOff = 0, houndOff();
    if (s.alarmOff > 0 && now > s.alarmOff) s.alarmOff = 0, alarmStop();
    if (s.groan <= 0) s.groan = now + 6, s.dog = now + rnd(25.f, 60.f), s.alarm = now + rnd(150.f, 320.f), s.creak = now + rnd(20.f, 50.f);
    // The wind: long and low, now and then a gust. Your own Wind row wins.
    if (weather::nocatWind()) s.wind = false;
    else if (now > s.gust) {
        const bool blow = s.wind && rnd(0.f, 1.f) < 0.45f;
        s.gust = now + (blow ? rnd(4.f, 9.f) : rnd(14.f, 38.f));
        s.gusts += blow;
        s.wind = true;
        MISC::SET_WIND_SPEED(blow ? rnd(8.f, 12.f) : rnd(2.f, 4.5f));
    }
    voicesTick(now);
    if (now > s.hush) s.hush = now + 20.0, AUDIO::CANCEL_ALL_POLICE_REPORTS();  // no police radio in an empty city
    if (now > s.groan) {  // one voice at a time, mostly from far off; those after you are heard more often
        const Dead* one = nullptr;
        float best = 1e9f;
        bool after_ = false;
        for (const Dead& z : g_z) {
            if (z.down || !game::exists(z.p)) continue;
            const float d = flat(game::coords(z.p), g_you.at);
            const bool chase = z.mind == kChase && z.you && d < 25.f;
            if (chase ? d > 40.f : z.horde ? d > 130.f : d < 14.f || d > 75.f) continue;
            if (const float score = (chase || z.horde ? 0.f : 100.f) + rnd(0.f, 60.f); score < best) best = score, one = &z, after_ = chase || z.horde;
        }
        s.groan = now + (after_ ? rnd(3.f, 6.f) : rnd(9.f, 26.f));
        if (one) groan(one->p, now, after_ || rand() % 2 ? 1 : 7);
    }
    if (now > s.creak) {  // the door of a car left in the road
        s.creak = now + rnd(45.f, 110.f);
        for (const Entity& c : g_cars) if (whole(c) && !(c == game::vehicle()) && flat(game::coords(c), g_you.at) > 12.f && flat(game::coords(c), g_you.at) < 60.f) {
            static bool s_open = false;
            if (std::exchange(s_open, !s_open)) VEHICLE::SET_VEHICLE_DOOR_OPEN(c, 0, FALSE, FALSE); else VEHICLE::SET_VEHICLE_DOOR_SHUT(c, 0, FALSE);
            ++s.creaks;
            break;
        }
    }
    if (now > s.alarm) {  // far away, for a few seconds. They go and look
        s.alarm = now + rnd(200.f, 420.f);
        for (const Entity& c : g_cars) if (whole(c) && !(c == game::vehicle()) && flat(game::coords(c), g_you.at) > 55.f) { alarm(c, now, rnd(6.f, 10.f)); noise(game::coords(c), 60.f, now, false), g_horde.noise = game::coords(c), g_horde.loudAt = now; break; }
    }
    if (now > s.dog && !g_busy && !jobs::queued() && !ui::isOpen()) {
        s.dog = now + rnd(80.f, 200.f);
        const uint32_t epoch = g_epoch;
        jobs::post("Zombies", [epoch] { if (epoch == g_epoch) bark(epoch, rnd(65.f, 85.f)); });
    }
}
