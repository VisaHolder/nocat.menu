// Damage Types, the flags on you, Your Melee Damage, Explosive Melee's blast, your partner, Focus When Aiming. Included by ported_fight.cpp.

// ---- Damage Types ----
// The game keeps one flag per kind of damage on a person. SET_ENTITY_PROOFS takes them as a bit mask, GET_ENTITY_PROOFS reads it back. The flag for
// "nothing damages this one" isn't in that mask, so God Mode and these rows never undo each other. Damage You Take is the game's own number for a
// person: a hit from anyone who isn't a player is multiplied by it.
struct ProofRow { const char* row; const char* help; uint32_t bit; bool on; };
ProofRow g_proofs[] = {
    {"Bulletproof", "Bullets don't hurt you.", 0x01, false},
    {"Explosion-Proof", "Explosions don't hurt you.", 0x04, false},
    {"Projectile-Proof", "Rockets, grenades and thrown weapons don't hurt you when they hit you. Their blast still does.", 0x80, false},
    {"Fireproof", "Fire doesn't hurt you.", 0x02, false},
    {"Melee-Proof", "Punches, kicks and melee weapons don't hurt you.", 0x10, false},
    {"Crash-Proof", "Crashes and being hit by a car don't hurt you.", 0x08, false},
};
constexpr uint32_t kBlastProof = 0x04, kAllProofs = 0x9F, kGuardOnly = 0x60;
constexpr float kFallSpeed = 6.f;  // m/s down: more than a normal jump's landing
constexpr double kLanding = 1.25;  // seconds after the last of the fall
bool g_noFall = false;
float g_take = 1.f;
Ped g_body;           // whose proofs and number are changed
uint32_t g_bits = 0;  // the proofs these rows gave them (one they already had is the game's)
bool g_taking = false;
float g_takeOwn = 1.f, g_takeSet = 1.f;
double g_fallUntil = 0, g_nextDamage = 0, g_blastSafe = 0;  // g_blastSafe: Explosive Melee keeps you explosion-proof until then
Ped g_falling;

bool haveProofs() { return game::nativeOk(0x05EF7715930F2528ull) && game::nativeOk(0x9076F4470511F663ull); }
bool haveTake() { return game::nativeOk(0xD60941296D371535ull) && game::nativeOk(0x46EC379F8C4906F8ull); }
// false: Super Strength makes you proof against everything for a moment and puts back what it read before. Changing it now would be lost: ask again
bool proofs(const Ped& p, uint32_t want) {
    if ((!want && !g_bits) || !haveProofs()) return true;
    const uint32_t cur = ENTITY::GET_ENTITY_PROOFS(p);
    if ((cur & kGuardOnly) || ((cur & kAllProofs) == kAllProofs && (g_bits & kAllProofs) != kAllProofs)) return false;
    const uint32_t next = (cur & ~(g_bits & ~want)) | want;
    g_bits = (g_bits & want) | (want & ~cur);
    if (next != cur) ENTITY::SET_ENTITY_PROOFS(p, int(next), FALSE);
    return true;
}
void take(const Ped& p, float times) {  // a number the game sets itself in the meantime is its own from then on
    const bool want = times < 0.999f;
    if ((!want && !g_taking) || !haveTake()) return;
    const float cur = vh::invoke<float>(0xD60941296D371535ull, p);
    if (!g_taking || std::fabs(cur - g_takeSet) > 0.001f) g_takeOwn = cur;
    g_taking = want;
    g_takeSet = g_takeOwn * times;
    if (std::fabs(cur - g_takeSet) > 0.001f) vh::invoke<void>(0x46EC379F8C4906F8ull, p, g_takeSet);
}
void fallShield(const Ped& p, bool on) {
    if (!on && (player::state().god || noclip::active())) return;  // theirs from here
    ENTITY::SET_ENTITY_INVINCIBLE(p, on ? TRUE : FALSE);
    ENTITY::SET_ENTITY_CAN_BE_DAMAGED(p, on ? FALSE : TRUE);
}
// A fall is: off the ground and going down fast. The shield is set every frame of it
void fallTick(const Ped& p, double now) {
    if (g_noFall && yes(ENTITY::IS_ENTITY_IN_AIR(p)) && !game::vehicle().valid() && !noclip::active() && velocityOf(p).z < -kFallSpeed) g_fallUntil = now + kLanding, g_falling = p;
    if (g_fallUntil <= 0) return;
    const bool falling = g_noFall && now < g_fallUntil;
    if (!falling) g_fallUntil = 0;
    fallShield(p, falling);
}
uint32_t wantedProofs(double now) {
    uint32_t want = now < g_blastSafe ? kBlastProof : 0u;
    for (const ProofRow& p : g_proofs) want |= p.on ? p.bit : 0u;
    return want;
}
void damageBack(bool later = false) {  // later: the tick goes on, so what Super Strength holds right now is taken off when it lets go
    if (g_fallUntil > 0 && game::exists(g_falling)) fallShield(g_falling, false);
    g_fallUntil = 0;
    if (game::exists(g_body)) {
        take(g_body, 1.f);
        if (!proofs(g_body, 0) && later) {
            g_blastSafe = g_nextDamage = 0;
            return;
        }
    }
    g_body = Ped{};
    g_bits = 0;
    g_taking = false;
    g_blastSafe = g_nextDamage = 0;
}
void damageTick(double now, const Ped& me) {
    if (g_body.valid() && !(g_body == me)) damageBack();
    if (g_fallUntil > 0 && !(g_falling == me)) {
        if (game::exists(g_falling)) fallShield(g_falling, false);
        g_fallUntil = 0;
    }
    if (g_noFall || g_fallUntil > 0) fallTick(me, now);
    if (now < g_nextDamage && g_nextDamage - now < 2.0) return;
    const uint32_t want = wantedProofs(now);
    if (!want && g_take > 0.999f && !g_bits && !g_taking) return;
    g_body = me;
    take(me, g_take);
    g_nextDamage = now + (proofs(me, want) ? 1.0 : 0.25);  // again and again, in case the game's scripts reset them
    if (now < g_blastSafe) g_nextDamage = std::min(g_nextDamage, g_blastSafe + 0.05);
}

