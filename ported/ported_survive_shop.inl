// Zombie City Survival: what you buy, and what they drop. Included by ported_survive.cpp.

std::string placeName(const Place& p) {
    switch (p.kind) {
    case kGunWall: return kGuns[p.what].name;
    case kAmmoBox: return "Ammo";
    case kArmourBox: return "Armour";
    case kCrate: return "Random Crate";
    case kRounds: return "Heavy Rounds";
    default: return kPerkList[p.what].name;
    }
}
std::string placeText(const Place& p) {
    switch (p.kind) {
    case kGunWall: return hasGun(p.what) ? "More rounds for it" : "";
    case kAmmoBox: return "Fills every gun you carry";
    case kArmourBox: return "Takes most of each blow";
    case kCrate: return "One gun out of the box, you never know which";
    case kRounds: return util::fmt("Every shot does more. You have %d of %d", g_rounds, kSharpMost);
    default: return kPerkList[p.what].text;
    }
}
int priceOf(const Place& p) {
    switch (p.kind) {
    case kGunWall: return int(float(kGuns[p.what].price) * priceShare(p) / 10.f + 0.5f) * 10;
    case kAmmoBox: return kAmmoPrice;
    case kArmourBox: return kArmourPrice;
    case kCrate: return kCratePrice;
    case kRounds: return kRoundsPrice * (g_rounds + 1);
    default: return kPerkList[p.what].price;
    }
}
std::string priceText(const Place& p) { return p.kind == kPerkSpot && g_perk[p.what] ? "Yours" : p.kind == kRounds && g_rounds >= kSharpMost ? "Yours" : thousands(priceOf(p)); }
const char* whyNot(const Place& p) {  // nullptr: you can have it
    const Ped me = game::me();
    if (g_buying) return "One moment";
    if (p.kind == kPerkSpot && p.what == kWind && g_windUsed) return "Only once in a run";
    if (p.kind == kPerkSpot && g_perk[p.what]) return "You have it";
    if (p.kind == kRounds && g_rounds >= kSharpMost) return "You have all of it";
    if (p.kind == kArmourBox && g_armour >= kArmourMost - 1.f) return "You wear it already";
    if (p.kind == kAmmoBox && ammoFull(me)) return "All full";
    if (p.kind == kGunWall && hasGun(p.what)) if (const uint32_t type = WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON(me, kGuns[p.what].hash); type && WEAPON::GET_PED_AMMO_BY_TYPE(me, type) >= kGuns[p.what].ammo) return "All full";
    return g_points < priceOf(p) ? kTooDear : nullptr;
}
void perkOn(int which) {
    const Ped me = game::me();
    g_perk[which] = true;
    if (which == kThick) g_hp = healthMost();
    if (which == kHands && !g_handsHeld) g_handsHeld = true, g_handsWas = yes(PED::GET_PED_CONFIG_FLAG(me, 424)), PED::SET_PED_CONFIG_FLAG(me, 424, TRUE);
    if (which == kBreath && !g_breathHeld && game::nativeOk(0xA65F76A47DA0922Aull)) g_breathHeld = true, g_breathWas = PED::_GET_STAMINA_DEPLETION_MULTIPLIER(me), PED::_SET_STAMINA_DEPLETION_MULTIPLIER(me, g_breathWas * 0.3f);
}
void perksOff(const Ped& p) {
    if (std::exchange(g_handsHeld, false) && game::exists(p)) PED::SET_PED_CONFIG_FLAG(p, 424, g_handsWas ? TRUE : FALSE);
    if (std::exchange(g_breathHeld, false) && game::exists(p)) PED::_SET_STAMINA_DEPLETION_MULTIPLIER(p, g_breathWas);
    std::fill(std::begin(g_perk), std::end(g_perk), false);
}
bool giveSoon(int gun, int paid) {
    g_buying = true;
    const uint32_t epoch = g_epoch;
    if (jobs::post("A gun", [gun, paid, epoch] {
            if (epoch == g_epoch && !giveGun(gun)) g_points += paid, util::notify("%s couldn't be handed out. You have your points back", kGuns[gun].name);
            g_buying = false;
        })) return true;
    g_buying = false;
    return false;
}
void buy(int at) {
    const Place p = g_places[size_t(at)];
    if (whyNot(p)) return;
    const int price = priceOf(p);
    const Ped me = game::me();
    g_points -= price;
    ++g_run.bought;
    switch (p.kind) {
    case kGunWall:
        if (hasGun(p.what)) setAmmo(me, {{kGuns[p.what].hash, kGuns[p.what].ammo}}, false);
        else if (!giveSoon(p.what, price)) g_points += price;
        break;
    case kAmmoBox: fillAll(me); break;
    case kArmourBox: g_armour = kArmourMost; break;
    case kCrate: g_spinFrom = util::now(), g_buying = true; break;
    case kRounds: ++g_rounds; break;
    default: perkOn(p.what);
    }
}
void crateTick(double now) {  // the names run past, slower and slower; then it's one of them
    if (g_spinFrom <= 0) return;
    static double s_next = 0;
    static int s_gun = 0;
    const double t = now - g_spinFrom;
    std::vector<int> in;
    for (int i = 0; i < int(std::size(kGuns)); ++i) if (kGuns[i].crate && !hasGun(i)) in.push_back(i);
    if (in.empty()) { g_spinFrom = 0, g_buying = false, g_spin.clear(), g_points += kCratePrice; return; }
    if (now >= s_next || s_next - now > 1.0 || !onList(in, s_gun)) {
        s_next = now + 0.06 + 0.07 * t;
        int one = in[size_t(rand()) % in.size()];
        if (one == s_gun && in.size() > 1) one = in[(size_t(std::find(in.begin(), in.end(), one) - in.begin()) + 1) % in.size()];
        s_gun = one, g_spin = kGuns[one].name;
    }
    if (t < 2.6) return;
    g_spinFrom = 0;
    big(kGuns[s_gun].name, "", 1.8);
    g_spin.clear();
    if (!giveSoon(s_gun, kCratePrice)) g_points += kCratePrice;
}
void shopTick(double now, const Ped& me) {
    crateTick(now);
    const Vector3 you = game::coords(me);
    static double s_near = 0, s_look = 0;
    static size_t s_turn = 0;
    if (now >= s_look || s_look - now > 1.0) {  // one after the other: is it in sight?
        s_look = now + 0.04;
        for (size_t i = 0; i < g_places.size(); ++i) {
            if (++s_turn >= g_places.size()) s_turn = 0;
            Place& p = g_places[s_turn];
            const float d = flat(p.mark, you);
            if (d > kLabelFar + 3.f) { p.seen = false; continue; }
            p.seen = visible(game::vec(p.mark.x, p.mark.y, p.mark.z - 1.f));
            break;
        }
    }
    if (now >= s_near || s_near - now > 1.0) {
        s_near = now + 0.08;
        int best = -1;
        float least = 2.3f;
        for (size_t i = 0; i < g_places.size(); ++i) {
            const Place& p = g_places[i];
            const float d = std::min(flat(p.mark, you), flat(p.stand, you) + 0.4f);
            if (d < least && std::fabs(p.mark.z - you.z) < 2.f) least = d, best = int(i);
        }
        if (best != g_near) g_near = best, g_held = 0.f, g_mustLift = true;
    }
    if (g_near < 0 || g_near >= int(g_places.size()) || ui::isOpen() || whyNot(g_places[size_t(g_near)])) { gameprompt::gone(), g_gameDraws = false; g_held = 0.f; if (std::exchange(g_padKept, false)) pads::nocatWorldPad(0); g_mustLift = g_mustLift || g_near >= 0; if (!keyDown(kBuy)) g_mustLift = false; return; }
    g_padKept = true;
    pads::nocatWorldPad(0x4000u), pads::blockKey('E');  // here the button buys and does nothing else
    const bool down = keyDown(kBuy);
    if (!down) g_mustLift = false;
    const gameprompt::Answer game_ = gameprompt::hold(now, "Buy for " + priceText(g_places[size_t(g_near)]), down && !g_mustLift, 0.45f);  // the game's own, where it is there
    g_gameDraws = game_ != gameprompt::kOurs;
    if (g_gameDraws) {
        g_held = 0.f;
        if (game_ == gameprompt::kDone) g_mustLift = true, buy(g_near);
        return;
    }
    if (!down) g_held = 0.f;
    if (!down || g_mustLift) return;
    g_held += float(std::clamp(now - g_was, 0.0, 0.1)) / 0.45f;
    if (g_held < 1.f) return;
    g_held = 0.f, g_mustLift = true;
    buy(g_near);
}

