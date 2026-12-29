// Real performance numbers in the Mod Shop: Real Garages VI, korpsicle, d68de87, MIT (licenses/ported/tune.txt): plugin/rgvi_perf.cpp. The game's own test drive of a car
// with the parts it has on, the one its mod shop shows. It only reads: the four job records are ours, set up by the game's function for that and stepped right after
// the game stepped its own, in the same place. A job holds the car's id, never a pointer. The states and who may touch the records are the source's.
constexpr uintptr_t kStepperRva = 0x00D95330, kStepRva = 0x00D95960, kSetupRva = 0x0582FD40, kVehicleRva = 0x00D35050;
constexpr uint8_t kStepperStart[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x48, 0x01, 0x00, 0x00, 0x48, 0x8D, 0x4C, 0x24, 0x28};
constexpr uint8_t kStepStart[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0xB8, 0x02, 0x00, 0x00, 0xC5, 0x78, 0x29, 0xBC, 0x24};
constexpr uint8_t kSetupStart[] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCE, 0x41, 0xBA, 0xFF, 0xFF, 0x01, 0x00, 0x48, 0x89, 0xD0, 0x31, 0xD2, 0xC5, 0xF8, 0x57, 0xC0, 0x44};
constexpr uint8_t kVehicleStart[] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8, 0x76, 0x22, 0x70, 0xFF, 0x48, 0x85, 0xC0, 0x74, 0x1E, 0x48, 0x89, 0xC6, 0x48, 0x8B, 0x00, 0xBA, 0xA9, 0xAA};
using StepperFn = void (*)();
using StepFn = uint8_t (*)(void* job);
using SetupFn = void* (*)(void* job, void* vehicle, uint32_t set, uint8_t stock, char boost);
using VehicleFn = void* (*)(const void* handle);
struct alignas(32) TestJob {  // 0x8C bytes in the game; room to spare
    uint8_t raw[0xC0];
    float f(size_t at) const { float v; memcpy(&v, raw + at, 4); return std::isfinite(v) ? v : 0.f; }
};
constexpr size_t kRatings = 0x08, kRawSpeed = 0x20;
constexpr int kJobs = 4, kMaxSteps = 400;  // road, off-road, stock road, stock off-road; steps per job: a car that goes away never finishes
StepperFn g_stepperWas = nullptr;
StepFn g_step = nullptr;
SetupFn g_setup = nullptr;
VehicleFn g_vehicleOf = nullptr;
TestJob g_jobs[kJobs];
enum : int { IDLE, READY, STEPPING, DONE, FAILED, BROKEN };  // the script thread owns IDLE and DONE, the game's threads READY
std::atomic<int> g_state{IDLE};
int g_at = 0, g_steps = 0;  // guarded by STEPPING
std::atomic<uint32_t> g_inFlight{0};
int g_hookId = 0, g_numbersOn = 0;  // g_numbersOn: 0 not tried, 1 on, -1 not possible
BOOL (*g_unhookFn)(int) = nullptr;
int stepOnce(TestJob* job) {  // 1 done, 0 again, -1 the game's code failed
    NC_TRY { return g_step(job) ? 1 : 0; } NC_EXCEPT(0) { return -1; }
    return -1;
}
void onStepper() {  // the game may run this on several threads at once: one of them takes ours, the others go on
    g_inFlight.fetch_add(1, std::memory_order_acq_rel);
    g_stepperWas();
    int ready = READY;
    if (g_state.compare_exchange_strong(ready, STEPPING, std::memory_order_acquire)) {
        const int r = stepOnce(&g_jobs[g_at]);
        int next = READY;
        if (r < 0) next = BROKEN;
        else if (r == 1) {
            g_steps = 0;
            if (++g_at == kJobs) next = DONE;
        } else if (++g_steps > kMaxSteps) next = FAILED;
        g_state.store(next, std::memory_order_release);
    }
    g_inFlight.fetch_sub(1, std::memory_order_acq_rel);
}
bool numbersReady() {  // the hook goes in the first time the Mod Shop shows a car
    if (g_numbersOn) return g_numbersOn > 0;
    g_numbersOn = -1;
    int (*hook)(HMODULE, void*, void*, void**, const void*, int) = nullptr;
    if (const HMODULE m = GetModuleHandleW(L"ViceHook.dll")) {
        const auto get = [m](auto& to, const char* name) { to = reinterpret_cast<std::remove_reference_t<decltype(to)>>(reinterpret_cast<void*>(GetProcAddress(m, name))); };
        get(hook, "hookInstall"); get(g_unhookFn, "hookRemove");
    }
    if (!hook || !g_unhookFn || !sig(kStepperRva, kStepperStart) || !sig(kStepRva, kStepStart) || !sig(kSetupRva, kSetupStart) || !sig(kVehicleRva, kVehicleStart)) {
        util::log("tune: the game's performance test isn't where 1.0.2.1 has it: no numbers in the Mod Shop");
        return false;
    }
    g_step = reinterpret_cast<StepFn>(base() + kStepRva);
    g_setup = reinterpret_cast<SetupFn>(base() + kSetupRva);
    g_vehicleOf = reinterpret_cast<VehicleFn>(base() + kVehicleRva);
    g_hookId = hook(::g_module, reinterpret_cast<void*>(base() + kStepperRva), reinterpret_cast<void*>(&onStepper), reinterpret_cast<void**>(&g_stepperWas), kStepperStart, int(sizeof kStepperStart));
    if (g_hookId <= 0) { g_hookId = 0; util::log("tune: another mod has the game's performance test: no numbers in the Mod Shop"); return false; }
    g_numbersOn = 1;
    util::log("tune: the game's performance test is read");
    return true;
}
void numbersUnhook() {
    if (g_hookId > 0 && g_unhookFn) g_unhookFn(g_hookId);
    g_hookId = 0;
    if (g_numbersOn > 0) g_numbersOn = 0;
    for (int i = 0; i < 2000 && g_inFlight.load(std::memory_order_acquire); ++i) Sleep(1);
    if (!g_inFlight.load(std::memory_order_acquire)) return;
    HMODULE pinned = nullptr;  // a call is still inside: this DLL's code has to stay where it is
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&numbersUnhook), &pinned);
}
bool setUp(const Vehicle& v) {
    NC_TRY {
        void* car = g_vehicleOf(&v);
        if (!car) return false;
        for (int i = 0; i < kJobs; ++i) {
            memset(&g_jobs[i], 0, sizeof(TestJob));
            g_setup(&g_jobs[i], car, uint32_t(i & 1), uint8_t(i >> 1), 0);
        }
        return true;
    } NC_EXCEPT(0) { return false; }
    return false;
}
bool takeBack() {  // the records back from the game's threads; false while one is in the middle of a step
    int s = g_state.load(std::memory_order_acquire);
    if (s == STEPPING || s == BROKEN) return false;
    return g_state.compare_exchange_strong(s, IDLE, std::memory_order_acquire);
}
struct Numbers { bool have = false, stock = false; float road[2] = {}, bar[2][6] = {}; int off[2] = {}; };  // [0] as it is, [1] as it came
struct Shown {
    Vehicle v;
    uint32_t parts = 0;
    double lookAt = 0, askAt = 0, askedAt = 0;
    int tries = 0;
    bool asked = false;
    Numbers n;
    float eased[6] = {};
} g_shown;
void takeNumbers(Numbers& n) {
    const auto set = [&](int k, const TestJob& road, const TestJob& off) {
        const auto r = [](const TestJob& j, int i) { return j.f(kRatings + size_t(i) * 4); };  // overall, speed, handling, acceleration, braking, armor
        n.road[k] = std::round(r(road, 0));
        n.off[k] = int(std::lround(r(off, 0)));
        const float bars[6] = {r(road, 1) / 100.f, r(road, 3) / 100.f, r(road, 2) / 100.f, r(off, 2) / 100.f, r(road, 4) / 100.f, r(road, 5) * 10.f};
        for (int i = 0; i < 6; ++i) n.bar[k][i] = std::clamp(bars[i], 0.f, 99.f);
    };
    n = Numbers{};
    if (!(g_jobs[0].f(kRawSpeed) > 0 && g_jobs[1].f(kRawSpeed) > 0)) return;  // a car that isn't fully there "finishes" with nothing measured
    n.have = true;
    set(0, g_jobs[0], g_jobs[1]);
    n.stock = g_jobs[2].f(kRawSpeed) > 0 && g_jobs[3].f(kRawSpeed) > 0;
    if (n.stock) set(1, g_jobs[2], g_jobs[3]);
}
constexpr uint32_t kUp = 0x5DE6ACFFu, kDown = 0xFF746BFFu;
void drawNumbers(float dt) {
    const Numbers& n = g_shown.n;
    if (!n.have || ui::hidden()) return;
    const ui::PanelLook& L = ui::panelLook();
    const float w = ui::PX(330), pad = ui::PX(18), x = panelX(w), y = 0.30f, rowH = ui::PY(38), head = ui::PY(86), h = head + rowH * 6.f + ui::PY(10);
    ui::rect(x, y, w, h, solid(L.panel));
    ui::rect(x, y, w, ui::PY(3), ui::accent());
    const auto change = [&](float now, float was, const char* f, float right, float cy, float size) {
        if (!n.stock) return;
        const std::string s = util::fmt(f, now - was);
        if (s.find_first_of("123456789") != std::string::npos) ui::text(s, right, cy, size, now > was ? kUp : kDown, 2);
    };
    const auto rating = [&](const char* name, float at, float now, float was) {
        ui::text(i18n::tr(name), at, y + ui::PY(24), 0.0135f, L.textDim, 0);
        const std::string s = util::fmt("%.0f", now);
        ui::text(s, at, y + ui::PY(54), 0.029f, L.text, 0);
        change(now, was, "%+.0f", at + ui::textWidth(s, 0.029f) + ui::PX(48), y + ui::PY(57), 0.0140f);
    };
    rating("Road", x + pad, n.road[0], n.road[1]);
    rating("Off-Road", x + w * 0.53f, float(n.off[0]), float(n.off[1]));
    static const char* const kNames[6] = {"Speed", "Acceleration", "Handling", "Off-Road Handling", "Braking", "Armor"};
    const float left = x + pad, bw = w - 2.f * pad;
    for (int i = 0; i < 6; ++i) {
        const float cy = y + head + rowH * float(i) + ui::PY(10), by = cy + ui::PY(14), now = n.bar[0][i], was = n.bar[1][i];
        float& e = g_shown.eased[i];
        e += (now - e) * (1.f - std::exp(-9.f * dt));
        ui::text(i18n::tr(kNames[i]), left, cy, 0.0135f, L.textDim, 0);
        ui::text(util::fmt("%.1f", now), left + bw, cy, 0.0145f, L.text, 2);
        change(now, was, "%+.1f", left + bw - ui::PX(42), cy, 0.0130f);
        ui::rect(left, by, bw, ui::PY(5), L.track);
        if (e > 0.02f) ui::rect(left, by, bw * std::min(1.f, e / 10.f), ui::PY(5), ui::accent());
        if (n.stock) ui::rect(left + bw * std::min(1.f, was / 10.f) - ui::PX(1), by - ui::PY(3), ui::PX(2), ui::PY(11), L.text);  // as it came
    }
}
void numbersTick(double now, float dt) {
    const Vehicle v = game::vehicle();
    static bool s_was = false;
    const bool show = vshop::nocatPerfPage() && game::exists(v) && numbersReady() && g_state.load(std::memory_order_acquire) != BROKEN;
    if (!show) { s_was = false; return; }
    Shown& s = g_shown;
    if (!s_was || !(s.v == v)) {
        if (!(s.v == v)) s = Shown{}, s.v = v;
        s_was = true;
        s.parts = partsSum(v);
        s.askAt = now; s.tries = 0;
    }
    if (now >= s.lookAt) {
        s.lookAt = now + 0.3;
        if (const uint32_t p = partsSum(v); p != s.parts) s.parts = p, s.askAt = now + 0.15, s.tries = 0;  // on the car a moment after it was asked for
    }
    const int st = g_state.load(std::memory_order_acquire);
    if (s.askAt > 0 && now >= s.askAt) {  // a new ask takes the place of the one under way
        if (takeBack()) {
            s.askAt = 0;
            s.asked = setUp(v);
            if (s.asked) { g_at = g_steps = 0; s.askedAt = now; g_state.store(READY, std::memory_order_release); }
            else if (++s.tries < 3) s.askAt = now + 1.0;
        }
    } else if (s.asked && st == DONE) {
        const bool first = !s.n.have;
        takeNumbers(s.n);
        s.asked = false;
        g_state.store(IDLE, std::memory_order_release);
        if (first) std::copy(s.n.bar[0], s.n.bar[0] + 6, s.eased);
        if (!s.n.have && ++s.tries < 3) s.askAt = now + 1.0;
    } else if (s.asked && (st == FAILED || (st == READY && now - s.askedAt > 4.0)) && takeBack()) {
        s.asked = false;
        s.n.have = false;
        if (++s.tries < 3) s.askAt = now + 1.0;
    }
    drawNumbers(dt);
}
