// Zombie World in the zombie city (zplace.h), the game's small city over the sea. Included by ported_zworld.cpp. No car drives there and no road or room is
// known to the game, so places come from zplace; its own night, fog and lamps stay. You can start it there, or go there while it is on: then it moves along.
bool g_city = false;            // it is on in there
std::vector<Vector3> g_cityAt;  // places in its streets, all over it
Stock g_owed;                   // it began outside: where you were then is where the city's way home leads, also after it's over
bool cityOwns(const Entity& car) { return g_owed.known && g_owed.car.valid() && car == g_owed.car; }
void cityNight() { zp::night(true); }  // 22:30, thick fog, the clock standing
bool citySpots(uint32_t epoch) {  // worker fiber
    if (g_cityAt.size() < 20) g_cityAt = zp::spots(600);
    return epoch == g_epoch && !g_cityAt.empty();
}
bool citySpot(const Vector3& about, float from, float to, Vector3* out) {  // any of them so far from there
    int n = 0;
    for (const Vector3& s : g_cityAt) if (const float d = flat(s, about); d >= from && d <= to && rand() % ++n == 0) *out = s;
    return n > 0;
}
bool cityNear(const Vector3& about, Vector3* out) {
    float best = 1e9f;
    for (const Vector3& s : g_cityAt) if (const float d = flat(s, about); d < best) best = d, *out = s;
    return best < 1e8f;
}
Vector3 footing(const Vector3& to) {  // where somebody may walk to: a street under it, or the nearest one. Never over the edge
    float z = 0;
    Vector3 at;
    if (!g_city || flat(to, g_you.at) < 3.f || zp::floor(to.x, to.y, &z) || !cityNear(to, &at)) return to;
    return at;
}
// Behind the black screen: in turn 9-20, 18-32 and 30-55 m from you, two of three before you with nothing in between, so that you see them as the picture comes.
bool streetPoint(int i, const Vector3& you, float yaw, Vector3* out) {
    constexpr float kFrom[] = {9.f, 18.f, 30.f}, kTo[] = {20.f, 32.f, 55.f};
    const bool front = (i / 3 + i) % 3 != 2;
    for (int k = 0; k < 40; ++k) {
        const int band = k < 26 ? i % 3 : rand() % 3;
        Vector3 at;
        if (front && k < 34) at = along(you, yaw + rnd(-0.75f, 0.75f), rnd(kFrom[band], kTo[band]));
        else if (!citySpot(you, kFrom[band], kTo[band] + 5.f, &at)) continue;
        else at.x += rnd(-0.8f, 0.8f), at.y += rnd(-0.8f, 0.8f);
        if (!zp::within(at)) continue;
        const float apart = k < 26 ? 3.f : 2.f;
        if (std::any_of(g_z.begin(), g_z.end(), [&](const Dead& z) { return game::exists(z.p) && flat(game::coords(z.p), at) < apart; })) continue;
        float z = 0;
        if (!zp::floor(at.x, at.y, &z) || std::fabs(z - (you.z - 1.f)) > 2.f) continue;
        at.z = z;
        if (front && k < 34 && !openTo(you, at)) continue;
        bool room = true;  // half a metre to every side
        for (int s = 0; s < 4 && room; ++s) room = game::ray(game::vec(at.x, at.y, z + 0.9f), game::vec(at.x + (s == 0 ? 0.5f : s == 1 ? -0.5f : 0.f), at.y + (s == 2 ? 0.5f : s == 3 ? -0.5f : 0.f), z + 0.9f), Entity{}, false, nullptr, nullptr) != 1;
        if (!room) continue;
        *out = at;
        return true;
    }
    return false;
}
bool cityPlace(Vector3* out, uint32_t epoch, bool survivor) {  // worker fiber
    const Vector3 you = game::coords(game::me());
    if (!zp::within(you) || !citySpots(epoch)) return false;
    const float yaw = lookYaw();
    if (g_dark && !survivor && streetPoint(g_atStart, you, yaw, out)) return true;
    const bool first = g_dark && !survivor && g_atStart < 20, ahead = g_dark ? g_atStart % 3 != 2 : rnd(0.f, 1.f) < 0.67f;
    const float from = g_dark ? 14.f : 25.f, to = first ? 55.f : g_dark ? 80.f : 55.f;
    int rays = 0;
    for (int i = 0; i < 90; ++i) {
        Vector3 at = g_cityAt[size_t(rand()) % g_cityAt.size()];
        const float d = flat(at, you);
        if (d < from || d > (i < 70 ? to : 95.f)) continue;
        if (i < 45 && ahead && aside(you, at, yaw) > (first ? 0.9f : 1.6f)) continue;  // two of three the way you look
        at.x += rnd(-0.8f, 0.8f), at.y += rnd(-0.8f, 0.8f);  // 1.2 m are clear there
        if (std::any_of(g_z.begin(), g_z.end(), [&](const Dead& z) { return game::exists(z.p) && flat(game::coords(z.p), at) < 1.4f; })) continue;
        if (!g_dark && d < 62.f) {
            if (++rays > 16) return false;
            if (visible(at)) continue;
        }
        *out = at;
        return true;
    }
    return false;
}
void cityFill(uint32_t epoch, double seconds) {  // behind a black screen, worker fiber
    for (const double from = util::now(); living() < budget() * 3 / 4 && util::now() - from < seconds;) { makeOne(epoch); if (epoch != g_epoch) return; WAIT(0); }
}
// You came in while it was on. Called by the city behind its black screen, once you stand there and before it makes its night. Worker fiber.
void cityCome() {
    if (g_state != kOn || g_city) return;
    const uint32_t epoch = g_epoch;
    hordeEnd(util::now());
    attackOff();
    for (const Dead& z : g_z) nocat::feud::leave(z.p, nocat::feud::kZombies), gone(z.p);
    for (const Survivor& s : g_surv_) nocat::feud::leave(s.p, nocat::feud::kZombies), gone(s.p);
    for (const Entity& c : g_cars) gone(c);
    g_z.clear(), g_surv_.clear(), g_cars.clear(), g_left.clear(), g_alone.clear(), g_noises.clear();
    g_sweepN = g_sweepAt = 0;
    roomsBack(), unpark(), showAll(), quietBack(), lightsBack();
    moodBack(true);  // the hour and sky you had come first: the city's night is made of them and gives them back
    g_skyAt = 0, g_skyWas = 0;  // the city holds the sky from here on
    if (g_stock.known) g_owed = g_stock, g_stock.held = false;
    g_city = true, g_cityAt.clear(), g_parkMost = kMostParked;  // the game sends hundreds there: keeping them costs less than taking each away
    resetSpawn();
    g_dark = true;
    if (!citySpots(epoch)) util::log("zworld: no place known in the city yet");
    if (epoch != g_epoch) return;
    for (const Ped& p : g_follow) if (Vector3 at; game::exists(p) && citySpot(game::coords(game::me()), 1.f, 20.f, &at)) putAt(p, game::vec(at.x, at.y, at.z + 1.f), 0.f);
    cityFill(epoch, 9.0);
    if (epoch != g_epoch) return;
    g_dark = false;
    util::log("zworld: moved along into the zombie city: %d zombies, %zu places", living(), g_cityAt.size());
}
// The city's way home, when it began outside: the place, the car and all, once. false: nothing is owed, it goes home its own way. Worker fiber.
bool cityHome() {
    if (!g_owed.known || (g_owed.lead >= 0 && game::lead() != g_owed.lead)) return false;
    const Stock keep = std::exchange(g_stock, std::exchange(g_owed, Stock{}));
    letGo();
    bool far_ = false;
    const std::string said = takeBack(g_epoch, &far_);
    freeCar();
    if (g_held.e.valid()) ENTITY::FREEZE_ENTITY_POSITION(g_held.e, TRUE);  // a plane: it flies on once the picture is back
    const bool ok = game::dist(game::coords(game::me()), g_stock.at) < 30.f;
    g_stock = keep;
    if (!said.empty()) util::notify("You're back%s", said.c_str());
    return ok;
}
void cityForget() {  // the city went without a way home: a loaded save, or you left it yourself
    if (!g_owed.known) return;
    const Stock keep = std::exchange(g_stock, std::exchange(g_owed, Stock{}));
    freeCar();
    g_stock = keep;
}
