// ==== Fair Races: the rivals in the game's own races without the catch-up help and without the waiting ====
// Honest Races contributors (MIT), c220cf8. The game's races hand each rival a block of rubber band settings (_SET_RUBBER_BANDING_PARAMS).
// Only the races' own block is known and dropped, other scripts' blocks go through. Every rival that got one is held to its car's own top
// speed; the race is over when the slipstream goes off (SET_ENABLE_VEHICLE_SLIPSTREAMING(false)), and they are let go. Nothing of a race's
// progress is read or written.
namespace races {
bool g_want = false, g_on = false;
namespace {
struct Ctx { uint64_t* args; uint64_t* ret; int32_t count; int32_t pad; };
constexpr uint32_t kRubber = 0x04A910E0u, kMult = 0x04A8ED60u, kSlip = 0x04A8F420u;
constexpr uint8_t kRubberStart[] = {0x56, 0x57, 0x48, 0x81, 0xEC, 0x98, 0x00, 0x00, 0x00, 0x83, 0x79, 0x10, 0x00, 0x48, 0x89, 0xCE};
constexpr uint8_t kMultStart[] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x38, 0x83, 0x79, 0x10, 0x00, 0x48, 0x89, 0xCE, 0x78, 0x41};
constexpr uint8_t kSlipStart[] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x83, 0x79, 0x10, 0x00, 0x48, 0x89, 0xCE, 0x78, 0x2B};
void (*g_rubber)(void*) = nullptr;
void (*g_mult)(void*) = nullptr;
void (*g_slip)(void*) = nullptr;
constexpr int kMost = 64;
struct Racer { Entity v; bool used = false, checked = false, has = false; float paper = 0, mult[3] = {}; };  // paper: its estimated top speed, m/s; 0: not read yet
struct Seen { Entity v; float m[3] = {}; };
std::mutex g_lock;  // never held while a native is called: some of ours come back into the hooks
Racer g_racers[kMost];
Seen g_seen[kMost];
Entity g_done[kMost];  // let go after a finish: they stay let go
unsigned g_seenNext = 0, g_doneNext = 0, g_dropped = 0, g_others = 0;
bool g_over = false;

template <size_t N> bool starts(uint32_t rva, const uint8_t (&want)[N]) {
    const uint8_t* b = static_cast<const uint8_t*>(getGameBase());
    if (!b || getGameVersion() != KEROSENE_GAME_BUILD) return false;
    uint8_t got[N] = {};
    NC_TRY { std::memcpy(got, b + rva, N); } NC_EXCEPT(EXCEPTION_EXECUTE_HANDLER) { return false; }
    return !std::memcmp(got, want, N);
}
Racer* find(const Entity& v) { for (Racer& r : g_racers) if (r.used && r.v == v) return &r; return nullptr; }  // under the lock
bool raceBlock(const uint8_t* p) {  // these are the same in every one of the races' modes
    const auto at = [p](size_t off) { float f; std::memcpy(&f, p + off, 4); return f; };
    return at(0x04) == -20.f && at(0x08) == 25.f && at(0x50) == 0.5f && at(0x54) == 0.8f && at(0x58) == 1.2f && at(0x5C) == 12.f;
}
void onRubber(void* raw) {
    Ctx* c = static_cast<Ctx*>(raw);
    if (!raceBlock(reinterpret_cast<const uint8_t*>(c->args + 2))) { ++g_others; return g_rubber(raw); }
    Entity v; v.a = c->args[0]; v.b = c->args[1];
    {
        std::lock_guard<std::mutex> l(g_lock);
        const bool done = std::any_of(std::begin(g_done), std::end(g_done), [&](const Entity& d) { return d == v; });
        if (!done && !find(v))
            for (Racer& r : g_racers) {
                if (r.used) continue;
                r = Racer{};
                r.v = v;
                r.used = true;
                for (const Seen& s : g_seen) if (s.v == v) { r.has = true; std::memcpy(r.mult, s.m, sizeof r.mult); }
                break;
            }
        ++g_dropped;
    }
    if (c->ret) *c->ret = 0;
}
void onMult(void* raw) {
    Ctx* c = static_cast<Ctx*>(raw);
    Entity v; v.a = c->args[0]; v.b = c->args[1];
    {
        std::lock_guard<std::mutex> l(g_lock);
        Seen& s = g_seen[g_seenNext++ % kMost];
        s.v = v;
        const bool racing = find(v) != nullptr;
        for (int k = 0; k < 3; ++k) {
            std::memcpy(&s.m[k], &c->args[2 + k], 4);
            if (racing && s.m[k] > 1.f) { const float one = 1.f; c->args[2 + k] = 0; std::memcpy(&c->args[2 + k], &one, 4); }
        }
    }
    g_mult(raw);
}
void onSlip(void* raw) {
    if (uint32_t(static_cast<Ctx*>(raw)->args[0]) == 0u) { std::lock_guard<std::mutex> l(g_lock); g_over = true; }
    g_slip(raw);
}
void letGo(const Racer& r) { if (r.used && r.paper > 0.f && game::exists(r.v)) VEHICLE::SET_VEHICLE_MAX_SPEED(r.v, r.paper * 1.5f); }
}  // namespace

