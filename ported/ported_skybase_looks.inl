// The skybase: the barber and the tattooist. Included by ported_skybase.cpp after the shops. Where everything stands is in _data alone; the pieces are part of
// the room (looksPlan). You are served by the game's own menus (_screen); here is who works there, where you stand, and that you leave as you came:
//   looksTick(now)         every frame, wherever you are
//   looksSpots(now, at)    in the room, when no other spot has you: true, it has the prompt
//   looksBusy()            one of the game's menus has you: nobody else may touch you
//   looksFirst(what)       you are to leave: true, a menu is closed first and leaving follows by itself
//   looksIn() / looksGone()
// Clothes: the tattoo menu has its own preview outfit and puts yours back. That is looked at after every menu, and what is missing goes on again.
// Your look from before the first menu of a visit is kept, and comes back at the mirror. Money is never read or written.
}  // namespace
}  // namespace nocat::skybase
namespace wardrobe { std::vector<metaped::Worn> keyedPieces(const Ped& p); void nocatLookNoted(const char* what); }
namespace nativeWardrobe { bool looksOpen(int what, std::string* why); int looksUp(); bool looksShut(); std::string looksState(); }  // ported_skybase_looks_screen.inl
namespace nocat::skybase {
namespace {
void leaveSoon(const char* what);
bool friends();
struct Stylist { Ped p; int which = 0; double asked = 0, began = 0, next = 0, looked = 0, said = -1e9; bool coming = false, near_ = false; } g_stylists[2];
struct LookRun { bool on = false, job = false; int lead = -1, tries = 0; double from = 0, over = 0, next = 0; std::vector<metaped::Worn> before; } g_lookRun;  // one menu, until your clothes are seen to be on
struct LookCame {                                                                 // the look you came with
    int lead = -1;
    std::vector<metaped::Worn> on;
    bool changed = false, job = false;
    std::vector<metaped::Worn> brought, took;  // what a menu here put on or took off along with a hairstyle that counts as an accessory (its tie, band or clip)
} g_lookCame;
struct LookLeave { bool on = false, job = false; double until = 0, next = 0; std::string what; } g_lookLeave;
bool g_lookOpening = false;

Vector3 looksAt(float x, float y, float z = 1.02f) { const Vector3 r = spin(v3(x, y, 0), v3(0, 0, kLooksCorner.yaw)); return v3(kLooksCorner.x + r.x, kLooksCorner.y + r.y, z); }
float stylistYaw(int i) { return kLooksCorner.yaw + 180.f + kLooksPeople[i].yaw; }
Vector3 stylistAt(int i) { return looksAt(kLooksPeople[i].x, kLooksPeople[i].y); }

// ---- who works there ----
void stylistWorks(int i) {
    Stylist& s = g_stylists[i];
    s.began = util::now();
    if (!game::nativeOk(0xEDD6EAB0ADB4ABC9ull)) { TASK::TASK_STAND_STILL(s.p, -1); return; }
    TASK::TASK_START_SCENARIO_IN_PLACE_HASH(s.p, kLooksStaffDoes, -1, TRUE, 0, facing(stylistYaw(i)), FALSE);
}
bool stylistReady(int i, double now) {  // the model in? Doesn't wait; the next one after 8 s
    Stylist& s = g_stylists[i];
    if (s.p.valid() || s.which > 2) return false;
    const uint64_t key = util::modelKey(kLooksPeople[i].models[s.which]);
    if (!s.asked) s.asked = now;
    if (modelIn(key)) return true;
    if (now - s.asked > 8.0) util::log("skybase: %s did not come", kLooksPeople[i].models[s.which]), game::releaseModel(key), ++s.which, s.asked = 0;
    return false;
}
void stylistMake(int i) {  // worker fiber
    Stylist& s = g_stylists[i];
    if (s.which > 2 || s.p.valid()) return;
    const int epoch = g_epoch;
    const char* name = kLooksPeople[i].models[s.which];
    Ped p;
    const bool ok = standAt(name, stylistAt(i), stylistYaw(i), &p, castOutfit(kCastBarber + i, s.which));
    if (epoch != g_epoch || !g_on) { if (ok) gone(p); return; }
    if (!ok) { ++s.which, s.asked = 0; util::log("skybase: %s was not made as %s", kLooksPeople[i].name, name); return; }
    s.p = p;
    stylistWorks(i);
    util::log("skybase: %s is there (%s)", kLooksPeople[i].name, name);
}
void looksIn() {  // worker fiber, behind the black, so that nobody appears while you watch
    for (const double end = util::now() + (kFloats ? 0.3 : 3.0); util::now() < end && !g_cancel;) {
        bool all = true;
        for (int i = 0; i < 2; ++i) {
            if (g_stylists[i].p.valid() || g_stylists[i].which > 2 || !scriptRoom(1)) continue;
            if (stylistReady(i, util::now())) beat(14.0), stylistMake(i);
            all = all && g_stylists[i].p.valid();
        }
        if (all) return;
        pause(0.05);
    }
}
void looksGone() {
    for (int i = 0; i < 2; ++i) {
        Stylist& s = g_stylists[i];
        if (s.asked && !s.p.valid() && s.which < 3) game::releaseModel(util::modelKey(kLooksPeople[i].models[s.which]));
        if (s.p.valid()) gone(s.p);
        const bool coming = s.coming;
        s = Stylist{}, s.coming = coming;  // its job ends that
    }
    g_lookCame = LookCame{};
    g_lookLeave = LookLeave{};
}
void stylistTick(double now, const Vector3& at) {
    for (int i = 0; i < 2; ++i) {
        Stylist& s = g_stylists[i];
        if (now < s.next && s.next - now < 3.0) continue;
        s.next = now + 0.5;
        const Vector3 my = stylistAt(i);
        const float away = std::hypot(at.x - my.x, at.y - my.y);
        if (!s.p.valid()) {  // late: only while you are not looking there from near by
            if (s.coming || away < 5.f || !scriptRoom(1) || !stylistReady(i, now) || jobs::queued()) continue;
            s.coming = true;
            if (!jobs::post("Stylist", [i] { if (g_on && !g_going && !g_leaving && !g_fly.on) stylistMake(i); g_stylists[i].coming = false; })) s.coming = false;
            continue;
        }
        if (!game::exists(s.p)) { s.p = Ped{}, s.asked = 0; continue; }
        const Vector3 r = toRoom(game::coords(s.p));
        const bool upset = yes(PED::IS_PED_FLEEING(s.p)) || yes(PED::IS_PED_IN_COMBAT(s.p, Entity{}));
        const bool pushed = std::hypot(r.x - my.x, r.y - my.y) > 0.6f || std::fabs(r.z - 1.f) > 0.5f;
        if (upset || pushed) TASK::CLEAR_PED_TASKS_IMMEDIATELY(s.p, FALSE, FALSE), calm(s.p);
        if (pushed) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(s.p, toWorld(my), FALSE, FALSE, FALSE, -1.0f), ENTITY::SET_ENTITY_HEADING(s.p, facing(stylistYaw(i)));
        if (upset || pushed || (now - s.began > 6.0 && !yes(PED::IS_PED_USING_ANY_SCENARIO(s.p, TRUE)))) stylistWorks(i);
        const bool here = away < (s.near_ ? 5.5f : 4.0f);
        if (here && now - s.looked > 2.5) clerkLooks(s.p, 3000), s.looked = now;
        if (here && !s.near_ && now - s.said > 60.0 && away < 3.0f) { clerkSays(s.p, kCastHello), s.said = now; }
        s.near_ = here;
    }
}

// ---- what you wear ----
const stock::CatItem* lookItem(uint32_t id) {
    static const std::map<uint32_t, const stock::CatItem*> all = [] { std::map<uint32_t, const stock::CatItem*> m; for (const stock::CatItem& c : stock::kItems) m[c.id] = &c; return m; }();
    const auto i = all.find(id);
    return i == all.end() ? nullptr : i->second;
}
bool isClothing(const metaped::Worn& x) {  // clothes and what hangs on them; not hair, make-up, nails, tattoos, piercings, grills
    if (const stock::CatItem* c = lookItem(x.item)) return stock::kCats[c->cat].group == 0;
    return metaped::covers(x.cat) || (metaped::listable(x.cat) && !metaped::hair(x.cat) && metaped::name(x.cat).find("piercing") == std::string::npos);
}
bool wearsIt(const std::vector<metaped::Worn>& v, uint32_t item) { return std::any_of(v.begin(), v.end(), [item](const metaped::Worn& x) { return x.item == item; }); }
int lookDiffers(const std::vector<metaped::Worn>& a, const std::vector<metaped::Worn>& b) {  // cosmetics on one and not on the other
    int n = 0;
    const auto one = [&](const std::vector<metaped::Worn>& p, const std::vector<metaped::Worn>& q) { for (const metaped::Worn& x : p) n += x.item && !isClothing(x) && !metaped::buildPart(x.cat) && !wearsIt(q, x.item); };
    one(a, b), one(b, a);
    return n;
}
std::vector<metaped::Worn> clothesMissing(const std::vector<metaped::Worn>& before, const std::vector<metaped::Worn>& now) {
    std::vector<metaped::Worn> v;
    for (const metaped::Worn& x : before) if (x.item && metaped::covers(x.cat) && !wearsIt(now, x.item)) v.push_back(x);
    return v;
}
bool youAre(int lead) { const Ped me = game::me(); return lead >= 0 && lead == game::lead() && game::exists(me) && alive(me) && game::basePed() == me && !yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()); }
bool wearAll(const std::vector<metaped::Worn>& want, int lead) {  // worker fiber: exactly these, and noted for the save as every other change of the menu
    const Ped me = game::me();
    std::vector<metaped::Worn> left, now = wardrobe::keyedPieces(me);
    bool colour = false;
    const auto look = [&](const std::vector<metaped::Worn>& a, const std::vector<metaped::Worn>& b) { for (const metaped::Worn& x : a) colour = colour || (wardrobe::colourNeedsBuild(x.item) && !wearsIt(b, x.item)); };
    look(want, now), look(now, want);
    bool ok = wardrobe::wearExactly(me, want, lead == 1 ? "Jason" : "Lucia", &left);
    if (colour && failsafe::health(me, lead) != 0 && metaped::rebuild(me)) {  // a hair colour only shows once the whole look is built again
        pause(2.5);
        if (failsafe::health(me, lead) == 0) failsafe::skinBack(lead, me, want, "after the old look was built");
        ok = wardrobe::wearExactly(me, want, lead == 1 ? "Jason" : "Lucia", &left);
    }
    wardrobe::nocatLookNoted("the skybase's mirror");
    util::log("skybase: looks: %zu pieces wanted, %zu not as they were, %s", want.size(), left.size(), ok ? "ok" : "not all");
    return ok;
}
void lookBrought(const std::vector<metaped::Worn>& before, const std::vector<metaped::Worn>& is) {  // after one menu
    LookCame& c = g_lookCame;
    const auto small = [](const metaped::Worn& x) { return x.item && isClothing(x) && !metaped::covers(x.cat) && !metaped::buildPart(x.cat); };
    for (const metaped::Worn& x : is) if (small(x) && !wearsIt(before, x.item) && !wearsIt(c.on, x.item) && !wearsIt(c.brought, x.item)) c.brought.push_back(x);
    for (const metaped::Worn& x : before) if (small(x) && !wearsIt(is, x.item) && wearsIt(c.on, x.item) && !wearsIt(c.took, x.item)) c.took.push_back(x);
}
void lookBackJob() {  // the hair, make-up and tattoos from before; clothes stay as they are now
    LookCame& c = g_lookCame;
    if (!youAre(c.lead) || nativeWardrobe::looksUp()) return;
    const std::vector<metaped::Worn> now = wardrobe::keyedPieces(game::me()), came = c.on;
    if (now.empty() || came.empty()) return;
    std::vector<metaped::Worn> want;
    for (const metaped::Worn& x : now) if ((isClothing(x) && !wearsIt(c.brought, x.item)) || metaped::buildPart(x.cat)) want.push_back(x);
    for (const metaped::Worn& x : c.took)  // unless you have put something else there since
        if (!wearsIt(want, x.item) && std::none_of(want.begin(), want.end(), [&x](const metaped::Worn& y) { return y.cat == x.cat; })) want.push_back(x);
    for (const metaped::Worn& x : came) if (!isClothing(x) && !metaped::buildPart(x.cat) && !wearsIt(want, x.item)) want.push_back(x);
    failsafe::beforeChange("the skybase's mirror");
    for (const metaped::Worn& x : now)  // a beard is made of up to five pieces, and the wardrobe leaves these where they are
        for (const char* part : {"mustache", "chin", "chops", "stubble"})
            if (x.cat == util::joaat(part) && !wearsIt(came, x.item)) metaped::removeItem(game::me(), x.item, nullptr);
    for (const metaped::Worn& x : c.brought) if (wearsIt(now, x.item)) metaped::removeItem(game::me(), x.item, nullptr);
    wearAll(want, c.lead);
    std::vector<metaped::Worn> is;
    if (metaped::worn(game::me(), &is)) c.changed = lookDiffers(came, is) > 0;
    if (!c.changed) c.brought.clear(), c.took.clear();
    util::notify(c.changed ? "Not everything of your old look could be put back" : "Your old look is back");
}

// ---- the menus ----
bool looksBusy() { return g_lookOpening || (g_lookRun.on && nativeWardrobe::looksUp() != 0); }
// The numbers scripts know things by: 1,850 in the whole game, and it ends itself when they are out (int3 at +D3BBEF). The menu looks for its copy of you
// among all people near you, and everyone it looks at takes one. Only read; true when it can't be.
constexpr int kLooksNumbers = 350;
bool looksNumbers(const char* when) {
    uint32_t all = 0, used = 0;
    NC_TRY {
        const uint64_t base = uint32_t(getGameVersion()) == 1794606036u ? uint64_t(getGameBase()) : 0, p = base ? *reinterpret_cast<const volatile uint64_t*>(base + 0x098F84A0) : 0;
        if (p >= 0x10000 && p < (1ull << 47) && !(p & 7)) all = *reinterpret_cast<const volatile uint32_t*>(p + 0xC), used = *reinterpret_cast<const volatile uint32_t*>(p + 0x10);
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { return true; }
    if (all < 256 || all > 65536 || used > all) return true;
    util::log("skybase: looks: %s: %u of the game's %u numbers for scripts in use", when, used, all);
    return all - used >= uint32_t(kLooksNumbers);
}
void looksOpenJob(int what) {  // worker fiber
    std::string why;
    LookRun& r = g_lookRun;
    const Ped me = game::me();
    const int lead = game::lead();
    if (friends()) why = "it is for single player";
    else if (r.on || nativeWardrobe::looksUp()) why = "one moment";
    else if (!g_on || g_going || g_leaving || !youAre(lead)) why = "not now";
    else if (!looksNumbers("before the menu")) why = "too much is going on around you: try again in a moment";
    else {
        const std::vector<metaped::Worn> now = wardrobe::keyedPieces(me);
        if (now.empty()) why = "the game is still dressing you: try again in a moment";
        else {
            if (g_lookCame.lead != lead || g_lookCame.on.empty()) g_lookCame = LookCame{lead, now};
            r = LookRun{}, r.lead = lead, r.before = now, r.from = util::now(), r.on = true;
            if (!nativeWardrobe::looksOpen(what, &why)) r.over = util::now();  // your clothes are looked at all the same
        }
    }
    if (why.empty()) return;
    util::log("skybase: looks: menu %d did not open: %s", what, why.c_str());
    util::notify("Skybase: %s", why.c_str());
}
void looksOpenSoon(int what) {
    if (g_lookOpening || g_lookRun.on) return;
    g_lookOpening = jobs::post("Skybase looks", [what] { looksOpenJob(what); g_lookOpening = false; });
}
void lookRunTick(double now) {  // after a menu: is everything on again that you wore?
    LookRun& r = g_lookRun;
    if (!r.on || r.job || (now < r.next && r.next - now < 2.0)) return;
    r.next = now + 0.25;
    if (nativeWardrobe::looksUp()) { r.over = 0; return; }
    if (!r.over) r.over = now;
    if (now - r.over < 1.0 || jobs::queued()) return;
    if (now - r.over > 600.0) { r = LookRun{}; return; }
    if (!youAre(r.lead)) return;  // down, or somebody else: as soon as you are them again
    std::vector<metaped::Worn> is;
    if (!metaped::worn(game::me(), &is) || is.empty()) return;
    const std::vector<metaped::Worn> gone_ = clothesMissing(r.before, is);
    if (gone_.empty() || r.tries >= 3) {
        if (!gone_.empty()) util::log("skybase: looks: %zu pieces of your clothes did NOT come back", gone_.size()), util::notify("Some of your clothes did not come back: Restore Jason or Restore Lucia in the menu has them");
        if (g_lookCame.lead == r.lead) lookBrought(r.before, is), g_lookCame.changed = lookDiffers(g_lookCame.on, is) > 0 || !g_lookCame.brought.empty() || !g_lookCame.took.empty();
        r = LookRun{};
        return;
    }
    ++r.tries, r.job = true;
    if (!jobs::post("Your clothes", [gone_] {
            const std::vector<metaped::Worn> now = wardrobe::keyedPieces(game::me());
            if (youAre(g_lookRun.lead) && !nativeWardrobe::looksUp() && !now.empty()) {
                std::vector<metaped::Worn> want = now;
                for (const metaped::Worn& x : gone_) if (!wearsIt(want, x.item)) want.push_back(x);
                util::log("skybase: looks: %zu pieces of your clothes were still off: on again", gone_.size());
                wearAll(want, g_lookRun.lead);
            }
            g_lookRun.job = false, g_lookRun.over = util::now() - 0.5;
        })) r.job = false, --r.tries;
}
bool looksFirst(const char* what) {
    LookLeave& l = g_lookLeave;
    if (l.on && util::now() < l.until) return true;
    const bool late = std::exchange(l.on, false);
    if (late || (!g_lookOpening && !g_lookRun.on && !g_lookCame.job && !nativeWardrobe::looksUp())) return false;
    l = LookLeave{}, l.on = true, l.until = util::now() + 25.0, l.what = what ? what : "";
    return true;
}
void lookLeaveTick(double now) {
    LookLeave& l = g_lookLeave;
    if (!l.on) return;
    if (!g_on) { l = LookLeave{}; return; }
    if (now > l.until || (!g_lookOpening && !g_lookRun.on && !g_lookCame.job && !nativeWardrobe::looksUp())) {
        const std::string what = l.what;
        if (l.until > 0 && now > l.until) util::log("skybase: looks: a menu did not close in time");
        l.until = 0;  // looksFirst lets it through now
        leaveSoon(what.empty() ? nullptr : what.c_str());
        return;
    }
    if (l.job || now < l.next || g_lookOpening || !nativeWardrobe::looksUp()) return;
    l.next = now + 0.5;
    l.job = jobs::post("Skybase looks", [] { nativeWardrobe::looksShut(); g_lookLeave.job = false; });
}
void looksTick(double now) {
    lookRunTick(now), lookLeaveTick(now);
    if (const Ped me = game::me(); (!kOwn || kOwnShops) && g_on && !g_going && !g_leaving && !g_fly.on && game::exists(me)) stylistTick(now, toRoom(game::coords(me)));
}

// ---- where you stand ----
constexpr int kSpotLooks = 40;
bool looksSpots(double now, const Vector3& at) {
    if (looksBusy() || g_lookRun.on || g_lookLeave.on || g_lookCame.job || std::fabs(at.z - 1.f) > 0.8f) return false;
    const int lead = game::lead();
    if (lead != 0 && lead != 1) return false;
    int is = -1;
    float best = 9.f;
    for (int i = 0; i < kLookPlaces; ++i) {
        if ((i == kLookNails && lead != 0) || (i == kLookUndo && !(g_lookCame.changed && g_lookCame.lead == lead))) continue;
        const Vector3 p = looksAt(kLooksPlaces[i].x, kLooksPlaces[i].y);
        const float d = std::hypot(at.x - p.x, at.y - p.y);
        if (d < kLooksPlaces[i].reach && d < best) best = d, is = i;
    }
    if (is < 0) return false;
    const char* const line = is == kLookHair ? (lead == 0 ? "Hair and makeup" : "Hair and beard") : is == kLookNails ? "Nails" : is == kLookTattoo ? "Tattoos and piercings" : "Your old look back";
    if (!spotTick(now, kSpotLooks + is, line)) return true;
    if (is == kLookUndo) { g_lookCame.job = jobs::post("Your old look", [] { lookBackJob(); g_lookCame.job = false; }); return true; }
    looksOpenSoon(is == kLookHair ? 0 : is == kLookNails ? 1 : 2);
    return true;
}
