// Named tricks for the Drift Score: Drift HUD, Yuskay0, 63eff64, MIT (licenses/ported/stance.txt): the rules and numbers of its hd_physics.hpp, eleven of them. Its picture,
// fire, ranks and sounds are left out. Ours: a flick is remembered for each side (there the slide's own turn wrote over it), a kick has to be on one side, and only
// a new touch is a wall tap. Points are worth the same time of sliding as there. No game calls in the rules.
enum Trick { kReverseEntry, kFeint, kClutchKick, kDonut, kFigureEight, kManji, kWallTap, kDoorToDoor, kSplitGap, kLongSlide, kHighSpeed, kTricks };
struct TrickInfo { const char* name; float points, wait; };  // WAIT: seconds until the same one counts again
constexpr TrickInfo kTrick[kTricks] = {{"REVERSE ENTRY", 200, 5.5f}, {"FEINT", 110, 4.5f}, {"CLUTCH KICK", 100, 5.5f}, {"DONUT", 70, 3.4f}, {"FIGURE EIGHT", 140, 8.f}, {"MANJI", 140, 1.1f},
                                       {"WALL TAP", 80, 2.4f}, {"DOOR TO DOOR", 170, 5.5f}, {"SPLIT THE GAP", 210, 3.2f}, {"LONG SLIDE", 100, 1.f}, {"HIGH SPEED", 105, 4.5f}};