void set(bool on) {
    if (on == g_on) return;
    if (!on) {
        nhook::detach(kRubber); nhook::detach(kMult); nhook::detach(kSlip);
        for (Racer& r : g_racers) { letGo(r); r = Racer{}; }
        g_on = false;
        util::log("fair races: off, the game's own rubber band again");
        return;
    }
    const bool ok = starts(kRubber, kRubberStart) && starts(kSlip, kSlipStart) && nhook::attach(kSlip, &onSlip, &g_slip) && nhook::attach(kRubber, &onRubber, &g_rubber);
    if (!ok) {
        nhook::detach(kSlip); nhook::detach(kRubber);
        g_want = false;
        util::log("fair races: off, the race functions of this game build don't start as they should (rubber %d, slip %d) or can't be reached",
                  starts(kRubber, kRubberStart), starts(kSlip, kSlipStart));
        return util::notify("Fair Races doesn't work with this version of the game");
    }
    if (!starts(kMult, kMultStart) || !nhook::attach(kMult, &onMult, &g_mult)) util::log("fair races: the rivals' own speed multipliers are left as they are");
    std::lock_guard<std::mutex> l(g_lock);
    for (Racer& r : g_racers) r = Racer{};
    for (Seen& s : g_seen) s = Seen{};
    for (Entity& e : g_done) e = Entity{};
    g_dropped = g_others = 0;
    g_over = false;
    g_on = true;
}
void tick(double) {
    if (g_want != g_on) set(g_want);  // also a remembered switch, once you're in the world
    if (!g_on) return;
    static Racer racers[kMost];  // a copy: the natives below come back into the hooks, which take the lock
    bool over;
    unsigned dropped;
    {
        std::lock_guard<std::mutex> l(g_lock);
        std::copy(std::begin(g_racers), std::end(g_racers), std::begin(racers));
        over = g_over;
        g_over = false;
        dropped = g_dropped;
    }
    int count = 0;
    bool gone_[kMost] = {};
    for (int k = 0; k < kMost; ++k) {
        Racer& r = racers[k];
        if (!r.used) continue;
        ++count;
        if (!game::exists(r.v)) { gone_[k] = true; continue; }
        if (over) {
            letGo(r);
            std::lock_guard<std::mutex> l(g_lock);
            g_done[g_doneNext++ % kMost] = r.v;
            continue;
        }
        if (r.paper <= 0.f) {
            r.paper = VEHICLE::GET_VEHICLE_ESTIMATED_MAX_SPEED(r.v);
            if (!std::isfinite(r.paper) || r.paper <= 1.f) { r.paper = 0.f; continue; }
        }
        if (r.has && !r.checked) {
            if (r.mult[0] > 1.f || r.mult[1] > 1.f || r.mult[2] > 1.f)  // _SET_CUSTOM_VEHICLE_SPEED_MULTIPLIERS
                vh::invoke<void>(0x1B9C1D158B720C17ull, r.v, std::min(r.mult[0], 1.f), std::min(r.mult[1], 1.f), std::min(r.mult[2], 1.f));
            r.checked = true;
        }
        VEHICLE::SET_VEHICLE_MAX_SPEED(r.v, r.paper);
    }
    if (!count) return;
    if (over) util::log("fair races: race over, %d rivals let go, %u rubber band settings dropped", count, dropped);
    std::lock_guard<std::mutex> l(g_lock);
    for (int k = 0; k < kMost; ++k) {
        Racer& r = g_racers[k];
        if (!racers[k].used || !r.used || r.v != racers[k].v) continue;  // the hooks may have added some meanwhile
        r = over || gone_[k] ? Racer{} : racers[k];
    }
    if (over) g_dropped = g_others = 0;
}
}  // namespace races
