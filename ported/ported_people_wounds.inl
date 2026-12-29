// Real Wounds. Included by ported_people.cpp.
// Only for shots from a gun of yours, and never for anyone of the story: a hit in the head kills. A hit in the chest, neck or belly can bleed them out, by
// the gun's caliber: they fight on, collapse, then die. An arm or leg can open an artery. Whoever lives limps and can't sprint, and most of those who
// were fighting you back off for a while. A vest stops handgun bullets and pellets. Damage itself isn't changed (Your Bullet Damage does that).
namespace wounds {
enum Gun { kHandgun, kPdw, kRifle, kShotgun };  // the last but one two go through a soft vest
struct Caliber { Gun gun; float chance; int least; bool full; };  // chance a chest hit is fatal, least health it must cost, a full-power rifle
struct Known { Caliber cal; std::vector<uint32_t> guns; };
const std::vector<Known> kCalibers = {
    {{kHandgun, 0.10f, 10, false}, {0x5694B416}},              // .22
    {{kHandgun, 0.20f, 14, false}, {0xA0F6D6A7, 0xB0942FB7, 0x40C2BFB8, 0xB46F4EFE, 0x362C337E, 0x58A6DAA2, 0x5875B5DC, 0x9FCAD864, 0xE685E32F, 0x42A2194A, 0x9B877501, 0xEDDA1BF8, 0x5EA6E528, 0x817F229B, 0x241C85A2, 0x3B209582}},  // .380, .38, 9 mm
    {{kPdw, 0.20f, 14, false}, {0x78F78BAD}},                  // 5.7 mm
    {{kHandgun, 0.35f, 14, false}, {0x63701876, 0x63900E61}},  // .45, .357
    {{kHandgun, 0.50f, 20, false}, {0xA96D4140, 0x796A1F2A, 0x7F0243FE, 0x29EB8AE0}},  // .44, .50 AE
    {{kRifle, 0.75f, 20, false}, {0x1CDD313E, 0x298D4E30, 0xA13BCF8E, 0xB371B958, 0x77080F3E, 0xD1882243, 0x5DD5E66D, 0x01B42DD9}},  // 5.56, 7.62x39
    {{kRifle, 1.00f, 20, true}, {0xD20C3144, 0xCF339C0D, 0xACBF3E81, 0xF2FB85F4, 0xC4E9D4ED, 0x3DB03763, 0x13A8DC79, 0xF6F083A9, 0x2F824957}},  // .308, 6.5, .338, .50 BMG
    {{kShotgun, 0.20f, 7, false}, {0xE33BF980, 0x8A47693C, 0x62315124, 0xA4C51AAE, 0x6EE185AC, 0xDD26FA33, 0xF238661C, 0x73C0E6BD, 0x3A7F4DE1, 0xF6A49C8C, 0x2E40179C, 0x218CBD7D}},  // 12 gauge, per pellet
};
constexpr float kPelletCosts = 13.5f;
// The bones, by the hash of their name; the last ones of chest and belly are parts of a vest at that height.
constexpr uint32_t kHead[] = {0x34C53E77, 0x97978081, 0xBD848D90, 0xD8B2E004, 0xEC73084C, 0x6FFC153C};
constexpr uint32_t kNeck[] = {0x912C4DB2, 0x9ABA60CE, 0x216B0232, 0x5F057D66, 0x4F97DE8B, 0x7A873469};
constexpr uint32_t kChest[] = {0xF242374F, 0x2B3FA955, 0xFA0CC6E4, 0xA54D1D66, 0xFB61FBB5, 0xB13045DC, 0x8BABE5A3, 0xA7DFAB62, 0xDD55D570, 0x3F84E40B, 0x5B481BCD, 0xA89E02A9, 0xA78F21EA, 0xEBAC0423, 0x26B87FFF};
constexpr uint32_t kBelly[] = {0xE07293B0, 0x41E5D6A1, 0x9E0FB7AF, 0x6686685C, 0x8133DE19, 0x12908A23, 0x25172F30, 0xECE1B31F, 0x4FE93649, 0x0A88FA14, 0xF7B787D4};
constexpr uint32_t kThigh[] = {0x3314F242, 0x364E7F26, 0x5F097801, 0x3A4CDB89};
constexpr uint32_t kShin[] = {0xAF6F89C0, 0xD1BD2D01, 0xE0F536E8, 0x613868BD, 0x3EC3BB37, 0xAFCE3373, 0x7E92B994, 0xC5AE0503};
constexpr uint32_t kUpperArm[] = {0x3363E579, 0x0295D8F8, 0x00180D63, 0x1C4C0081};
constexpr uint32_t kForearm[] = {0x052EA8FA, 0xB409B89D, 0x01F59E40, 0xE20B1327, 0xA49BBD43, 0xB35ABA83, 0xDCDEB1D9, 0xD70D3104};
template <size_t K> bool in(const uint32_t (&list)[K], uint32_t bone) { return std::find(list, list + K, bone) != list + K; }
bool leg(uint32_t b) { return in(kThigh, b) || in(kShin, b); }
float limb(uint32_t b) { return in(kThigh, b) ? 1.f : in(kUpperArm, b) ? 0.7f : in(kShin, b) ? 0.4f : in(kForearm, b) ? 0.3f : 0.f; }  // how likely an artery is, next to a thigh; 0: no arm or leg

constexpr double kShot = 0.6;       // health lost this soon after you fire can be your shot
constexpr float kArtery = 0.15f;    // a thigh hit that opens one
constexpr float kRetreat = 0.65f, kWeak = 0.4f;  // a wounded fighter backs off, per hit; below this share of their health always
constexpr float kFar = 70.f;        // past this a wounded one is left alone
constexpr uint64_t kInjured = 0xA7167B7E74C34F7Eull, kFall = 0x54B629567F80CD9Aull;  // _FAKE_SET_PED_LOCO_INJURED, _REQUEST_RAGDOLL_FOR_PED
struct Target { Ped p; int hp = 0; float armour = 0; double seen = 0, aimed = -99, vest = -99, rolled = -99; };
struct Pending { Ped p; double at; int before, hp; uint32_t bone; Caliber cal; };  // a moment to see whether a vest took it
struct Doom { Ped p; double at, falls; int tries = 0; bool yours = false; };
struct Hurt { Ped p; float pace = 2.1f; int hits = 0, sent = 0; double next = 0, back = 0, asked = -99, hit = 0; bool fresh = true; };
bool g_on = false, g_armed = false;
std::vector<Target> g_targets;
std::vector<Pending> g_pending;
std::vector<Doom> g_doomed;
std::vector<Hurt> g_hurt;
Caliber g_cal{};
Ped g_shooter;
double g_shotAt = -99, g_nextGun = 0, g_nextLook = 0;
uint32_t g_lastBone = 0;  // for the tests
bool g_testing = false;

void harm(const Ped& p, int hp, const Entity& by) { ENTITY::SET_ENTITY_HEALTH(p, hp, by, FALSE, FALSE); }
bool down(const Ped& p) { return yes(PED::IS_PED_RAGDOLL(p)) || yes(vh::invoke<BOOL>(0x2BFDD4D201674F42ull, p)) || inCar(p); }  // IS_PED_INCAPACITATED
void limp(const Hurt& h, bool on) {
    if (!game::exists(h.p)) return;
    vh::invoke<void>(kInjured, h.p, BOOL(on ? TRUE : FALSE), !on ? 0.f : h.pace < 1.5f ? 0.9f : std::min(0.8f, 0.25f + 0.15f * float(h.hits)));
    PED::SET_PED_MAX_MOVE_BLEND_RATIO(h.p, on ? h.pace : 3.f);
}
void stop() {
    for (const Hurt& h : g_hurt) limp(h, false);
    g_hurt.clear();
    g_targets.clear();
    g_pending.clear();
    g_doomed.clear();
    g_shooter = Ped{};
    g_armed = false;
    g_shotAt = -99;
    g_nextGun = g_nextLook = 0;
}
bool doomed(const Ped& p) { return std::any_of(g_doomed.begin(), g_doomed.end(), [&](const Doom& d) { return d.p == p; }); }
void doom(const Ped& p, double now, double falls, double dies, bool yours) {
    for (Doom& d : g_doomed) if (d.p == p) {  // hit again: whichever comes first
        if (!d.tries) d.at = std::min(d.at, now + dies), d.falls = std::min(d.falls, now + falls), d.yours |= yours;
        return;
    }
    Doom d;
    d.p = p, d.at = now + dies, d.falls = now + falls, d.yours = yours;
    g_doomed.push_back(d);
}
void doomTick(double now, const Ped& me) {
    for (size_t i = g_doomed.size(); i-- > 0;) {
        Doom& d = g_doomed[i];
        if (!game::exists(d.p) || dead(d.p) || bodyguards::isBodyguard(d.p) || d.tries >= 4) { g_doomed.erase(g_doomed.begin() + long(i)); continue; }
        if (now >= d.at) {
            ++d.tries;
            d.at = now + 0.25;
            harm(d.p, 0, d.yours ? Entity(me) : Entity{});  // bleeding out has no shooter
        } else if (now >= d.falls) {
            d.falls = now + 3;
            if (!down(d.p)) {
                alignas(16) uint32_t ask[32] = {0x4349E22Bu, 6000, 9000};  // limp, at least and at most ms
                vh::invoke<BOOL>(kFall, d.p, ask);
            }
        }
    }
}
void bleed(const Ped& p, double now, int lost, const Caliber& c, uint32_t bone) {  // rolls whether the hit is fatal
    const float arm = limb(bone);
    const bool belly = in(kBelly, bone);
    float chance = c.chance * (belly ? 0.5f : 1.f);
    if (arm > 0) chance = kArtery * arm;  // whether it meets the artery matters more than the caliber
    else if (c.gun == kShotgun) chance = 1.f - std::pow(1.f - chance, std::clamp(std::floor(float(lost) / kPelletCosts + 0.5f), 1.f, 8.f));
    if (rnd(0.f, 1.f) >= chance) return;
    float falls = c.gun == kRifle ? rnd(5, 30) : rnd(10, 40), fades = rnd(5, 20);
    if (belly) falls = fades = rnd(15, 45);
    else if (arm > 0) falls = fades = rnd(20, 60);
    doom(p, now, falls, falls + fades, false);
}
void wound(const Ped& p, double now, uint32_t bone) {
    auto it = std::find_if(g_hurt.begin(), g_hurt.end(), [&](const Hurt& h) { return h.p == p; });
    if (it == g_hurt.end()) { Hurt h; h.p = p; h.next = now + 0.4; g_hurt.push_back(h); it = g_hurt.end() - 1; }
    ++it->hits;
    it->pace = std::min(it->pace, leg(bone) ? 1.2f : limb(bone) > 0 ? 2.1f : 1.6f);  // the most they manage: 1 walk, 2 run, 3 sprint
    it->hit = now;
    it->fresh = true;
}
void backOff(const Hurt& h, const Vector3& at, const Vector3& you) {  // away from you, a little to one side, at a pace they can manage
    float dx = at.x - you.x, dy = at.y - you.y;
    const float l = std::hypot(dx, dy);
    if (l < 0.1f) dx = 1, dy = 0; else dx /= l, dy /= l;
    const float a = rnd(-0.6f, 0.6f), c = std::cos(a), s = std::sin(a);
    TASK::TASK_GO_TO_COORD_ANY_MEANS(h.p, v3(at.x + (dx * c - dy * s) * 30.f, at.y + (dx * s + dy * c) * 30.f, at.z), h.pace, Entity{}, FALSE, 0u, 0.f);
}
void hurtTick(double now, const Ped& me) {
    const Vector3 you = game::coords(me);
    for (size_t i = g_hurt.size(); i-- > 0;) {
        Hurt& h = g_hurt[i];
        if (now < h.next && h.next - now < 1.0) continue;
        h.next = now + 0.3;
        const bool there = game::exists(h.p) && !dead(h.p);
        const Vector3 at = there ? game::coords(h.p) : Vector3{};
        if (!there || game::dist(at, you) > kFar || h.p == me || bodyguards::isBodyguard(h.p)) {
            if (there) limp(h, false);
            g_hurt.erase(g_hurt.begin() + long(i));
            continue;
        }
        if (down(h.p)) { h.back = 0; continue; }  // a fall drops what they were doing
        limp(h, true);  // the game forgets it with every new task
        const bool fights = yes(PED::IS_PED_IN_COMBAT(h.p, me));
        if (h.fresh) {
            h.fresh = false;
            const bool weak = float(ENTITY::GET_ENTITY_HEALTH(h.p)) < float(ENTITY::GET_ENTITY_MAX_HEALTH(h.p, FALSE)) * kWeak;
            if (!fights || (!weak && rnd(0.f, 1.f) >= kRetreat)) continue;
            h.back = now + rnd(6, 12) * (weak ? 2.f : 1.f);
            h.asked = now;
            backOff(h, at, you);
        } else if (h.back > 0 && now >= h.back) {  // back into the fight
            h.back = 0;
            TASK::TASK_COMBAT_PED(h.p, me, 0u, 16, 0, 0);
        } else if (h.back > 0 && now - h.asked > 4) {  // still going, or stopped short
            h.asked = now;
            backOff(h, at, you);
        } else if (h.back == 0 && !fights && h.sent < 3 && now - h.hit > 1.5 && now - h.asked > 4 && !yes(PED::IS_PED_FLEEING(h.p))) {  // hurt and just standing there
            h.asked = now;
            ++h.sent;
            backOff(h, at, you);
        }
    }
}

void watch(const Ped& p, double now, bool aimed) {
    for (Target& t : g_targets) if (t.p == p) { t.seen = now; if (aimed) t.aimed = now; return; }
    if (!stranger(p) || dead(p)) return;
    if (g_targets.size() >= 48) {  // a crowd: who you aim at takes the place of whoever was aimed at the longest ago
        if (!aimed) return;
        g_targets.erase(std::min_element(g_targets.begin(), g_targets.end(), [](const Target& a, const Target& b) { return a.aimed < b.aimed; }));
    }
    Target t;
    t.p = p, t.hp = ENTITY::GET_ENTITY_HEALTH(p), t.armour = PED::VI_GET_PED_VITAL(p, 1), t.seen = now, t.aimed = aimed ? now : -99;
    g_targets.push_back(t);
}
void check(Target& t, double now, const Ped& me) {  // did your shot just hit them, and where?
    const int before = t.hp, hp = ENTITY::GET_ENTITY_HEALTH(t.p);
    const float armour = PED::VI_GET_PED_VITAL(t.p, 1);
    t.hp = hp;
    if (armour < t.armour - 0.5f) t.vest = now;
    t.armour = armour;
    if (hp >= before || dead(t.p) || !g_armed || now - g_shotAt > kShot) return;
    if (now - t.aimed > kShot && !yes(ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(t.p, me, TRUE, TRUE))) return;
    alignas(16) uint64_t cell[2] = {};
    const uint32_t bone = yes(PED::GET_PED_LAST_DAMAGE_BONE(t.p, reinterpret_cast<Any>(cell))) ? uint32_t(cell[0]) : 0;
    g_lastBone = bone;
    const int lost = before - hp;
    const bool vest = now - t.vest < 0.15, through = g_cal.gun == kRifle || g_cal.gun == kPdw;
    if (in(kHead, bone) || (!bone && hp <= 10 && lost >= 20 && !(g_cal.gun == kShotgun && vest))) {  // a headshot can leave them a little and name no bone
        return doom(t.p, now, 0, 0, true);
    }
    const bool part = in(kChest, bone) || in(kNeck, bone) || (vest && through && !in(kBelly, bone));
    if (!part && !in(kBelly, bone) && limb(bone) <= 0) return;
    if (lost < (vest && through ? 10 : g_cal.least) || (vest && now - t.rolled < 0.15)) return;
    if (part && g_cal.full) {  // one of these in the chest is always fatal, half of them at once
        t.rolled = now;
        const double dies = rnd(0.f, 1.f) < 0.5f ? rnd(0.05f, 4.f) : rnd(10, 30);
        doom(t.p, now, 0, dies, false);
        return;
    }
    if (through) {
        t.rolled = now;
        bleed(t.p, now, lost, g_cal, bone);
        wound(t.p, now, bone);
    } else g_pending.push_back({t.p, now + 0.1, before, hp, bone, g_cal});
}
void pendingTick(double now) {
    for (size_t i = 0; i < g_pending.size();) {
        const Pending w = g_pending[i];
        if (now < w.at && w.at - now < 1.0) { ++i; continue; }
        g_pending.erase(g_pending.begin() + long(i));
        const auto t = std::find_if(g_targets.begin(), g_targets.end(), [&](const Target& x) { return x.p == w.p; });
        if (!game::exists(w.p) || dead(w.p) || (t != g_targets.end() && now - t->vest < 0.25)) continue;  // the vest stopped it
        bleed(w.p, now, w.before - w.hp, w.cal, w.bone);
        wound(w.p, now, w.bone);
    }
}
void tick(double now, const Ped& me) {
    if (!g_on) { if (g_shooter.valid()) stop(); return; }
    static bool* s_knock = nullptr;
    static bool s_looked = false;
    if (nocat::modes::loading()) return;
    if (storyTime() || rowOn("Knock Out, Don't Kill", s_knock, s_looked)) { if (g_shooter.valid()) stop(); return; }
    if (!(g_shooter == me)) { stop(); g_shooter = me; }
    if (!g_testing && (now >= g_nextGun || g_nextGun - now > 1.0)) {
        g_nextGun = now + 0.2;
        const uint32_t w = engine::weapon::held(toHandle(me));
        g_armed = false;
        for (const Known& k : kCalibers) if (std::find(k.guns.begin(), k.guns.end(), w) != k.guns.end()) g_cal = k.cal, g_armed = true;
    }
    doomTick(now, me);
    hurtTick(now, me);
    if (!g_armed) { g_targets.clear(); g_pending.clear(); return; }
    if (yes(PED::IS_PED_SHOOTING(me))) g_shotAt = now;
    const bool look = now >= g_nextLook || g_nextLook - now > 1.0;
    if (look || now - g_shotAt < 1.0) for (Target& t : g_targets) if (game::exists(t.p)) check(t, now, me);
    pendingTick(now);
    if (const Entity a = toEntity(engine::world::aimedPed()); a.valid()) watch(a, now, true);
    if (!look) return;
    g_nextLook = now + 0.25;
    int n = 0;
    for (const Near& p : around(150.f)) { if (++n > 40) break; watch(p.p, now, false); }
    g_targets.erase(std::remove_if(g_targets.begin(), g_targets.end(), [&](const Target& t) { return !game::exists(t.p) || dead(t.p) || now - t.seen > 5; }), g_targets.end());
}
}  // namespace wounds