// ---- Explosive Melee: called by Super Punch's own hit test (sandbox.cpp) ----
bool g_blast = false;
double g_lastBlast = -10;
bool blastProof(const Ped& me, double now) {  // false: the game didn't take it
    if (g_body.valid() && !(g_body == me)) damageBack();
    g_blastSafe = now + 3.0;
    g_body = me;
    proofs(me, wantedProofs(now));
    g_nextDamage = 0;
    return (ENTITY::GET_ENTITY_PROOFS(me) & kBlastProof) != 0;
}

// ---- Your Melee Damage ----
// A person has a number for each kind of damage they deal, 1.0 at first, and the game multiplies their hits by it. Kind 2 is a melee hit: hand, foot,
// melee weapon or a gun's butt.
constexpr uint64_t kGetDealt = 0xF5F81D30CBD8EC18ull, kSetDealt = 0x382010F8E2E729CBull;  // (ped, kind), (ped, kind, number)
constexpr int kMeleeKind = 2;
float g_meleeBy = 1.f, g_meleeOwn = 1.f, g_meleeSet = 1.f;
Ped g_meleePed;
double g_nextMelee = 0;
bool haveDealt() { return game::nativeOk(kGetDealt) && game::nativeOk(kSetDealt); }
float meleeDealt(const Ped& p) { return vh::invoke<float>(kGetDealt, p, kMeleeKind); }
bool sameDealt(float a, float b) { return std::fabs(a - b) < 0.001f; }
void meleeBack() {  // unless the game wrote its own since
    if (game::exists(g_meleePed) && sameDealt(meleeDealt(g_meleePed), g_meleeSet)) vh::invoke<void>(kSetDealt, g_meleePed, kMeleeKind, g_meleeOwn);
    g_meleePed = Ped{};
}
void meleeTick(double now, const Ped& me) {
    if (g_meleeBy <= 1.f && !g_meleePed.valid()) return;
    if (now < g_nextMelee && g_nextMelee - now < 1.0) return;
    g_nextMelee = now + 0.5;
    if (!haveDealt()) return;
    if (g_meleePed.valid() && (g_meleeBy <= 1.f || !(g_meleePed == me))) meleeBack();
    if (g_meleeBy <= 1.f) return;
    const float cur = meleeDealt(me);
    if (!(cur > 0.f && cur < 1000.f)) return;
    if (!g_meleePed.valid() || !sameDealt(cur, g_meleeSet)) g_meleeOwn = cur;  // the game's own, now or anew
    const float want = g_meleeOwn * g_meleeBy;
    if (!sameDealt(cur, want)) vh::invoke<void>(kSetDealt, me, kMeleeKind, want);
    g_meleePed = me;
    g_meleeSet = meleeDealt(me);
}

