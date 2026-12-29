// Storm Cloud and Hurricane. Included by ported_storm.cpp.

// ==== Storm Cloud: the game's own thunderhead over our tornado, with its rain and lightning (leonida-viva) ====
// The missions put a big cloud into the sky through a "custom cloud group" of the time cycle. From that project's measurements in the game:
// the cloud moves half of what the position says, with north the other way round, and at (0, 0) the middle of its base is at (2270, -5500).
// The base is a full disc 3600 m in radius. Its height is cloud_height, its top cloud_height_top, and rain_probabiliy (the game spells it so)
// is how much of the base it rains from.
namespace cloud {
namespace {
// Values of the sky that hold. ViceHook's timecycleVarSet lists a modifier for the game, and the game doesn't blend its clouds, rain and lightning
// from modifiers. So, as VISE does it (letilav0, MIT): each frame the game's update fills one array of values, and right after it ours go in.
namespace held {
constexpr uint32_t kUpdate = 0x052A9590, kFrame = 0x0AB468C0 + 0x2480, kNames = 0x0764B2C8, kCount = 0x0764B2D0, kMost = 16;
constexpr uint8_t kStart[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x48};
using Update = uint64_t (*)(void*);
Update g_was = nullptr;
int g_hook = 0;
bool g_asked = false;
std::atomic<uint64_t> g_slots[kMost]{};  // 0: free. Else the value's bits, then its place in the array + 1: one write, never half of it
std::atomic<int> g_inside{0};
uint64_t update(void* a) {
    g_inside.fetch_add(1);
    const uint64_t r = g_was ? g_was(a) : 0;
    auto* const frame = reinterpret_cast<volatile uint32_t*>(static_cast<uint8_t*>(getGameBase()) + kFrame);
    for (auto& slot : g_slots)
        if (const uint64_t v = slot.load(std::memory_order_acquire)) frame[uint32_t(v) - 1] = uint32_t(v >> 32);
    g_inside.fetch_sub(1);
    return r;
}
int placeOf(uint32_t name) {
    const uint8_t* const b = static_cast<const uint8_t*>(getGameBase());
    int at = -1;
    NC_TRY {
        struct Row { uint32_t hash, place; };
        const Row* const rows = *reinterpret_cast<const Row* const*>(b + kNames);
        const uint32_t n = *reinterpret_cast<const uint16_t*>(b + kCount);
        for (uint32_t i = 0; rows && n <= 8192 && i < n && at < 0; ++i) if (rows[i].hash == name && rows[i].place < 8192) at = int(rows[i].place);
    } NC_EXCEPT(1) { at = -1; }
    return at;
}
bool ready() {
    if (g_asked) return g_hook > 0;
    g_asked = true;
    const HMODULE m = GetModuleHandleW(L"ViceHook.dll");
    const auto hook = m ? reinterpret_cast<int (*)(HMODULE, void*, void*, void**, const void*, int)>(reinterpret_cast<void*>(GetProcAddress(m, "hookInstall"))) : nullptr;
    if (hook && getGameBase() && getGameVersion() == KEROSENE_GAME_BUILD)
        g_hook = hook(::g_module, static_cast<uint8_t*>(getGameBase()) + kUpdate, reinterpret_cast<void*>(&update), reinterpret_cast<void**>(&g_was), kStart, int(sizeof kStart));
    if (g_hook <= 0) util::log("storm cloud: the sky's values can't be held (%d)", g_hook);
    return g_hook > 0;
}
bool set(uint32_t name, float v) {
    const int place = ready() ? placeOf(name) : -1;
    if (place < 0) return false;
    uint32_t bits = 0;
    std::memcpy(&bits, &v, 4);
    const uint64_t now = uint64_t(bits) << 32 | uint32_t(place + 1);
    std::atomic<uint64_t>* room = nullptr;
    for (auto& slot : g_slots) {
        const uint64_t is = slot.load();
        if (uint32_t(is) == uint32_t(place + 1)) return slot.store(now, std::memory_order_release), true;
        if (!is && !room) room = &slot;
    }
    return room ? (room->store(now, std::memory_order_release), true) : false;
}
void clear(uint32_t name) {
    const int place = placeOf(name);
    if (place >= 0) for (auto& slot : g_slots) if (uint32_t(slot.load()) == uint32_t(place + 1)) slot.store(0);
}
void out() {  // unload
    for (auto& slot : g_slots) slot.store(0);
    if (g_hook <= 0) return;
    if (const HMODULE m = GetModuleHandleW(L"ViceHook.dll"))
        if (const auto unhook = reinterpret_cast<BOOL (*)(int)>(reinterpret_cast<void*>(GetProcAddress(m, "hookRemove")))) unhook(g_hook);
    g_hook = 0;
    for (int i = 0; g_inside.load() && i < 200; ++i) Sleep(1);
}
}  // namespace held
constexpr float kX = 2270.f, kY = -5500.f, kRadius = 3600.f;
constexpr int kShapes[] = {5, 1, 2};
constexpr float kTop = 3000.f;
const char* const kBase = "local_atmosphere_cloud_height";
const char* const kTopName = "local_atmosphere_cloud_height_top";
const char* const kRain = "local_atmosphere_rain_probabiliy";
bool g_want = false;  // the row; nothing happens without the tornado
std::map<std::string, float> g_held;
bool g_up = false;
int g_group = -1, g_shape = 5;
float g_density = 0, g_base = 0, g_top = 0, g_rain = 0;      // now
float g_wasBase = 0, g_wasTop = 0, g_wasRain = 0;            // the game's, before
float g_offX = 0, g_offY = 0, g_x = 0, g_y = 0;              // from the funnel to the middle of the cloud, and that middle
double g_last = 0, g_next = 0, g_flash = 0, g_failed = -99;

bool get(const std::string& name, float* v) { return yes(vars().get(util::joaat(name.c_str()), v)) && std::isfinite(*v); }
void hold(const std::string& name, float v, float slack) {
    const auto it = g_held.find(name);
    if (it != g_held.end() && std::fabs(it->second - v) <= slack) return;
    if (held::set(util::joaat(name.c_str()), v)) g_held[name] = v;
}
void drop(const std::string& name) {
    const auto it = g_held.find(name);
    if (it == g_held.end()) return;
    held::clear(util::joaat(name.c_str()));
    g_held.erase(it);
}
std::string of(const char* part) { return util::fmt("local_atmosphere_custom_cloud_group_%d_%s", g_group, part); }
}  // namespace

void clear() {
    for (const auto& [name, v] : g_held) held::clear(util::joaat(name.c_str()));
    g_held.clear();
    g_up = false;
    g_density = 0;
}
void unload() { clear(); held::out(); }
bool any() { return g_up || (g_want && *sandbox::nocatTornado()); }

namespace {
bool start(double now) {
    if (now - g_failed < 10.0 || !vars().ok()) return false;
    if (!held::ready()) { g_failed = now; return false; }
    g_group = -1;
    for (const int g : {1, 0}) {  // one the game isn't using
        float d = 0;
        if (g_group < 0 && get(util::fmt("local_atmosphere_custom_cloud_group_%d_density", g), &d) && d < 0.02f) g_group = g;
    }
    if (g_group < 0 || !get(kBase, &g_wasBase) || !get(kTopName, &g_wasTop) || !get(kRain, &g_wasRain)) {
        g_failed = now;
        util::log("storm cloud: this game has no free cloud group (%d)", g_group);
        return false;
    }
    g_base = g_wasBase, g_top = g_wasTop, g_rain = g_wasRain;
    g_density = 0;
    g_shape = kShapes[rand() % int(std::size(kShapes))];
    // The funnel hangs near the edge of the base, beside the rain, so there is bright sky behind it. The cloud goes away from you.
    const Vector3 d = game::rotToDir(CAM::GET_GAMEPLAY_CAM_ROT(2));
    const float l = std::sqrt(d.x * d.x + d.y * d.y), ux = l < 0.1f ? 0.f : d.x / l, uy = l < 0.1f ? 1.f : d.y / l;
    const float edge = kRadius - 1300.f, side = edge * 0.913f, back = edge * 0.408f;
    g_offX = -(uy * side - ux * back), g_offY = -(-ux * side - uy * back);
    g_up = true;
    g_last = now, g_next = 0, g_flash = now + 5.0;
    util::log("storm cloud: group %d, the game's base %.0f m, top %.0f m, rain %.2f", g_group, g_wasBase, g_wasTop, g_wasRain);
    return true;
}
float toward(float v, float to, float step) { return v + std::clamp(to - v, -step, step); }
}  // namespace

void tick(double now) {
    Vector3 foot{};
    float height = 0;
    const bool there = sandbox::nocatTornadoAt(&foot, &height);
    // A mission may want that cloud for itself, and in a hurricane the whole sky is one already.
    if (g_up && (mission() || !game::exists(game::me()))) return clear();
    const bool on = g_want && there && !mission() && !weather::storming();
    if (!g_up && (!on || !start(now))) return;
    const float dt = float(std::clamp(now - g_last, 0.0, 0.1));
    g_last = now;
    const bool rain = !ported_snow::isOn() && !weather::rainPicked();  // those two have the rain
    g_density += std::clamp((on ? 1.f : 0.f) - g_density, -dt / 25.f, dt / 9.f);
    g_base = toward(g_base, on ? std::clamp(foot.z + height + 120.f, 240.f, 900.f) : g_wasBase, 45.f * dt);
    g_top = toward(g_top, on ? kTop : g_wasTop, 200.f * dt);
    // 0.09 has a curtain on one side under a cloudy sky; under a clear one it takes more. Where it rains already nothing changes.
    g_rain = toward(g_rain, !on || g_wasRain > 0.05f ? g_wasRain : g_wasTop - g_wasBase > 600.f ? 0.09f : 0.3f, 0.12f * dt);
    if (!on && g_density <= 0.004f && std::fabs(g_base - g_wasBase) < 2.f && std::fabs(g_top - g_wasTop) < 12.f && std::fabs(g_rain - g_wasRain) < 0.01f) return clear();
    if (on) g_x = foot.x + g_offX, g_y = foot.y + g_offY;
    if (!rain) drop(kRain);
    const bool bolts = on && g_density > 0.3f;
    if (bolts && now >= g_flash) {
        g_flash = now + rnd(6.f, 12.f);
        const float a = rnd(0.f, 6.2831853f), r = 1500.f * std::sqrt(rnd(0.f, 1.f));
        MISC::_FORCE_LIGHTNING_FLASH_AT_COORDS(game::vec(g_x + std::cos(a) * r, g_y + std::sin(a) * r, g_base));
    }
    if (now < g_next) return;
    g_next = now + 0.1;
    hold(of("index"), float(g_shape), 0.002f);
    hold(of("position_x"), 2.f * (g_x - kX), 1.f);
    hold(of("position_y"), -2.f * (g_y - kY), 1.f);
    hold(of("density"), g_density, 0.004f);
    hold(kBase, g_base, 1.f);
    hold(kTopName, g_top, 5.f);
    if (rain) hold(kRain, g_rain, 0.005f);
    if (bolts) {
        hold("vfx_lightning_chance", 0.9f, 0.02f);
        hold("vfx_lightning_distance_min", 600.f, 1.f);
        hold("vfx_lightning_distance_max", 6500.f, 1.f);
    } else {
        for (const char* n : {"vfx_lightning_chance", "vfx_lightning_distance_min", "vfx_lightning_distance_max"}) drop(n);
    }
}

void rows(ui::Menu& m) {
    m.toggle("Storm Cloud", &g_want, "A dark storm cloud with rain and lightning hangs over the tornado and moves with it.");
}
}  // namespace cloud

