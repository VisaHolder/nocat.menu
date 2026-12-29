// What goes with a wheel's size: the disc the physics rolls it on, and the brakes behind the rim. VIStancer, Bepsi, 96c6b21, MIT (licenses/ported/stance.txt): src/gta6_seh.cpp.
constexpr uintptr_t kTracksFn = 0x5ED190, kPhysicsFn = 0x66F0D0, kBoundsDirtyFn = 0x586CE60, kFindFn = 0x14BD7C0;
bool discCode() {
    static const bool ok = [] {
        const uint8_t tracks[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54}, physics[] = {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D}, dirty[] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x85, 0xC9};
        const bool good = sig(kTracksFn, tracks) && sig(kPhysicsFn, physics) && sig(kBoundsDirtyFn, dirty);
        if (!good) util::log("stance: the tire disc code isn't where 1.0.2.1 has it: big wheels keep their old disc");
        return good;
    }();
    return ok;
}
bool brakeCode() {
    static const bool ok = [] { const uint8_t f[] = {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x53, 0x48}; const bool good = sig(kFindFn, f); if (!good) util::log("stance: the brake code isn't where 1.0.2.1 has it: Brake Size does nothing"); return good; }();
    return ok;
}
// Only after a size changed. The bit asks the game to make the discs anew itself, in its own physics step; nothing of them is written here.
void resizeDiscs(const Rig& r) {
    if (!discCode()) return;
    NC_TRY {
        const auto call = [](uintptr_t fn, uintptr_t on) { reinterpret_cast<void (*)(uintptr_t)>(fn)(on); };
        call(base() + kTracksFn, r.comp);
        auto* flags = reinterpret_cast<volatile LONG*>(r.comp + 0x10);
        InterlockedAnd(flags, ~LONG(0x800));
        InterlockedOr(flags, LONG(0x100));
        uintptr_t body = 0, cache = 0, table = 0, make = 0;
        if (const uintptr_t physics = compOf(kPhysicsFn, r.ecs); physics && peek(physics + 0x1D8, &body, 8) && body > 0x10000 && !(body >> 47)) call(base() + kBoundsDirtyFn, body);
        if (peek(r.comp + 0xC0, &cache, 8) && cache > 0x10000 && peek(cache, &table, 8) && peek(table + 16, &make, 8) && make > base() && make < base() + 0x0B06D000u) call(make, cache);
    } NC_EXCEPT(0) { util::log("stance: a car's tire discs couldn't be made anew"); }
}
// The brakes as they are drawn: front left, front right, rear left, rear right, then the middle ones.
constexpr uint32_t kDisc[10] = {0x27A43B6Eu, 0x72A66051u, 0x5BC0A3A6u, 0x2FBA5A7Au, 0x11C3334Cu, 0x69E3EA27u, 0xFF7E0EC2u, 0x602CD6B9u, 0x32E87596u, 0xE300DC5Fu};
constexpr uint32_t kCaliper[10] = {0x5E3725D4u, 0x7DE64C7Eu, 0x6271AE61u, 0xC1505321u, 0x658E2A03u, 0xCD746189u, 0x77CECE84u, 0x95AF7200u, 0x0CAD783Bu, 0x87F5D68Du};
struct Drawn { uint32_t room = 16, n = 0; uintptr_t at[16] = {}; };
bool drawnAt(uintptr_t veh, uint32_t bone, Drawn* d) {
    *d = Drawn{};
    uintptr_t draw = 0;
    if (!peek(veh + 0x28, &draw, 8) || draw < 0x10000 || (draw >> 47)) return false;
    NC_TRY { reinterpret_cast<void (*)(uintptr_t, uint32_t, Drawn*)>(base() + kFindFn)(draw, bone, d); } NC_EXCEPT(0) { return false; }
    return d->n > 0 && d->n <= 16;
}
bool brakeSize(uintptr_t veh, uint32_t bone, float* s) {
    Drawn d;
    if (!drawnAt(veh, bone, &d) || !peek(d.at[0] + 0x20, s, 16)) return false;
    for (int i = 0; i < 4; ++i) if (!std::isfinite(s[i])) return false;
    return s[1] > 0.01f && s[1] < 20.f && s[2] > 0.01f && s[2] < 20.f;
}
int readBrakes(Car& c) {  // how many there are; kept from the first time that found any
    if (c.brakes.found && c.braked) return c.brakes.found;
    vmods::Info in;
    if (!brakeCode() || !vmods::inspect(Entity(c.v), &in) || !in.vehicle) return 0;
    BrakeStock b;
    for (int i = 0; i < 10; ++i) {
        b.found += (b.hasDisc[i] = brakeSize(in.vehicle, kDisc[i], b.disc[i])) ? 1 : 0;
        b.found += (b.hasCaliper[i] = brakeSize(in.vehicle, kCaliper[i], b.caliper[i])) ? 1 : 0;
    }
    if (b.found > c.brakes.found) c.brakes = b;
    return c.brakes.found;
}
void sizeBrake(uintptr_t veh, uint32_t bone, const float* stock, float times, bool disc) {  // round: full size; thick: a third of it, so they stay like brakes
    Drawn d;
    if (!drawnAt(veh, bone, &d)) return;
    const float thick = 1.f + (times - 1.f) * 0.35f, want[4] = {stock[0] * thick, stock[1] * times, stock[2] * times, disc ? stock[3] * thick : stock[3]};
    for (uint32_t i = 0; i < d.n; ++i) {
        float is[4] = {};
        if (peek(d.at[i] + 0x20, is, 16) && (std::fabs(is[0] - want[0]) > 5e-4f || std::fabs(is[1] - want[1]) > 5e-4f || std::fabs(is[2] - want[2]) > 5e-4f)) poke(d.at[i] + 0x20, want, 16);
    }
}
void brakes(Car& c, const Rig& r) {
    const bool on = c.t.braked();
    if ((!on && !c.braked) || !brakeCode()) return;
    if (!c.braked && !readBrakes(c)) return;  // not drawn yet: again in half a second
    const auto times = [&](bool rear) { return on ? std::clamp(c.t.brakes[rear], 0.50f, 2.20f) : 1.f; };
    for (int i = 0; i < r.n; ++i) for (Held& h : c.w) {  // the size the game itself uses when it draws the wheels anew
        if (h.w != r.w[i].w) continue;
        if (!h.brakeRead) h.brakeRead = peek(h.w + 0x12A4, &h.brake, 4) && std::isfinite(h.brake);
        if (!h.brakeRead) continue;
        const float t = times(r.w[i].rear), want = t == 1.f ? h.brake : (h.brake > 0.05f && h.brake < 5.f ? h.brake : 1.f) * t;
        float is = 0;
        if (peek(h.w + 0x12A4, &is, 4) && is != want) poke(h.w + 0x12A4, &want, 4);
    }
    for (int i = 0; i < 10; ++i) {
        if (c.brakes.hasDisc[i]) sizeBrake(r.veh, kDisc[i], c.brakes.disc[i], times(i > 1), true);
        if (c.brakes.hasCaliper[i]) sizeBrake(r.veh, kCaliper[i], c.brakes.caliper[i], times(i > 1), false);
    }
    c.braked = on;
}
