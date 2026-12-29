// Drift Score: ViceUnleashed gears.lua (scoreTick and what it calls), Claus, 8ae93ce, MIT (licenses/ported/stance.txt). Rules and numbers as they are there; drawn as
// plain text in the menu's colour, like the rest on our screen. The named tricks on top: ported_stance_tricks.inl.
struct Score {
    bool alive = false, sliding = false, isBest = false;
    float pts = 0, drifted = 0, sideTime = 0, grace = 0, shown = 0, lost = 0, fast = -1;
    int flips = 0, side = 0, total = 0;
    const char* word = "";
};
constexpr float kScoreGrace = 1.2f;
bool g_scoreOn = false;
Score g_score;
int g_best = -1;  // -1: not read yet
std::wstring scoreFile() { return util::dataDir() + L"drift_score.ini"; }
int best() {
    if (g_best < 0) { util::Ini f; f.load(scoreFile()); g_best = std::max(0, f.geti("best", 0)); }
    return g_best;
}
int multOf(const Score& s) { return std::min(9, 1 + s.flips + int(s.drifted / 5.f)); }
// One step of the rules, nothing of the game in it: ANGLE between where the car goes and where it points (degrees), SIDE of the slide, BUMP asked only when needed.
void scoreStep(Score& s, float dt, float speed, float angle, int side, bool wheels, bool reversing, int& record, const std::function<bool()>& bump) {
    const auto lose = [&] { s.alive = false; if (s.pts >= 50.f) s.lost = 1.5f, s.shown = 0; };
    s.shown = std::max(0.f, s.shown - dt); s.lost = std::max(0.f, s.lost - dt);
    bool on = wheels && !reversing && speed >= 8.f && angle >= 12.f && angle <= 120.f;
    // a hit: more speed gone than the hardest braking takes, and the game says it touched something
    s.fast = std::max(speed, (s.fast < 0 ? speed : s.fast) - 14.f * dt);
    if (s.alive && ((speed < s.fast - 2.f && bump()) || angle > 150.f || reversing)) { lose(); on = false; }
    if (on && s.lost <= 0) {
        if (!s.alive) { s.alive = true; s.pts = s.drifted = s.sideTime = s.shown = 0; s.flips = s.side = 0; }
        s.sliding = true; s.grace = 0;
        if (side != s.side) { if (s.side && s.sideTime >= 0.4f) ++s.flips; s.side = side; s.sideTime = 0; }
        s.sideTime += dt; s.drifted += dt;
        s.pts += angle / 15.f * (speed / 10.f) * 10.f * float(multOf(s)) * dt;
    } else if (s.alive) {
        if (s.sliding) s.sliding = false, s.grace = kScoreGrace;
        s.grace -= dt;
        if (s.grace <= 0) {
            s.grace = 0; s.alive = false;
            if (s.pts >= 50.f) {
                s.total = int(s.pts); s.shown = 2.5f;
                s.word = s.total >= 10000 ? "LEGENDARY" : s.total >= 4000 ? "SUPERB" : s.total >= 1500 ? "GREAT" : s.total >= 500 ? "NICE" : "";
                s.isBest = s.total > record;
                if (s.isBest) record = s.total;
            }
        }
    }
}
#include "ported_stance_tricks.inl"
std::string grouped(int n) { std::string s = std::to_string(n); for (int i = int(s.size()) - 3; i > 0; i -= 3) s.insert(size_t(i), " "); return s; }
void scoreDraw() {
    const Score& s = g_score;
    if (ui::hidden() || ui::isOpen() || !(s.alive || s.shown > 0 || s.lost > 0)) return;
    const float x = 0.5f, y = 0.125f;
    const auto say = [](const std::string& t, float at, float cy, float size, uint32_t c, int align) {
        ui::text(t, at + ui::PX(2), cy + ui::PY(2), size, 0x000000B0u, align);
        ui::text(t, at, cy, size, c, align);
    };
    if (s.alive) {
        const std::string n = grouped(int(s.pts));
        say(n, x, y, 0.040f, 0xFFFFFFFFu, 1);
        if (const int m = multOf(s); m > 1) say("x" + std::to_string(m), x + ui::textWidth(n, 0.040f) * 0.5f + ui::PX(14), y + ui::PY(4), 0.024f, ui::accent(), 0);
        if (s.grace > 0) { const float w = ui::PX(170) * std::clamp(s.grace / kScoreGrace, 0.f, 1.f); ui::rect(x - w * 0.5f, y + 0.030f, w, ui::PY(3), 0xFFFFFFE0u); }  // the time left to slide on
        if (g_trickShown > 0) say(i18n::tr(g_trickWord) + (g_trickLinks ? " x" + std::to_string(g_trickLinks) : std::string()), x, y + 0.048f, 0.020f, ui::accent(), 1);
    } else if (s.shown > 0) {
        say(grouped(s.total), x, y, 0.040f, 0xFFFFFFFFu, 1);
        std::string w = i18n::tr(s.word);
        if (s.isBest) w = w.empty() ? i18n::tr("NEW BEST") : w + "  " + i18n::tr("NEW BEST");
        if (!w.empty()) say(w, x, y + 0.036f, 0.020f, ui::accent(), 1);
    } else say(i18n::tr("LOST"), x, y, 0.032f, 0xFF5A4DFFu, 1);
}
TrickIn trickLook(const Now& d, float dt, bool touch) {
    static float s_nose = 0;
    static Vehicle s_was;
    static int s_poll = 0;
    static TrickIn s_beside;  // only the cars beside it are kept from it
    TrickIn in = s_beside;
    in.speed = d.speed; in.angle = d.angle; in.side = d.side; in.wheels = d.wheels; in.reversing = d.reversing; in.touch = touch;
    float turned = d.nose - s_nose;
    if (turned > kPi) turned -= 2 * kPi; else if (turned < -kPi) turned += 2 * kPi;
    in.yaw = s_was == d.v && dt > 1e-4f ? std::clamp(turned / kRad / dt, -400.f, 400.f) : 0.f;
    s_was = d.v; s_nose = d.nose;
    static const uint32_t hand = util::joaat("INPUT_VEH_HANDBRAKE");
    in.handbrake = PAD::GET_CONTROL_NORMAL(0, hand) > 0.5f;
    if (d.speed * 3.6f < 40.f || d.angle < 16.f) { s_poll = 0; s_beside = TrickIn{}; in.left = in.right = 999; }
    else if (++s_poll % 4 == 1) {  // left and right of where it goes, not of its nose
        s_beside = TrickIn{};
        const float l = std::max(0.1f, std::hypot(d.vx, d.vy));
        for (const Vehicle& o : game::nearbyVehicles(7.2f, 8)) {
            if (o == d.v || !game::exists(o)) continue;
            const Vector3 p = game::coords(o);
            const float away = game::dist(p, d.at);
            const bool right = ((p.x - d.at.x) * d.vy - (p.y - d.at.y) * d.vx) / l > 0;
            float& nearest = right ? s_beside.right : s_beside.left;
            if (away < nearest) nearest = away, (right ? s_beside.rightId : s_beside.leftId) = o.a ^ (o.b * 31);
        }
        in.left = s_beside.left; in.right = s_beside.right; in.leftId = s_beside.leftId; in.rightId = s_beside.rightId;
    }
    return in;
}
void scoreTick(const Now& d, float dt) {
    if (!g_scoreOn) return;
    if (!d.car) { g_score = Score{}; trickOff(); return; }
    int record = best();
    const int was = record;
    scoreStep(g_score, dt, d.speed, d.angle, d.side, d.wheels, d.reversing, record, [&] { return yes(ENTITY::HAS_ENTITY_COLLIDED_WITH_ANYTHING(d.v)); });
    g_trickShown = std::max(0.f, g_trickShown - dt);
    const bool touch = d.angle >= 12.f && d.speed > 4.f && yes(ENTITY::HAS_ENTITY_COLLIDED_WITH_ANYTHING(d.v));
    trickAdd(g_score, trickStep(g_trick, dt, trickLook(d, dt, touch), g_score.alive), g_trick, d.side);
    if (record != was) { g_best = record; util::Ini f; f.load(scoreFile()); f.seti("best", record); f.saveSoon(scoreFile(), "# nocat.menu: your best drift\n"); }
    if (!yes(CAM::IS_SCREEN_FADED_OUT())) scoreDraw();
}
