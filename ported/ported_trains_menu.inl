// ======== rows ======== (included by ported_trains.cpp)
void on(const char* title, std::function<void(ui::Menu&)> f) {
    const int p = pageOf(title);
    if (p < 0) return util::log("trains: no page called %s: its rows are left out", title);
    ui::Menu& m = ui::get(p);
    if (auto before = m.rebuild) m.rebuild = [before, f](ui::Menu& r) { before(r); f(r); };
    else f(m);
}
// Attach Nearest Trailer looks for the category "Trailers & Trains": it must never couple a train car to a car, or a trailer to a train.
void guardTrailers(ui::Menu& m) {
    for (ui::Item& it : m.items) {
        if (it.label != "Attach Nearest Trailer" || !it.fn) continue;
        it.fn = [was = it.fn] {
            const Vehicle v = game::vehicle();
            if (game::exists(v)) {
                if (isTrain(v)) return util::notify("Trailers don't go on a train");
                const Vector3 at = game::coords(v);
                float rail = 1e9f, road = 1e9f;
                for (const Vehicle& o : game::nearbyVehicles(30.f, 48)) {
                    const float d = game::dist(game::coords(o), at);
                    if (isTrain(o)) { rail = std::min(rail, d); continue; }
                    const models::Model* k = o == v ? nullptr : models::find(models::VEHICLES, game::modelOf(o));
                    if (k && k->category.find("Trailer") != std::string::npos) road = std::min(road, d);
                }
                if (rail < 1e8f && rail <= road) return util::notify("A train is closer than any trailer. Drive away from it first");
            }
            was();
        };
        return;
    }
    util::log("trains: no Attach Nearest Trailer row to guard");
}
void rows() {
    g_page = ui::create("Trains");
    g_seatPage = ui::create("Seats");
    ui::get(g_seatPage).remember = false;
    ui::get(g_seatPage).noSearch = true;
    ui::get(g_seatPage).rebuild = seatRows;
    ui::get(g_page)
        .action("Spawn Metro", "Four cars. Stand about 6 m from a clear metro track and look across it.", [] { spawnRow(kMetro); })
        .action("Spawn Passenger Train", "An engine and three coaches. Stand about 6 m from a clear railway and look across it.", [] { spawnRow(kPassenger); })
        .action("Spawn Freight Train", "An engine and nine wagons. It needs a long, straight, empty railway.", [] { spawnRow(kFreight); })
        .toggle("Don't Get In", &g_outside, "You stay outside when a train spawns. Press {Y} at its front to get in.")
        .action("Drive Nearest Train", "Takes over the closest train within 60 m, even a moving one. Its driver becomes a passenger and drives on after you.", [] { driveNearest(); })
        .action("Get Out", "Stops the train and puts you beside it, on the platform if there is one.", [] { getOut(); })
        .list("Get Out On", &g_side, {"Platform Side", "Left", "Right"}, "Which side of the train you land on.")
        .action("Left Doors", "Opens or shuts the left doors of every car. Driving, standing still: D-pad left.", [] { doorsAsked(-1); })
        .action("Right Doors", "Opens or shuts the right doors of every car. Driving, standing still: D-pad right.", [] { doorsAsked(1); })
        .action("Horn", "Sounds the train's horn. While you drive: L3.", [] { horn(); })
        .toggle("Train Cruise Control", &g_cruise, "Holds the speed below. RT or LT ends it. Switched off here, the train stops.", [] { cruiseSet(); }).noSave()
        .integer("Cruise Speed", &g_target, 5, 100, 5, "%d mph", "How fast Train Cruise Control goes.", [] { if (g_cruise && !g_shutBy && driving(g_cab)) cruiseGo(); })
        .toggle("Drive Backwards", &g_back, "RT drives the train backwards. Only while it stands still.", [] {
            if (!driving(g_cab)) { g_back = false; return util::notify("Sit at the front of a train first"); }
            if (!stopped(g_cab)) { g_back = !g_back; return util::notify("Stop the train first"); }
            g_cruise = false;
            brake(g_cab);
        }).noSave().exp()
        .toggle("No Train Speed Limit", &g_noLimit, "Trains stop getting faster at 100 mph. On, they don't.")
        .list("Train Lights Inside", &g_cabinWant, {"Normal", "Off", "On"}, "The lights in every car of the train you drive.", [] {
            if (g_cabinWant && !driving(g_cab)) { g_cabinWant = 0; return util::notify("Sit at the front of a train first"); }
            cabinLights();
        }).noSave()
        .action("Delete Train", "Removes the train you spawned. If you're in it, you're put beside it first.", [] { deleteRow(); })
        .val([] { return g_have ? i18n::tr(kKindNames[std::clamp(g_train.plan.kind, 0, 2)]) : i18n::tr("None"); });
    on("Vehicle", [](ui::Menu& m) { m.link("Trains", g_page, "Spawn a metro, passenger or freight train and drive it."); });
    on("Spawner", [](ui::Menu& m) { m.link("Trains", g_page, "Spawn a metro, passenger or freight train and drive it."); });
    on("Car Controls", [](ui::Menu& m) {
        guardTrailers(m);
        m.toggle("Keep Engine Running", &g_keep, "The engine stays on when you get out, until you drive another car.",
                 [] { if (g_keep && !game::nativeOk(kKeep)) { g_keep = false; util::notify("This isn't available in this game build"); } g_keepNext = 0; })
            .list("Which Window", &g_window, {"All", "Front Left", "Front Right", "Back Left", "Back Right"}, "The window the next two rows move.").noSave()
            .action("Window Down", "Rolls that window down.", [] { window(true); })
            .action("Window Up", "Rolls that window up.", [] { window(false); })
            .link("Seats", g_seatPage, "Pick the seat you sit in. You can take the wheel from whoever drives.");
    });
}
