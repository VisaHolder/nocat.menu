// Zombie City Survival: your own guns wait, and come back exactly as they were. Included by ported_survive.cpp. A body carries two long guns and two
// handguns and no more, so yours are taken off it for the run. Before that everything about them is written to a file: weapon, rounds, parts and
// finishes. It goes only once they are all back. The game saves nothing meanwhile, so a crash brings back the save from before, with your guns in it.
struct Own { uint32_t w = 0, type = 0; int ammo = 0, kind = 4; std::string fit; };
struct Stash { bool known = false, knife = false; std::string session; int lead = -1; uint32_t hand = 0; std::vector<Own> guns; } g_stash;
struct Mode { int gun; };
std::vector<Mode> g_guns;  // what the run has given you: numbers of kGuns
int g_backTries = 0;
double g_backNext = 0;
std::wstring stashFile() { return util::dataDir() + L"survival_guns.txt"; }
bool hasGun(int gun) { for (const Mode& m : g_guns) if (m.gun == gun) return true; return false; }
bool onBody(const std::vector<uint32_t>& list, uint32_t w) { return std::find(list.begin(), list.end(), w) != list.end(); }
void writeStash() {
    std::string s = util::fmt("# Zombie City Survival: your guns while a run is on. Gone again when they are back.\nsession=%s\nlead=%d\nhand=%08X\nknife=%d\n", g_stash.session.c_str(), g_stash.lead, g_stash.hand, g_stash.knife);
    for (const Own& g : g_stash.guns) s += util::fmt("gun=%08X|%d|%d|%s\n", g.w, g.ammo, g.kind, g.fit.c_str());
    if (!util::writeFile(stashFile(), s)) util::log("survive: the file with your guns couldn't be written");
}
void readStash() {
    g_stash = Stash{};
    if (!util::fileExists(stashFile())) return;
    for (const std::string& l : util::readLines(stashFile())) {
        const size_t eq = l.find('=');
        if (l.empty() || l[0] == '#' || eq == std::string::npos) continue;
        const std::string k = l.substr(0, eq), v = l.substr(eq + 1);
        if (k == "session") g_stash.session = v;
        else if (k == "lead") g_stash.lead = atoi(v.c_str());
        else if (k == "hand") g_stash.hand = uint32_t(strtoul(v.c_str(), nullptr, 16));
        else if (k == "knife") g_stash.knife = v == "1";
        else if (k == "gun") {
            const std::vector<std::string> p = util::split(v, '|');
            if (p.size() < 3) continue;
            Own g;
            g.w = uint32_t(strtoul(p[0].c_str(), nullptr, 16)), g.ammo = atoi(p[1].c_str()), g.kind = atoi(p[2].c_str());
            if (p.size() > 3) g.fit = p[3];
            if (g.w) g_stash.guns.push_back(g);
        }
    }
    g_stash.known = !g_stash.session.empty();
}
void forgetStash() { g_stash = Stash{}; _wremove(stashFile().c_str()); }
void setAmmo(const Ped& p, const std::vector<std::pair<uint32_t, int>>& want, bool exact, int slack = 0) {  // worker fiber when exact. slack: so many too many are all right
    bool over = false;
    for (const auto& [w, n] : want) {
        const uint32_t type = WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON(p, w);
        if (!type) continue;
        const int now = WEAPON::GET_PED_AMMO_BY_TYPE(p, type);
        if (now < n) WEAPON::SET_PED_AMMO_BY_TYPE(p, type, n, 0);
        over = over || now > n + slack;
    }
    if (!exact || !over || !(p == game::me())) return;
    int n = 0;
    for (int i = 0; i < 4 && n < int(want.size()); ++i) { if (i) pause(0.12); n = std::max(n, ammo::nocatExact(want)); }  // a gun just given isn't known at once
    util::log("survive: rounds set to the number wanted on %d of %zu guns", n, want.size());
}
bool takeGuns() {  // worker fiber, behind the loading screen
    const Ped me = game::me();
    g_guns.clear();
    if (g_stash.known) { util::log("survive: your guns from before aren't back yet"); return false; }
    Stash s;
    s.session = util::gameSessionId(), s.lead = game::lead(), s.hand = engine::weapon::held(toHandle(me));
    bool blade = false;
    for (const uint32_t w : weapons::carriedList(me)) {
        Own g;
        g.w = w, g.kind = weapons::nocatKindOf(w), g.type = WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON(me, w);
        g.ammo = g.type ? WEAPON::GET_PED_AMMO_BY_TYPE(me, g.type) : 0;
        if (g.kind <= 1) g.fit = weapons::nocatFitOf(me, w);
        blade = blade || g.kind == 2;
        s.guns.push_back(g);
    }
    s.known = true, s.knife = !blade;
    g_stash = s;
    writeStash();
    for (const int kind : {0, 1}) if (std::any_of(s.guns.begin(), s.guns.end(), [&](const Own& g) { return g.kind == kind; }) && !weapons::nocatClear(me, kind)) { util::log("survive: your %s couldn't be put away", kind ? "handguns" : "long guns"); return false; }
    return true;
}
bool startGuns() {  // worker fiber: the pistol and a knife
    const Ped me = game::me();
    for (const int kind : {0, 1}) weapons::nocatClear(me, kind);
    g_guns.clear();
    if (!weapons::nocatCarry(me, kGuns[0].hash)) return false;
    g_guns.push_back({0});
    if (g_stash.knife) weapons::nocatCarry(me, kKnife);
    weapons::equip(me, kGuns[0].hash);
    setAmmo(me, {{kGuns[0].hash, kGuns[0].ammo}}, true, 20);  // it brings its own full magazine along
    return true;
}
bool giveGun(int gun) {  // worker fiber: a third long gun takes the place of the one in your hands
    const Ped me = game::me();
    std::vector<Mode> keep;
    std::vector<int> longs;
    for (const Mode& m : g_guns) if (weapons::nocatKindOf(kGuns[m.gun].hash) == 0) longs.push_back(m.gun);
    const bool isLong = weapons::nocatKindOf(kGuns[gun].hash) == 0;
    std::vector<std::pair<uint32_t, int>> rounds;
    if (isLong && longs.size() >= 2) {
        const uint32_t held = engine::weapon::held(toHandle(me));
        int out = longs[0];
        for (const int g : longs) if (kGuns[g].hash == held) out = g;
        for (const int g : longs) if (g != out) {
            const uint32_t type = WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON(me, kGuns[g].hash);
            rounds.push_back({kGuns[g].hash, type ? WEAPON::GET_PED_AMMO_BY_TYPE(me, type) : kGuns[g].ammo});
        }
        g_guns.erase(std::remove_if(g_guns.begin(), g_guns.end(), [&](const Mode& m) { return m.gun == out; }), g_guns.end());
        weapons::nocatClear(me, 0);
        for (const int g : longs) if (g != out) weapons::nocatCarry(me, kGuns[g].hash);
    }
    if (!weapons::nocatCarry(me, kGuns[gun].hash)) return false;
    if (!hasGun(gun)) g_guns.push_back({gun});
    rounds.push_back({kGuns[gun].hash, kGuns[gun].ammo});
    weapons::equip(me, kGuns[gun].hash);
    setAmmo(me, rounds, true);
    return true;
}
bool ammoFull(const Ped& me) {
    for (const Mode& m : g_guns) if (const uint32_t type = WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON(me, kGuns[m.gun].hash); type && WEAPON::GET_PED_AMMO_BY_TYPE(me, type) < kGuns[m.gun].ammo) return false;
    return true;
}
void fillAll(const Ped& me) { std::vector<std::pair<uint32_t, int>> want; for (const Mode& m : g_guns) want.push_back({kGuns[m.gun].hash, kGuns[m.gun].ammo}); setAmmo(me, want, false); }