// ---- what they drop ----
void put(int what, const Vector3& at) { if (g_lying.size() < 6) g_lying.push_back({what, at, util::now() + kDropStays}); }
void drop(const Vector3& at) {
    ++g_sinceDrop;
    if (g_dropped >= kDropMost || rnd(0.f, 1.f) > kDropChance + 0.0015f * float(g_sinceDrop) || !cellNear(at)) return;
    ++g_dropped, g_sinceDrop = 0;
    put(std::min(kDrops - 1, int(rnd(0.f, float(kDrops)))), at);
}
void take(int what) {
    const double now = util::now();
    if (what == kFull) fillAll(game::me());
    else if (what == kClear) g_clearing = true, gain(kForClear);
    else g_until[what] = std::max(now, g_until[what]) + kDropList[what].seconds;
    big(kDropList[what].name, "", 1.8);
    ++g_run.taken;
}
void dropTick(double now, const Vector3& you) {
    for (size_t i = g_lying.size(); i-- > 0;) {
        const Lying l = g_lying[i];
        const bool here = flat(l.at, you) < 1.5f && std::fabs(l.at.z + 1.f - you.z) < 2.f;
        if (!here && now < l.until) continue;
        g_lying.erase(g_lying.begin() + long(i));
        if (here) take(l.what);
    }
}
