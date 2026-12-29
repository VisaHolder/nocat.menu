// Dyno: Maze Dyno, maze179 (rfg533), 93dab93 and 336164b, MIT (licenses/ported/tune.txt). The sums are its Dyno.h (ported_tune_dyno.inl), the feeding is its MazeDyno.cpp: one sample a
// frame, the mass from ViceHook, revs and gears from our tachometer's reading. Its phone screens, times and updater are left out: the times are on Performance Tests.
std::map<uint64_t, dyno::Runs> g_runs;  // by model, until the game closes
dyno::Run g_run;
Vehicle g_runCar;
uint64_t g_runModel = 0, g_graphModel = 0;
double g_runTime = 0, g_graphUntil = 0;
int g_dynoPage = -1;
bool readRun(const Vehicle& v, drive::Car* c, drive::Input* in) {
    const char* why = nullptr;
    return drive::inspectCar(v, *c, *in, why) && in->rpm >= 0;
}
float massOf(const Vehicle& v) { float m = 0; return g_handGet && g_handGet(v, kMass, &m) && std::isfinite(m) && m > 20.f ? m : 0.f; }
dyno::Runs* runsHere() {
    const Vehicle v = game::vehicle();
    const uint64_t model = game::exists(v) ? game::modelOf(v) : g_graphModel;
    const auto it = g_runs.find(model);
    return it == g_runs.end() || !it->second.hasLast ? nullptr : &it->second;
}
void dynoStart() {
    if (g_run.Active()) { g_run.Cancel(); return util::notify("Dyno run stopped"); }
    const Vehicle v = game::vehicle();
    drive::Car c;
    drive::Input in;
    if (!game::driverSeat() || !game::exists(v)) return util::notify("Get in the driver's seat first");
    if (!readRun(v, &c, &in) || !massOf(v)) return util::notify("This vehicle's engine can't be measured");
    g_run.Arm();
    g_runCar = v;
    g_runModel = game::modelOf(v);
    g_runTime = 0;
    g_graphUntil = 0;
    ui::close();
}
void dynoKeep() {
    dyno::Runs* r = runsHere();
    if (!r) return util::notify("Do a run in this car first");
    r->ChangeBase();
    util::notify(r->hasBase ? "Baseline kept: the next runs are compared with it" : "Baseline removed");
}
void dynoDone(double now) {
    if (g_run.state != dyno::DONE) return util::notify("Too short: hold full gas through a few gears");
    if (!g_run.result.valid) {
        for (const auto& s : g_run.stretches) util::log("tune: dyno: no graph: gear %d, %d samples, %.0f to %.0f km/h, %.1f rpm for each m/s, gearbox %.3f", s.gear, s.samples, s.from * dyno::KMH, s.to * dyno::KMH, s.low, s.ratio);
        return util::notify("No clean pull in that run. Try a longer, straight road");
    }
    dyno::Runs& runs = g_runs[g_runModel];
    runs.Add(g_run.result);
    const dyno::Result& r = runs.last;
    util::log("tune: dyno: %.0f hp at %.0f rpm, %.0f Nm at %.0f rpm, mass %.0f kg%s", r.peakPower / dyno::HP, r.peakPowerRpm, r.peakTorque, r.peakTorqueRpm, r.mass, r.partial ? ", not full power" : "");
    g_graphModel = g_runModel;
    g_graphUntil = now + 14.0;
}
void dynoFeed(double now) {
    if (!g_run.Active()) return;
    const float step = MISC::GET_FRAME_TIME();
    drive::Car c;
    drive::Input in;
    if (!game::driverSeat() || !(game::vehicle() == g_runCar) || !game::exists(g_runCar) || ENTITY::IS_ENTITY_DEAD(game::me())) { g_run.Cancel(); return util::notify("Dyno run stopped"); }
    if (!(step > 0.f) || !readRun(g_runCar, &c, &in)) return;  // no time passes while the game is paused
    const float mass = massOf(g_runCar);
    if (!mass) return;
    g_runTime += step;
    g_run.redline = in.redline;
    if (g_run.state != dyno::RUNNING)
        for (int gear = 1; gear < 12; ++gear) {
            uintptr_t at = 0;
            float ratio = 0;
            const int i = c.first + gear - 1;
            g_run.ratios[gear] = i < c.count && peek(c.box + 0x28, &at, 8) && peek(at + 4 * uintptr_t(i), &ratio, 4) && std::isfinite(ratio) && ratio > 0 ? ratio : 0;
        }
    const dyno::Sample s{g_runTime, ENTITY::GET_ENTITY_SPEED(g_runCar), game::coords(g_runCar).z, in.rpm, in.current, in.target != in.current};
    bool ended = g_run.Feed(s, mass);
    if (g_run.state == dyno::BRAKING) g_run.EndBraking(), ended = true;  // Braking Distance is a test of its own
    if (ended) dynoDone(now);
}
void line(float x0, float y0, float x1, float y1, float px, uint32_t c) { ::drawLine(x0, y0, x1, y1, px / 1080.f, c); }
void drawRun() {
    if (!g_run.Active() || ui::hidden() || ui::isOpen()) return;
    const auto say = [](const std::string& t, float cy, float size, uint32_t c) {
        ui::text(t, 0.5f + ui::PX(2), cy + ui::PY(2), size, 0x000000B0u, 1);
        ui::text(t, 0.5f, cy, size, c, 1);
    };
    if (g_run.state != dyno::RUNNING) return say(i18n::tr(g_run.state == dyno::STOPPING ? "Stop the car" : "Full gas!"), 0.165f, 0.034f, g_run.state == dyno::STOPPING ? 0xFFFFFFFFu : ui::accent());
    say(util::fmt("%.1f s", g_run.Seconds()), 0.165f, 0.034f, 0xFFFFFFFFu);
    say(i18n::tr("Hold full gas"), 0.198f, 0.017f, 0xFFFFFFFFu);
}
void drawGraph(const dyno::Runs& runs) {
    const dyno::Result& r = runs.last;
    const dyno::Result* other = runs.Other();
    if (other && !other->valid) other = nullptr;
    if (!r.valid || ui::hidden()) return;
    const ui::PanelLook& L = ui::panelLook();
    const float w = ui::PX(560), h = ui::PY(430), x = panelX(w), y = 0.28f, pad = ui::PX(18);
    const uint32_t power = ui::accent(), twist = L.text, faint = 0xFFFFFF00u;
    ui::rect(x, y, w, h, solid(L.panel));
    ui::rect(x, y, w, ui::PY(3), ui::accent());
    // the peaks, in the colour of their line
    const auto peak = [&](float at, uint32_t c, const char* name, const std::string& v, float rpm) {
        ui::rect(at, y + ui::PY(24) - ui::PY(2), ui::PX(16), ui::PY(4), c);
        ui::text(i18n::tr(name), at + ui::PX(24), y + ui::PY(24), 0.0135f, L.textDim, 0);
        ui::text(v, at, y + ui::PY(54), 0.027f, L.text, 0);
        ui::text(util::fmt(i18n::tr("at %.0f rpm").c_str(), rpm), at, y + ui::PY(80), 0.0125f, L.textDim, 0);
    };
    peak(x + pad, power, "Power", util::fmt(r.partial ? "%.0f+ hp" : "%.0f hp", r.peakPower / dyno::HP), r.peakPowerRpm);
    peak(x + w * 0.52f, twist, "Torque", util::fmt(r.partial ? "%.0f+ Nm" : "%.0f Nm", r.peakTorque), r.peakTorqueRpm);
    const float gx = x + ui::PX(56), gy = y + ui::PY(108), gw = w - ui::PX(56) - pad, gh = h - ui::PY(108) - ui::PY(74);
    float top = std::max(r.peakPower / dyno::HP, r.peakTorque), low = r.curve.front().rpm, high = std::max(r.curve.back().rpm, r.redline);
    if (other) top = std::max({top, other->peakPower / dyno::HP, other->peakTorque}), low = std::min(low, other->curve.front().rpm), high = std::max(high, other->curve.back().rpm);
    const float step = top > 1600 ? 500.f : top > 800 ? 200.f : top > 320 ? 100.f : top > 120 ? 50.f : 20.f;
    top = std::ceil(top * 1.05f / step) * step;
    low = std::floor(low / 1000.f) * 1000.f;
    high = std::ceil(high / 1000.f) * 1000.f;
    if (high - low < 1000.f) high = low + 1000.f;
    const auto px = [&](float rpm) { return gx + gw * std::clamp((rpm - low) / (high - low), 0.f, 1.f); };
    const auto py = [&](float v) { return gy + gh * (1.f - std::clamp(v / top, 0.f, 1.f)); };
    for (float v = 0; v <= top + 1; v += step) {
        ui::rect(gx, py(v), gw, ui::PY(1), faint | (v > 0 ? 0x1Cu : 0x50u));
        ui::text(util::fmt("%.0f", v), gx - ui::PX(8), py(v), 0.0120f, L.textDim, 2);
    }
    const float each = high - low > 9000.f ? 2000.f : 1000.f;
    for (float v = low; v <= high + 1; v += each) ui::text(util::fmt("%.0f", v), px(v), gy + gh + ui::PY(15), 0.0120f, L.textDim, 1);
    const auto curve = [&](const dyno::Result& q, bool now) {
        for (size_t i = 1; i < q.curve.size(); ++i) {
            const dyno::Point &a = q.curve[i - 1], &b = q.curve[i];
            const auto dim = [now](uint32_t c) { return now ? c : (c & 0xFFFFFF00u) | 0x66u; };
            line(px(a.rpm), py(a.torque), px(b.rpm), py(b.torque), now ? 3.f : 1.5f, dim(twist));
            line(px(a.rpm), py(a.power / dyno::HP), px(b.rpm), py(b.power / dyno::HP), now ? 3.f : 1.5f, dim(power));
        }
    };
    if (other) curve(*other, false);
    curve(r, true);
    ui::noteDrew();
    std::string foot = i18n::tr(runs.LastIsBase() ? "This run is the baseline" : "First run of this car");
    if (r.partial) foot = i18n::tr("Not full power: change up once more next time");
    else if (other && other->partial) foot = i18n::tr(runs.hasBase ? "The baseline was not full power: nothing to compare" : "The run before was not full power: nothing to compare");
    else if (other) {
        const dyno::Shared d = dyno::Compare(r, *other);
        const char* than = runs.hasBase ? "Baseline" : "Last run";
        foot = d.valid ? util::fmt("%+.0f hp   %+.0f Nm   ", d.power / dyno::HP, d.torque) + i18n::tr(runs.hasBase ? "against the baseline (thin lines)" : "against the run before (thin lines)") : i18n::tr(than) + ": " + i18n::tr("other revs, nothing to compare");
    }
    ui::text(foot, x + pad, y + h - ui::PY(24), 0.0140f, L.text, 0);
}
void dynoTick(double now) {
    dynoFeed(now);
    drawRun();
    if (!g_run.Active() && g_graphUntil > 0 && now >= g_graphUntil) g_graphUntil = 0;
    if (ui::isOpen() ? ui::currentMenu() != g_dynoPage : !(g_graphUntil > 0)) return;
    if (g_run.Active()) return;
    if (!ui::isOpen()) { const auto it = g_runs.find(g_graphModel); if (it != g_runs.end() && it->second.hasLast) drawGraph(it->second); }
    else if (const dyno::Runs* r = runsHere()) drawGraph(*r);
}
void dynoOff() { g_run.Cancel(); g_graphUntil = 0; }
void dynoRows() {
    const int p = pageOf("Performance Tests");
    if (p < 0) return util::log("tune: no page Performance Tests");
    if (!g_handGet) return util::log("tune: this ViceHook can't read a car's mass: no Dyno");
    g_dynoPage = ui::create("Dyno", "vehicle_performance");
    ui::get(g_dynoPage)
        .action("Start a Run", "On a long, straight road: stop, then hold full gas until it stops getting faster. Let go to end.", [] { dynoStart(); })
        .val([] { return g_run.Active() ? i18n::tr("Running") : std::string(); })
        .action("Keep as Baseline", "Compares the next runs of this car with this one, until you close the game. Again removes it.", [] { dynoKeep(); })
        .val([] { const dyno::Runs* r = runsHere(); return i18n::tr(!r ? "No run yet" : r->LastIsBase() ? "This run" : r->hasBase ? "An older run" : "None"); });
    ui::Menu& m = ui::get(p);
    m.link("Dyno", g_dynoPage, "Your car's real power and torque over the revs, compared with the run before.");
    std::rotate(m.items.begin(), m.items.end() - 1, m.items.end());
}