// ---- the game's own flags, held on you ----
// Every number is this build's. A flag is read before it's set: one that's right already is the game's and left alone, one these rows changed goes
// back when no row wants it any more or you become someone else.
bool g_unflinch = false, g_noKnockout = false, g_keepHat = false, g_stealth = false, g_keepOut = false, g_fast = false;
struct Held {
    int flag;
    bool want;            // what the rows hold it at
    const bool* rows[2];  // whose it is
    bool ours;            // it was the other way: that's what goes back
};
Held g_held[] = {
    {26, true, {&g_unflinch}, false},                  // DisableMeleeHitReactions
    {47, true, {&g_unflinch}, false},                  // PedIgnoresAnimInterruptEvents
    {59, true, {&g_unflinch}, false},                  // DisableExplosionReactions
    {198, false, {&g_unflinch}, false},                // StopWeaponFiringOnImpact
    {209, true, {&g_unflinch}, false},                 // NoCriticalHits
    {210, true, {&g_unflinch}, false},                 // UpperBodyDamageAnimsOnly
    {227, true, {&g_unflinch}, false},                 // BlockEventMotivationImpacts
    {272, true, {&g_unflinch}, false},                 // DisableLethalMeleeActions
    {273, true, {&g_unflinch}, false},                 // DisableAllMeleeTakedowns
    {317, true, {&g_unflinch}, false},                 // DisableFatallyWoundedBehaviour
    {242, true, {&g_unflinch, &g_noKnockout}, false},  // DisableMeleeKnockout
    {310, false, {&g_unflinch, &g_keepHat}, false},    // CanLosePropsOnDamage
    {123, true, {&g_stealth}, false},                  // RequestStealthMovement
    {108, true, {&g_keepOut}, false},                  // DisablePlayerAutoHolster
    {424, true, {&g_fast}, false},                     // DisableReloadMultiplier
};
Ped g_flagged;
double g_nextFlags = 0;
bool haveFlags() { return base() && game::nativeOk(0x376D4AEC811ACEE7ull) && game::nativeOk(0x40BE3B9CE6EC01B3ull); }
bool wanted(const Held& h) {
    for (const bool* row : h.rows) if (row && *row) return true;
    return false;
}
void hold(const Ped& p, bool letGo_) {
    for (Held& h : g_held) {
        const bool want = !letGo_ && wanted(h);
        if (!want && !h.ours) continue;
        const bool there = yes(PED::GET_PED_CONFIG_FLAG(p, h.flag)) == h.want;
        if (want && !there) {
            PED::SET_PED_CONFIG_FLAG(p, h.flag, h.want ? TRUE : FALSE);
            h.ours = true;
        } else if (!want) {
            if (there) PED::SET_PED_CONFIG_FLAG(p, h.flag, h.want ? FALSE : TRUE);  // else the game has changed it since
            h.ours = false;
        }
    }
}
void flagsBack() {
    if (game::exists(g_flagged)) hold(g_flagged, true);
    for (Held& h : g_held) h.ours = false;
    g_flagged = Ped{};
    g_nextFlags = 0;
}
void flagsTick(double now, const Ped& me) {
    if (g_flagged.valid() && !(g_flagged == me)) flagsBack();
    if (now < g_nextFlags && g_nextFlags - now < 1.0) return;
    g_nextFlags = now + 0.5;
    const bool any = std::any_of(std::begin(g_held), std::end(g_held), wanted);
    if ((!any && !g_flagged.valid()) || !haveFlags()) return;
    g_flagged = me;
    hold(me, false);
    if (!any) g_flagged = Ped{};
}