struct TrickIn {
    float speed = 0, angle = 0, yaw = 0;  // m/s, degrees, degrees a second (left is more)
    int side = 1;
    bool wheels = true, reversing = false, handbrake = false, touch = false;
    float left = 999, right = 999;  // metres to the nearest car on each side, middle to middle
    uint64_t leftId = 0, rightId = 0;
};
struct TrickState {
    float clock = 0, angle = 0, kmh = 0, wait[kTricks] = {};
    bool first = true, sliding = false, started = false, armed = false, wasTouch = false, longDone = false;
    float confirm = 0, slide = 0, sideFor = 0, metres = 0, gap = 0, flick[2] = {}, forward = 0, back = 0, backPeak = 0, spin = 0, spinFor = 0, spinWay = 0, arc = 0, arcAt = -100, strongAgo = 99, door = 0, fast = 0, free = 9;
    int side = 0, arcSide = 0, arcDone = 0, strong = 0, links = 0;
    uint64_t doorId = 0;
    struct { float at = -1, angle = 0, kmh = 0; } past[64];
    int next = 0;
};
// One step. The trick just done, or -1. ALIVE: the score is running; the three that go through big angles or start from slow may begin it.
int trickStep(TrickState& s, float dt, const TrickIn& in, bool alive) {
    if (dt <= 0) return -1;
    if (in.reversing) { s = TrickState{}; return -1; }
    if (s.first) s.first = false, s.angle = in.angle, s.kmh = in.speed * 3.6f;
    s.clock += dt;
    const float ease = 1.f - std::exp(-dt * 19.f), v = in.speed * 3.6f, turn = std::fabs(in.yaw);
    s.angle += (in.angle - s.angle) * ease;
    s.kmh += (v - s.kmh) * ease;
    for (float& w : s.wait) w = std::max(0.f, w - dt);
    // how it was a moment ago
    float before = s.angle, most = v, at = -1;
    for (const auto& p : s.past) {
        const float age = s.clock - p.at;
        if (p.at < 0 || age < 0) continue;
        if (age >= 0.22f && age <= 0.42f && p.at > at) at = p.at, before = p.angle;
        if (age <= 0.175f) most = std::max(most, p.kmh);
    }
    if (const auto& last = s.past[(s.next + 63) % 64]; last.at < 0 || s.clock - last.at >= 0.01f) { s.past[s.next] = {s.clock, s.angle, v}; s.next = (s.next + 1) % 64; }
    int won = -1;
    const auto win = [&](Trick t) { if (won < 0 && s.wait[t] <= 0) { won = t; s.wait[t] = kTrick[t].wait; return true; } return false; };
    const bool ahead = in.speed * std::cos(s.angle * kRad) >= 1.6f;
    // a touch: new after half a second without one
    const bool touched = in.touch && !s.wasTouch && s.free >= 0.5f;
    s.free = in.touch ? 0.f : s.free + dt;
    s.wasTouch = in.touch;
    if (touched && alive && s.sliding && s.kmh >= 18.f && s.angle >= 16.f && most - v < 15.f && std::min(in.left, in.right) > 5.6f) win(kWallTap);
    // Feint: a flick one way, then the slide the other way
    for (float& f : s.flick) f = std::max(0.f, f - dt);
    if (in.wheels && ahead && s.kmh >= 44.f && s.angle < 15.f && turn >= 26.f) s.flick[in.yaw > 0] = 0.72f;
    // Reverse entry: thrown in past sideways and caught again
    s.forward = in.wheels && ahead && s.kmh >= 42.f && s.angle < 68.f ? 1.6f : std::max(0.f, s.forward - dt);
    if (!s.armed) {
        if (in.wheels && s.wait[kReverseEntry] <= 0 && s.forward > 0 && s.kmh >= 28.f && s.angle >= 84.f && s.angle <= 148.f) s.armed = true, s.back = 0, s.backPeak = s.angle;
    } else {
        s.back += dt;
        s.backPeak = std::max(s.backPeak, s.angle);
        if (s.back > 2.4f || !in.wheels || s.kmh < 15.f || in.touch) s.armed = false;
        else if (ahead && s.angle >= 16.f && s.angle <= 74.f && s.backPeak >= 88.f && s.kmh >= 24.f) s.armed = false, win(kReverseEntry);
    }
    // Donut: once round in a small circle
    if (in.wheels && s.kmh >= 16.f && turn >= 56.f) {
        if (s.spin * in.yaw < 0 || s.spinFor > 4.4f) s.spin = s.spinFor = s.spinWay = 0;
        s.spin += in.yaw * dt; s.spinFor += dt; s.spinWay += in.speed * dt;
        if (std::fabs(s.spin) >= 335.f && s.kmh <= 54.f && s.angle >= 24.f && s.spinWay >= 12.f && s.spinWay <= 75.f && win(kDonut)) s.spin = s.spinFor = s.spinWay = 0;
    } else {
        s.spin *= std::max(0.f, 1.f - dt * 2.8f);
        if (std::fabs(s.spin) < 12.f) s.spinFor = s.spinWay = 0;
    }
    // the slide itself
    s.strongAgo += dt;
    if (s.strongAgo > 1.75f) s.strong = s.links = 0;
    const bool slide = in.wheels && ahead && s.kmh >= 18.f && s.angle >= 12.f && s.angle <= 82.f;
    s.confirm = slide ? s.confirm + dt : 0.f;
    if (s.confirm < (alive && s.slide > 0 ? 0.045f : 0.16f)) {
        s.sliding = false;
        s.door = 0;
        if (s.slide > 0 && (s.gap += dt) >= 0.78f) s.slide = s.sideFor = s.metres = s.gap = 0, s.started = s.longDone = false;
        return won;
    }
    s.sliding = true;
    s.gap = 0;
    s.slide += dt;
    s.metres += in.speed * dt;
    s.sideFor = in.side == s.side ? s.sideFor + dt : 0.f;
    s.side = in.side;
    if (!s.started && s.slide < 0.5f && s.angle >= 20.f) {  // sliding to the right is a nose turned left, so its flick was to the right
        s.started = true;
        if (s.flick[in.side < 0] > 0 && s.kmh >= 44.f) win(kFeint);
        s.flick[0] = s.flick[1] = 0;
    }
    if (s.sideFor >= 0.55f && !in.handbrake && !in.touch && s.angle - before >= 19.f && s.angle >= 38.f && s.kmh >= 38.f) win(kClutchKick);
    if (s.angle >= 17.f) {
        if (s.strong && in.side != s.strong && s.strongAgo <= 1.45f && ++s.links >= 3) win(kManji);
        s.strong = in.side;
        s.strongAgo = 0;
    }
    if (s.angle >= 22.f) {
        if (s.arcSide != in.side) {
            if (s.arc >= 235.f) s.arcDone = s.arcSide, s.arcAt = s.clock;
            s.arcSide = in.side;
            s.arc = 0;
        }
        s.arc += turn * dt;
        if (s.arcDone == -s.arcSide && s.clock - s.arcAt <= 7.f && s.arc >= 235.f && win(kFigureEight)) s.arcDone = 0, s.arc = 0;
    }
    if (!s.longDone && s.metres >= 180.f && win(kLongSlide)) s.longDone = true;
    s.fast = s.kmh >= 112.f && s.angle >= 18.f ? s.fast + dt : std::max(0.f, s.fast - dt * 2.f);
    if (s.fast >= 0.85f && win(kHighSpeed)) s.fast = 0;
    // cars beside it
    const bool leftIs = in.left <= in.right;
    const float near_ = leftIs ? in.left : in.right;
    const uint64_t id = leftIs ? in.leftId : in.rightId;
    if (near_ <= 5.6f && s.kmh >= 40.f && s.angle >= 20.f && !in.touch) {
        if (id != s.doorId) s.doorId = id, s.door = 0;
        if ((s.door += dt) >= 0.72f && win(kDoorToDoor)) s.door = 0;
    } else s.door = std::max(0.f, s.door - dt * 2.5f);
    if (s.kmh >= 42.f && s.angle >= 18.f && !in.touch && in.left <= 5.5f && in.right <= 5.5f && in.left + in.right <= 10.2f) win(kSplitGap);
    return won;
}
TrickState g_trick;
const char* g_trickWord = "";
int g_trickLinks = 0;
float g_trickShown = 0;
void trickAdd(Score& s, int t, const TrickState& k, int side) {  // onto the running score; Donut, Figure Eight and Reverse Entry start one
    if (t < 0 || s.lost > 0) return;
    if (!s.alive) {
        if (t != kDonut && t != kReverseEntry && t != kFigureEight) return;
        s = Score{};
        s.alive = true; s.sliding = false; s.grace = kScoreGrace; s.side = side;
    }
    s.pts += kTrick[t].points * float(multOf(s));
    g_trickWord = kTrick[t].name;
    g_trickLinks = t == kManji ? k.links : 0;
    g_trickShown = 1.5f;
}
void trickOff() { g_trick = TrickState{}; g_trickShown = 0; }
