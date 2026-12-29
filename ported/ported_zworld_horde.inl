// Zombie World: what happens now and then. Included by ported_zworld.cpp. A horde passes: the ones far off and out of sight gather at one end of a road and
// walk to where something was loud, or by you. Nobody announces it, and they are the same zombies: never more of them than you set. Behind it, long quiet.
void recountAs(Dead& z, bool horde) { z.horde = horde; if (horde) z.herd = kHordeHerd; else z.herd = ++g_herd; }
bool calmMoment(const Ped& me) {  // you're simply there: no menu, no camera of its own, no flight, no fall
    return !ui::isOpen() && !freecam::active() && !noclip::active() && !spooner::active() && !loading() && !teleport::busy() && !g_you.down && !g_you.room && !yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) &&
           yes(CAM::IS_GAMEPLAY_CAM_RENDERING()) && !phoneOut(me) && ENTITY::GET_ENTITY_SPEED(game::mover()) < 20.f;
}
void hordeEnd(double now) {
    if (!g_horde.on) return;
    int left = 0;
    for (Dead& z : g_z) if (z.horde) ++left, recountAs(z, false);
    util::log("zworld: the horde has passed: %d were left of %d", left, g_horde.size);
    g_horde.on = g_horde.walking = false;
    g_horde.last = now;
    g_horde.next = now + rnd(480.f, 900.f);
    g_horde.loud = 0;
}
bool hordeStart(double now, const Ped& me) {
    if (!calmMoment(me) && !g_testing) return false;
    const float yaw = lookYaw() + rnd(1.2f, 5.08f);  // from a side or from behind
    Vector3 from;
    if (g_city ? !citySpot(g_you.at, 75.f, 125.f, &from) : !lane(g_you.at, yaw, rnd(88.f, 112.f), 0.f, &from)) return false;
    if (flat(from, g_you.at) < 75.f || flat(from, g_you.at) > 125.f || roomOf(from) || visible(from)) return false;
    Horde h;
    h.on = true, h.from = from, h.until = now + 25.0, h.next = now, h.last = now;
    h.want = std::clamp(budget() / 3 + rand() % 5 - 2, 6, 16);
    h.heavy = rnd(0.f, 1.f) < 0.4f;
    const bool called = now - g_horde.loudAt < 90.0 && flat(g_horde.noise, g_you.at) < 120.f;
    h.to = called ? g_horde.noise : ring(g_you.at, 10.f, 22.f);
    g_horde = h;
    util::log("zworld: a horde gathers %.0f m away, %d of them, %s", flat(from, g_you.at), h.want, called ? "drawn by a noise" : "passing by");
    return true;
}
void heavy(Dead& z) {  // no giant: one that takes more, and whose blow puts you on the ground
    const int most = ENTITY::GET_ENTITY_MAX_HEALTH(z.p, FALSE);
    if (most <= 0 || most > 5000) return;
    ENTITY::SET_ENTITY_MAX_HEALTH(z.p, most * 4);
    ENTITY::SET_ENTITY_HEALTH(z.p, most * 4, Entity{}, FALSE, FALSE);
    z.heavy = true, z.runner = false;
}
void blow(const Dead& z) {  // a heavy one has hit you
    constexpr uint64_t kLimp = 0x54B629567F80CD9Aull;  // _REQUEST_RAGDOLL_FOR_PED, as Ragdoll Now asks for it (extras_player.cpp)
    if (!z.heavy || g_you.car || player::state().noRagdoll || player::state().god || !game::nativeOk(kLimp)) return;
    alignas(16) uint32_t ask[32] = {0x4349E22Bu, 1000, 2000};
    vh::invoke<BOOL>(kLimp, game::me(), ask);
}
void hordeTick(double now, const Ped& me) {
    Horde& h = g_horde;
    if (h.next <= 0) h.next = now + rnd(300.f, 720.f), h.last = now;
    if (!h.on) {
        if (now < h.next || (now < h.retry && h.retry - now < 10.0)) return;
        h.retry = now + 5.0;
        if (living() < budget() / 2) return;
        hordeStart(now, me);
        return;
    }
    if (now < h.retry && h.retry - now < 2.0) return;
    h.retry = now + 0.25;
    if (!h.walking) {  // one after the other, from where nobody looks to where nobody looks
        Dead* one = nullptr;
        float most = 55.f;
        for (Dead& z : g_z) {
            if (z.horde || z.down || z.room || z.mind != kIdle || !game::exists(z.p)) continue;
            const Vector3 at = game::coords(z.p);
            if (const float d = flat(at, g_you.at); d > most && !visible(at)) most = d, one = &z;
        }
        Vector3 at;
        if (one && h.size < h.want) {
            const float a = rnd(0.f, 6.28f), r = rnd(1.5f, 9.f);
            float z = 0;
            at = game::vec(h.from.x + std::cos(a) * r, h.from.y + std::sin(a) * r, h.from.z + 2.f);
            if (Vector3 s; g_city && citySpot(h.from, 0.f, 24.f, &s)) at = game::vec(s.x + rnd(-0.8f, 0.8f), s.y + rnd(-0.8f, 0.8f), s.z + 2.f);
            if ((g_city ? zp::floor(at.x, at.y, &z) : floorUnder(at, &z)) && (at.z = z, flat(at, g_you.at) > 65.f) && !roomOf(at) && !visible(at)) {
                ENTITY::SET_ENTITY_COORDS_NO_OFFSET(one->p, game::vec(at.x, at.y, at.z + 1.f), FALSE, FALSE, FALSE, 0.f);
                recountAs(*one, true);
                if (h.heavy && std::none_of(g_z.begin(), g_z.end(), [](const Dead& o) { return o.heavy && !o.down; })) heavy(*one);
                h.heavy = false;
                rest(*one, now, 3.0);
                ++h.size;
            }
        }
        if (h.size < h.want && now < h.until) return;
        if (h.size < 4) { util::log("zworld: no horde: only %d could gather", h.size); for (Dead& z : g_z) if (z.horde) recountAs(z, false); h.on = false, h.next = now + 60.0; return; }
        h.walking = true, h.until = now + 300.0;
        util::log("zworld: the horde of %d sets out", h.size);
        for (Dead& z : g_z) if (z.horde) leg(z, game::coords(z.p), now);
        return;
    }
    int left = 0;
    for (const Dead& z : g_z) left += z.horde && !z.down && game::exists(z.p);
    if (!left || now > h.until) hordeEnd(now);
}

