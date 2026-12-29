// ======== road vehicles: Keep Engine Running, single windows, the page of seats ======== (included by ported_trains.cpp)
bool g_keep = false;
Vehicle g_kept;
double g_keepNext = 0;
int g_window = 0;
int g_page = -1, g_seatPage = -1;
struct SeatHold { Vehicle v; Ped p; int seat = 0; double until = 0; int fixes = 0; bool flag = false; };
SeatHold g_hold;
void keepBack() {
    if (game::exists(g_kept)) VEHICLE::SET_VEHICLE_KEEP_ENGINE_ON_WHEN_ABANDONED(g_kept, FALSE);
    g_kept = {};
}
void holdBack() {
    if (g_hold.flag) holdSeat(g_hold.p, false);
    g_hold = {};
}
bool carLive() { return g_keep || g_kept.valid() || g_hold.v.valid(); }
void carTick(double now) {
    if ((g_keep || g_kept.valid()) && now >= g_keepNext) {
        g_keepNext = now + .25;
        const Vehicle v = game::vehicle();
        if (!g_keep || (g_kept.valid() && !game::exists(g_kept))) keepBack();
        if (g_keep && v.valid() && !(v == g_kept) && game::driverSeat() && !isTrain(v)) {  // the one you left before is let go
            keepBack();
            VEHICLE::SET_VEHICLE_KEEP_ENGINE_ON_WHEN_ABANDONED(v, TRUE);
            g_kept = v;
        }
    }
    if (g_hold.v.valid()) {
        const Ped me = game::me();
        if (!(me == g_hold.p) || !alive(me) || !(game::vehicle() == g_hold.v) || exiting(me, g_hold.v)) holdBack();
        else if (now < g_hold.until && g_hold.fixes < 2 && sitter(g_hold.v, -1) == me && !sitter(g_hold.v, g_hold.seat).valid()) {
            ++g_hold.fixes;  // the game slid you over to the wheel
            PED::SET_PED_INTO_VEHICLE(me, g_hold.v, g_hold.seat);
        }
    }
    static double s_next = 0;
    static std::string s_was;
    if (ui::isOpen() && g_seatPage >= 0 && ui::currentMenu() == g_seatPage && now >= s_next) {
        s_next = now + .4;
        std::string is;
        if (const Vehicle v = game::vehicle(); v.valid()) for (int s = -1, n = seatsOf(v); s < n - 1; ++s) { const Ped p = sitter(v, s); is += p == game::me() ? 'y' : p.valid() ? 't' : 'f'; }
        if (is != s_was) { s_was = is; ui::refresh(); }
    }
}
void carOff() {
    g_keep = false;
    keepBack();
    holdBack();
}

void window(bool down) {
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) return util::notify("Get in a car first");
    if (!game::nativeOk(down ? kWinDown : kWinUp)) return util::notify("Windows can't be moved in this game build");
    g_window = std::clamp(g_window, 0, 4);
    for (int w = 0; w < 4; ++w) {
        if (g_window && g_window - 1 != w) continue;
        if (down) VEHICLE::ROLL_DOWN_WINDOW(v, w); else VEHICLE::ROLL_UP_WINDOW(v, w);
    }
}

// Two places the game never lets you keep (seen by the source's author): a step on the outside, not a seat.
bool outside(uint64_t key, int seat) { return (key == 0x2F81C06CC0A606B0ull && seat == 2) || (key == 0xAFB9906D03F76A66ull && seat == 3); }
void takeWheel(const Vehicle& v, const Ped& driver) {
    jobs::post("Changing seats", [v, driver] {
        if (!(game::vehicle() == v) || !(sitter(v, -1) == driver)) return;
        bool flag = false;
        const bool moved = moveDriver(driver, v, {v}, &flag);
        holdBack();
        if (moved && game::vehicle() == v) sit(v, -1);
        if (flag) holdSeat(driver, false);
        if (!moved) util::notify("The driver has no free seat to move to");
        ui::refresh();
    });
}
void toSeat(const Vehicle& v, int seat) {
    const Ped me = game::me();
    if (!alive(me) || !(game::vehicle() == v) || exiting(me, v)) return ui::refresh();
    const Ped who = sitter(v, seat);
    if (who == me) return;
    if (who.valid()) {
        if (seat != -1 || yes(PED::IS_PED_A_PLAYER(who))) return util::notify("Someone is sitting there");
        return takeWheel(v, who);
    }
    if (!yes(VEHICLE::IS_VEHICLE_SEAT_FREE(v, seat))) return util::notify("That seat isn't free");
    holdBack();
    if (seat >= 0) g_hold = {v, me, seat, util::now() + 3.0, 0, holdSeat(me, true)};
    PED::SET_PED_INTO_VEHICLE(me, v, seat);
}
void seatRows(ui::Menu& m) {
    static const char* const names[] = {"Driver", "Front Passenger", "Back Left", "Back Right"};
    const Vehicle v = game::vehicle();
    if (!game::exists(v) || isTrain(v)) { m.info("Get in a car first", "Every seat of the car you're in shows here."); return; }
    const uint64_t key = game::modelOf(v);
    for (int s = -1, n = seatsOf(v); s < n - 1; ++s) {
        if (outside(key, s)) continue;
        const Ped p = sitter(v, s);
        const char* state = p == game::me() ? "You" : p.valid() ? "Taken" : "Free";
        m.action(s < 3 ? std::string(names[s + 1]) : util::fmt("Seat %d", s + 2),
                 s < 0 ? "Puts you at the wheel. Whoever drives moves to a free seat." : "Puts you in this seat, and you stay in it.", [v, s] { toSeat(v, s); })
            .val([state] { return i18n::tr(state); });
    }
}