// ---- your partner: whichever of Jason and Lucia you aren't ----
bool g_partnerSafe = false;
Ped g_partner;  // the body it's on
double g_nextPartner = 0;
void partnerBack() {
    const bool godModes = g_partner == game::me() && player::state().god;  // you're them now, and God Mode has you
    if (game::exists(g_partner) && !godModes) engine::entity::setInvincible(toHandle(g_partner), false);
    g_partner = Ped{};
    g_nextPartner = 0;
}
// A step behind them on the floor they stand on, not from above: they may be indoors. In a vehicle you land on the road by them.
void toPartner() {
    const Ped p = otherLead();
    if (!game::exists(p) || !yes(ENTITY::IS_ENTITY_VISIBLE(p))) return util::notify("Your partner isn't around right now");  // hidden: the game has put them away
    teleport::Request r;
    r.to = game::offset(p, 0.f, inCar(p) ? -4.f : -1.5f, -0.7f);  // a ped's root is 1 m above its feet: a small drop
    r.mode = teleport::Mode::Exact;
    r.onSurface = true;
    r.heading = true;
    r.headingRad = game::heading(p);
    r.label = "your partner";
    teleport::go(r);
}
void partnerTick(double now) {
    if (!g_partnerSafe) {
        if (g_partner.valid()) partnerBack();
        return;
    }
    if (now < g_nextPartner && g_nextPartner - now < 2.0) return;
    const Ped p = otherLead();
    if (g_partner.valid() && !(g_partner == p)) partnerBack();
    g_nextPartner = now + 1.0;  // again, in case the game's scripts reset it
    if (!game::exists(p)) return;
    engine::entity::setInvincible(toHandle(p), true);
    g_partner = p;
}

// ---- Focus When Aiming ----
// It asks every quarter second until Focus is on: the game turns down most first tries, at the very moment you start to aim. The game ends Focus when you
// stop aiming. One this started that's still on 1 s later (3 s after the last shot from a vehicle) is ended by switching the ability off and, 0.1 s
// later, on again.
constexpr int kFocusSlot = 0;
constexpr double kFocusRetry = 0.25;
bool g_focus = false;
bool haveFocus() {
    static const bool ok = [] {
        for (const uint64_t n : {0xA062B76B21937A68ull, 0xD4EA5753445EBFF9ull, 0x82569A0F4E9DDC34ull, 0x10FE878A519C8447ull, 0xF06CA07CB9FA3991ull, 0xE4070D404D3F7933ull})
            if (!game::nativeOk(n)) return false;
        return true;
    }();
    return ok;
}
struct AimFocus {
    bool started = false, driving = false;  // the Focus that's on is this row's; it was started in a vehicle
    double aimed = 0, nextTry = 0, backAt = 0;
    Ped off;  // whose ability is off to end their Focus, until backAt
};
AimFocus g_aimFocus;
bool aimingGun(const Ped& p, bool driving) {
    const int pl = game::player();
    if (driving) return yes(PED::IS_PED_SHOOTING(p)) || yes(PED::IS_PED_DOING_DRIVEBY(p)) || yes(PLAYER::IS_PLAYER_FREE_AIMING(pl));
    util::Pad pad{};
    const bool aiming = yes(PLAYER::IS_PLAYER_FREE_AIMING(pl)) || yes(PLAYER::IS_PLAYER_TARGETTING_ANYTHING(pl)) || (util::padFollow(&pad) && pad.leftTrigger > 100);
    return aiming && engine::weapon::isGun(engine::weapon::held(toHandle(p)));
}
void focusBack() {
    if (game::exists(g_aimFocus.off)) PLAYER::_SPECIAL_ABILITY_SET_DISABLED(g_aimFocus.off, kFocusSlot, FALSE);
    g_aimFocus.off = Ped{};
}
void focusTick(double now, const Ped& p) {
    AimFocus& f = g_aimFocus;
    if (f.off.valid()) {
        if (now >= f.backAt || f.backAt - now > 1.0) focusBack();
        return;
    }
    if (!(g_focus || f.started) || !haveFocus()) return;
    const bool driving = inCar(p), on_ = yes(PLAYER::IS_SPECIAL_ABILITY_ACTIVE(p, kFocusSlot));
    if (g_focus && aimingGun(p, driving)) {
        f.aimed = now;
        f.driving = driving;
        if (on_ || (now < f.nextTry && f.nextTry - now < 1.0) || !yes(PLAYER::IS_SPECIAL_ABILITY_ENABLED(p, kFocusSlot))) return;
        f.nextTry = now + kFocusRetry;
        f.started = true;
        PLAYER::_SPECIAL_ABILITY_SET_ACTIVATE(p, kFocusSlot);
    } else if (!on_) {
        f.started = false;  // the game has ended it
    } else if (f.started && now - f.aimed >= (f.driving ? 3.0 : 1.0)) {
        f.started = false;
        f.off = p;
        f.backAt = now + 0.1;
        PLAYER::_SPECIAL_ABILITY_SET_DISABLED(p, kFocusSlot, TRUE);
    }
}