// ---- a survivor you walk up to ----
void followBack() {
    for (const Ped& p : g_follow) if (game::exists(p) && bodyguards::isBodyguard(p)) bodyguards::nocatDrop(toHandle(p));
    g_follow.clear();
}
// Who sees you within six metres comes along, in the middle of a fight too. nullptr: comes now; else why not.
const char* staysWhy(const Ped& p) {
    if (!game::exists(p) || dead(p)) return "dead or gone";
    if (g_you.down) return "you are down";
    const Vector3 at = game::coords(p), you = game::coords(game::me());
    if (game::dist(at, you) > 6.f || std::fabs(at.z - you.z) > 3.f) return "too far";
    if (g_you.car && ENTITY::GET_ENTITY_SPEED(game::mover()) > 3.f) return "you drive past";
    if (g_follow.size() >= 2) return "two are with you already";
    if (!clearWay(game::vec(at.x, at.y, at.z + 0.6f), game::vec(you.x, you.y, you.z + 0.6f)) && !g_you.car) return "something is in between";
    return nullptr;
}
void meetTick(double now, const Ped& me) {
    static double s_next = 0;
    if (now < s_next && s_next - now < 2.0) return;
    s_next = now + 0.3;
    g_follow.erase(std::remove_if(g_follow.begin(), g_follow.end(), [](const Ped& p) { return !game::exists(p) || dead(p) || !bodyguards::isBodyguard(p); }), g_follow.end());  // sent away in the menu, or fallen
    (void)me;
    for (size_t i = 0; i < g_surv_.size(); ++i) {
        Survivor& s = g_surv_[i];
        if (s.down || (now < s.full && s.full - now < 20.0) || staysWhy(s.p)) continue;
        const Ped p = s.p;
        const int team = nocat::feud::teamOf(p);
        if (team >= 0) nocat::feud::leave(p, team);  // out of the fight, whoever's it was
        if (!bodyguards::nocatEnlist(toHandle(p))) {  // you have seven already
            nocat::feud::join(p, nocat::feud::kZombies, 1, true);
            s.full = now + 10.0;
            continue;
        }
        g_surv_.erase(g_surv_.begin() + long(i));
        g_follow.push_back(p);
        util::log("zworld: a survivor comes with you");
        return;
    }
}
// Your bodyguards know them: those after you close by are foes. (Zombies don't fight the way the game understands it, so guards wouldn't see it.)
void guardsTick(double now) {
    static double s_next = 0;
    if (now < s_next && s_next - now < 3.0) return;
    s_next = now + 1.0;
    for (const Survivor& s : g_surv_) hushFolk(s.p);
    for (const engine::Handle& g : bodyguards::nocatGuards()) { Ped p; p.a = g.a, p.b = g.b; hushFolk(p); }
    int n = 0;
    for (const Dead& z : g_z) if (!z.down && z.mind == kChase && game::exists(z.p) && flat(game::coords(z.p), g_you.at) < 16.f && ++n <= 4) bodyguards::nocatFoe(toHandle(z.p));
}

// ---- the hint, once, a few seconds after the loading screen ----
double g_hintAt = 0;
void hintDraw(double now) {
    if (g_hintAt <= 0 || now < g_hintAt) return;
    const float t = float(now - g_hintAt);
    if (t > 6.f || g_state != kOn || ui::isOpen()) { g_hintAt = 0; return; }
    if (ui::hidden()) return;
    static std::string s_how;
    static double s_at = 0;
    if (s_at != g_hintAt) {
        s_at = g_hintAt;
        std::string combo = ui::padComboName(ui::padCombo(ui::Hotkey::Menu));
        if (const size_t at = combo.rfind(" + Up"); at != std::string::npos) combo.replace(at, 5, " + D-Pad Up");
        s_how = "To end it: " + (ui::usingPad() ? combo : ui::keyName(ui::hotkey(ui::Hotkey::Menu))) + ", then End Zombie World";
    }
    const float a = std::clamp(std::min(t / 0.5f, (6.f - t) / 0.8f), 0.f, 1.f);
    const auto c = [a](uint32_t rgb) { return rgb << 8 | uint32_t(a * 255.f); };
    ui::nocatFace(0, "Stay quiet. They hear shots, engines and running", 0.5f, 0.880f, 0.0225f, c(0xECEAE6), 1);
    ui::nocatFace(0, s_how, 0.5f, 0.912f, 0.0195f, c(0xA9A8A5), 1);
}
