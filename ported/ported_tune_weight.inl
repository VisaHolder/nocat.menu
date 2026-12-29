// Weight and Gear Length: MazeSpeedworks, maze179 (rfg533), 993f7fe, MIT (licenses/ported/tune.txt): source/MazeSpeedworks.cpp, HoldCar. Its rule is kept: a value that isn't
// the one we set is the car's own (an engine swap, a new gearbox). The shares come from the rows here instead of from shop parts, and only for the car you drive.
// The third one, Brake Balance, is in ported_drive.cpp with the other numbers of that record, so the two never write over each other.
constexpr uint32_t kMass = 0x4BC594CBu;  // VH_HANDLING_MASS
using HandGetFn = BOOL (*)(Vehicle, uint32_t, float*);
using HandSetFn = BOOL (*)(Vehicle, uint32_t, float);
using HandResetFn = void (*)(Vehicle);
HandGetFn g_handGet = nullptr;
HandSetFn g_handSet = nullptr;
HandResetFn g_handReset = nullptr;
int g_weight = 100, g_length = 100;
struct Tuned {
    Vehicle v;
    bool heavy = false;                    // its mass is held
    float mass = 0, massSet = 0;
    double massAt = 0;                     // not read before this
    uint32_t parts = 0;
    float own[16] = {}, ours[16] = {};     // its gears without us; the last ones we set, 0: none
    bool geared = false;
    int tries = 0;                         // at giving its gears back
} g_tuned;
uint32_t partsSum(const Vehicle& v) {  // the same parts in another order: the same number
    uint32_t p[700], sum = 0;
    const int n = std::min(::getVehicleParts(v, p, 700), 700);
    for (int i = 0; i < n; ++i) sum += (p[i] ^ (p[i] >> 15)) * 0x9E3779B1u;
    return n > 0 ? sum + uint32_t(n) : 0;
}
bool nearly(float a, float b) { return std::fabs(a - b) <= 0.0005f * std::max(1.f, std::fabs(b)); }
void massBack(const Vehicle& v) {  // only the mass is ever set through ViceHook, so its reset touches nothing else
    if (!g_tuned.heavy) return;
    g_tuned.heavy = false;
    if (v.valid() && game::exists(v)) g_handReset(v);
}
bool gearsTo(const Vehicle& v, float share) {  // share 1: its own
    drive::Car c;
    drive::Input in;
    const char* why = nullptr;
    uintptr_t at = 0;
    if (!drive::inspectCar(v, c, in, why) || c.cvt || c.count < 1 || c.count > 16 || c.first < 0 || !peek(c.box + 0x28, &at, 8)) return false;
    float now[16] = {};
    if (!peek(at, now, sizeof(float) * size_t(c.count))) return false;
    for (int i = c.first; i < c.count; ++i) if (!(now[i] > 0.f && now[i] < 100.f)) return false;
    Tuned& t = g_tuned;
    t.geared = share != 1.f;
    for (int i = c.first; i < c.count; ++i) {
        if (!(t.ours[i] > 0.f) || !nearly(now[i], t.ours[i])) t.own[i] = now[i];
        const float to = std::clamp(t.own[i] * share, 0.001f, 99.f);
        if (!nearly(now[i], to) || share == 1.f) poke(at + sizeof(float) * size_t(i), &to, sizeof to);
        t.ours[i] = share == 1.f ? 0.f : to;
    }
    return true;
}
bool tunedBack() {  // false: its gearbox can't be read right now, the tick tries again for three seconds
    if (g_tuned.v.valid() && game::exists(g_tuned.v)) {
        massBack(g_tuned.v);
        if (g_tuned.geared && !gearsTo(g_tuned.v, 1.f) && ++g_tuned.tries < 15) return false;
    }
    g_tuned = Tuned{};
    return true;
}
void weightTick(double now) {
    const bool heavy = g_weight != 100 && g_handSet && g_handGet && g_handReset, geared = g_length != 100;
    if (!heavy && !geared && !g_tuned.v.valid()) return;
    static double s_next = 0;
    if (now < s_next) return;
    s_next = now + 0.2;
    const Vehicle v = game::driverSeat() ? game::vehicle() : Vehicle{};
    if ((!heavy && !geared) || !game::exists(v) || (g_tuned.v.valid() && !(g_tuned.v == v))) { if (!tunedBack() || (!heavy && !geared) || !game::exists(v)) return; }
    Tuned& t = g_tuned;
    if (!t.v.valid()) t.v = v, t.parts = partsSum(v);
    if (geared || t.geared) gearsTo(v, geared ? 100.f / float(g_length) : 1.f);
    if (!heavy) return massBack(v);
    if (const uint32_t parts = partsSum(v); parts != t.parts) {  // a part can weigh something: its own mass is read again
        t.parts = parts;
        massBack(v);
        t.massAt = now + 1.0;
    }
    if (now < t.massAt) return;
    if (!t.heavy) {
        float own = 0;
        if (!g_handGet(v, kMass, &own) || !(own > 20.f && own < 200000.f)) { t.massAt = now + 2.0; return; }
        t.mass = own;
        t.massSet = 0;
    }
    const float to = t.mass * float(g_weight) / 100.f;
    if (t.heavy && nearly(to, t.massSet)) return;
    if (g_handSet(v, kMass, to)) t.heavy = true, t.massSet = to;
    else t.massAt = now + 2.0;
}
void weightStock() { g_weight = g_length = 100; }
void weightOff() { weightStock(); tunedBack(); }
void weightRows() {
    if (const HMODULE m = GetModuleHandleW(L"ViceHook.dll")) {
        const auto get = [m](auto& to, const char* name) { to = reinterpret_cast<std::remove_reference_t<decltype(to)>>(reinterpret_cast<void*>(GetProcAddress(m, name))); };
        get(g_handGet, "vehicleHandlingGet"); get(g_handSet, "vehicleHandlingSet"); get(g_handReset, "vehicleHandlingReset");
    }
    const int p = pageOf("Handling");
    if (p < 0) return util::log("tune: no page Handling");
    const bool mass = g_handGet && g_handSet && g_handReset;
    if (!mass) util::log("tune: this ViceHook can't set a car's mass: no Weight");
    addAfter(ui::get(p), "Wheelspin", [mass](ui::Menu& m) {
        const auto stock = [](const int* x) { return [x] { return *x == 100 ? i18n::tr("Stock") : util::fmt("%d%%", *x); }; };
        if (mass) m.integer("Weight", &g_weight, 75, 125, 5, "%d%%", "A lighter car speeds up and stops sooner. A heavier one pushes others aside.").noSave().val(stock(&g_weight));
        m.integer("Gear Length", &g_length, 80, 120, 5, "%d%%", "Shorter gears pull harder but run out sooner. Longer ones are for fast roads.").noSave().val(stock(&g_length));
    });
    for (ui::Item& it : ui::get(p).items)
        if (it.label == "Reset Handling") { const auto was = it.fn; it.fn = [was] { weightOff(); if (was) was(); }; }
}