// Everything of the run off you, everything of yours on you again. Worker fiber. false: something is still missing (it's tried again).
bool gunsBack(const Ped& p) {
    if (!g_stash.known) return true;
    if (!game::exists(p)) return false;
    const bool ours = g_stash.session == util::gameSessionId();
    std::vector<uint32_t> now = weapons::carriedList(p);
    if (ours) {
        for (const int kind : {0, 1}) {
            const bool strange = std::any_of(now.begin(), now.end(), [&](uint32_t w) { return weapons::nocatKindOf(w) == kind && std::none_of(g_stash.guns.begin(), g_stash.guns.end(), [&](const Own& g) { return g.w == w; }); });
            const bool lit = std::any_of(g_guns.begin(), g_guns.end(), [&](const Mode& m) { return weapons::nocatKindOf(kGuns[m.gun].hash) == kind; });  // the run's own, or one like yours
            if (strange || lit) weapons::nocatClear(p, kind);
        }
        if (g_stash.knife) weapons::nocatClear(p, 2);
    }
    now = weapons::carriedList(p);
    int gone_ = 0, parts = 0;
    for (const Own& g : g_stash.guns) {
        if (onBody(now, g.w)) { if (ours && !g.fit.empty()) parts += weapons::nocatRefit(p, g.fit); continue; }
        if (!ours) {  // another start of the game: only into a free place, nothing is taken off you
            int n = 0;
            for (const uint32_t w : now) n += weapons::nocatKindOf(w) == g.kind;
            if (n >= (g.kind <= 1 ? 2 : 1)) continue;
        }
        if (!weapons::nocatCarry(p, g.w)) { ++gone_; continue; }
        if (!g.fit.empty()) parts += weapons::nocatRefit(p, g.fit);
        now = weapons::carriedList(p);
    }
    std::vector<std::pair<uint32_t, int>> rounds;
    for (const Own& g : g_stash.guns) if (g.kind != 2) rounds.push_back({g.w, g.ammo});
    setAmmo(p, rounds, ours);
    if (p == game::me()) {
        if (g_stash.hand && onBody(now, g_stash.hand)) weapons::equip(p, g_stash.hand);
        else if (const uint32_t fists = WEAPON::_GET_DEFAULT_UNARMED_WEAPON_HASH(p)) WEAPON::SET_CURRENT_PED_WEAPON(p, fists, TRUE, 0, FALSE, FALSE, 0);
    }
    util::log("survive: your guns: %zu of %zu back, %d parts not taken", g_stash.guns.size() - size_t(gone_), g_stash.guns.size(), parts);
    g_guns.clear();
    if (gone_) return false;
    forgetStash();
    return true;
}