// ==== Hurricane: a warning, the storm in four steps, lightning, and calm again (Bad Hurricane) ====
namespace hurricane {
namespace {
struct Step { const char* weather; float fade, lasts; const char* text; };  // seconds; lasts 0: until it's switched off
constexpr Step kSteps[] = {{"am_mixed", 8.f, 12.f, "Hurricane warning for all of Leonida"},
                           {"am_heavyrain", 10.f, 15.f, "Get off the roads"},
                           {"am_thunder_storm", 8.f, 15.f, "Landfall in seconds"},
                           {"hurricane", 6.f, 0.f, nullptr}};
constexpr int kLast = int(std::size(kSteps)) - 1;
constexpr float kCalm = 15.f, kText = 8.f;  // s
constexpr uint32_t kRed = 0xFF4D5EFFu, kDim = 0x7A1620FFu;
bool g_want = false;
int g_step = -1;  // -1 no storm, kLast + 1 calming down
double g_next = 0, g_flash = 0, g_look = 0, g_textUntil = 0;
std::string g_text;

bool snows() { return ported_snow::isOn() || weather::snowPicked(); }
void say(const char* text, double now) { g_text = text, g_textUntil = now + kText; }
void go(int step, double now) {
    g_step = step;
    const Step& s = kSteps[step];
    weather::stormStep(s.weather, s.fade);
    if (s.text) say(s.text, now);
    g_next = now + s.lasts;
    if (step == kLast) g_flash = now + 4.0;
    util::log("hurricane: step %d, %s", step + 1, s.weather);
}
void toggle() {
    const double now = util::now();
    if (g_want) {
        if (const char* why = mission() ? "Not during a mission" : snows() ? "Turn the snow off first" : weather::stormTaken() ? "Another storm is on already" : nullptr) {
            g_want = false;
            return util::notify("%s", why);
        }
        go(0, now);
    } else if (g_step >= 0 && g_step <= kLast) {
        g_step = kLast + 1;
        g_next = now + kCalm + 1.0;
        weather::stormCalm(kCalm);
        say("The storm is passing", now);
    }
}
}  // namespace

void end() {  // now, without the calm
    if (g_step >= 0) weather::stormDone(), util::log("hurricane: over");
    g_step = -1;
    g_want = false;
    g_textUntil = 0;
}
bool any() { return g_step >= 0; }

void tick(double now) {
    if (g_step < 0) return;
    if (!weather::storming()) {  // another weather was picked in the menu, or Back to Normal Weather: that one stays
        g_step = -1, g_want = false, g_textUntil = 0;
        return;
    }
    if (mission() || snows() || !game::exists(game::me())) return end();  // snow switched on meanwhile has the sky
    if (now < g_textUntil && !ui::hidden()) modes::bar(g_text, g_step > kLast ? ui::accent() : std::fmod(now, 1.0) < 0.5 ? kRed : kDim);
    if (now >= g_look) g_look = now + 0.5, weather::stormLook();
    if (g_step > kLast) {
        if (now >= g_next) end();
    } else if (g_step == kLast) {
        if (now < g_flash) return;
        g_flash = now + rnd(4.f, 11.f);
        MISC::FORCE_LIGHTNING_FLASH();
    } else if (now >= g_next) {
        go(g_step + 1, now);
    }
}

void rows(ui::Menu& m) {
    m.toggle("Hurricane", &g_want, "A warning, then rain, thunder and the full storm. Off: it calms down and your weather comes back.", [] { toggle(); }).noSave();
}
}  // namespace hurricane
