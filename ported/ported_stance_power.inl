// Drift Power: VIInversePower, Bepsi, 0e30a48, MIT (licenses/ported/stance.txt). The sums and the presets are the source's, number for number.
// One thing is different: the game ADDS the value to 1 (vehicles.cpp, measured: "Stock means no addition"). The source took 1 for stock, which leaves a car at
// double power for good. Here the wanted multiplier less 1 is sent, and 0 is stock.
struct Feel {  // the source's DriftTuning; what no preset uses is left out (reduce grip, inverted steering)
    const char* name;
    float minAngle, maxAngle, exponent, spinout, minForward, full, zero, minSpeed, torque, top, minGas, brakeCut, up, down, friction, frictionFrom, kick, kickDip, kickTime, counter, yawFrom, yawMost, yawHold;
};
const Feel kFeels[] = {
    {"Balanced", 4.f, 55.f, .85f, 78.f, 5.f, 50.f, 185.f, .18f, 3.20f, 28.f, .08f, .30f, 15.f, 22.f, .78f, 8.f, .85f, .10f, .55f, .25f, 1.35f, 2.80f, .75f},
    {"Street", 5.f, 50.f, 1.05f, 78.f, 6.f, 45.f, 170.f, .15f, 2.35f, 15.f, .10f, .25f, 13.f, 18.f, 1.f, 12.f, .45f, 0.f, .35f, .15f, 1.50f, 3.00f, .55f},
    {"Big Angle", 3.5f, 66.f, .75f, 84.f, 4.f, 55.f, 205.f, .22f, 3.85f, 38.f, .06f, .35f, 18.f, 24.f, .66f, 6.f, 1.25f, .14f, .65f, .35f, 1.45f, 2.90f, .80f},
    {"Heavy Car", 3.5f, 58.f, .78f, 80.f, 4.f, 45.f, 175.f, .20f, 4.10f, 35.f, .06f, .30f, 17.f, 24.f, .70f, 6.5f, 1.35f, .14f, .65f, .35f, 1.20f, 2.50f, .85f},
    {"Tight Corners", 3.f, 60.f, .72f, 82.f, 3.f, 35.f, 135.f, .15f, 3.75f, 26.f, .05f, .35f, 20.f, 26.f, .68f, 5.f, 1.40f, .16f, .65f, .35f, 1.30f, 2.65f, .82f},
};
struct SlideIn { float vx = 0, vy = 0, yawRate = 0, steer = 0, gas = 0, brake = 0, kick = 0, topSpeed = 66.f; bool wheels = true; };
struct SlideOut { float torque = 1.f, top = 0.f, friction = 1.f, angle = 0.f; };
SlideOut slidePower(const Feel& t, const SlideIn& in) {
    SlideOut out;
    const auto lim = [](float v, float lo, float hi) { return std::isfinite(v) ? std::clamp(v, lo, hi) : lo; };
    const float vx = std::isfinite(in.vx) ? in.vx : 0.f, vy = std::isfinite(in.vy) ? in.vy : 0.f, kmh = std::sqrt(vx * vx + vy * vy) * 3.6f;
    if (vy < t.minForward / 3.6f) return out;
    out.angle = std::atan2(std::fabs(vx), vy) / kRad;
    if (!in.wheels) return out;
    const float gas = lim(in.gas, 0, 1), brake = lim(in.brake, 0, 1);
    if (gas < t.minGas || brake > t.brakeCut) return out;
    const float kick = lim(in.kick, 0, 1);
    const bool kicking = kick > 0.01f && (t.kick > 0.01f || t.kickDip > 0.005f) && out.angle >= 1.5f;
    if (out.angle <= t.minAngle && !kicking) return out;
    float angle = 0;  // 1. the further it slides, the more
    if (out.angle > t.minAngle) {
        angle = std::pow(lim((out.angle - t.minAngle) / std::max(1.f, t.maxAngle - t.minAngle), 0, 1), t.exponent);
        if (out.angle > t.spinout) angle *= 1.f - lim((out.angle - t.spinout) / std::max(1.f, 90.f - t.spinout), 0, 1);
    }
    angle = lim(angle, 0, 1);
    float speed = 1;  // 2. less of it the faster you go
    if (kmh > t.full) { const float u = lim((kmh - t.full) / std::max(1.f, t.zero - t.full), 0, 1); speed = 1.f - u * u * (3.f - 2.f * u) * (1.f - t.minSpeed); }
    speed = lim(speed, t.minSpeed, 1);
    float scale = 1;  // 3. a slow car gets a little more, a fast one a little less
    if (std::isfinite(in.topSpeed) && in.topSpeed > 15.f) scale = lim(66.f / lim(in.topSpeed, 35.f, 110.f), 0.82f, 1.30f);
    float counter = 1;  // 4. steering against the slide
    if (t.counter > 0.001f && out.angle > t.minAngle) counter = 1.f + t.counter * lim(-((vx >= 0 ? 1.f : -1.f) * lim(in.steer, -1.5f, 1.5f)) / 0.35f, 0, 1);
    float yaw = 1;  // 5. less when it is about to spin round
    if (t.yawHold > 0.001f && out.angle > 20.f) {
        const float r = std::fabs(lim(in.yawRate, -12.f, 12.f));
        if (r > t.yawFrom) yaw = 1.f - lim((r - t.yawFrom) / std::max(0.25f, t.yawMost - t.yawFrom), 0, 1) * lim((out.angle - 20.f) / 25.f, 0, 1) * t.yawHold;
    }
    yaw = lim(yaw, 0.10f, 1);
    const float pedal = lim((gas - t.minGas) / std::max(0.05f, 1.f - t.minGas), 0, 1), all = lim(angle * speed * pedal * yaw, 0, 1);  // 6.
    out.torque = lim(1.f + (t.torque - 1.f) * all * counter * scale + (kicking ? t.kick * kick * pedal * speed * yaw : 0.f), 1.f, 10.f);
    out.top = lim(t.top * all * scale, 0, 150.f);
    if (t.friction < 0.995f || (kicking && t.kickDip > 0.005f)) {  // 7. a little less grip as the angle grows
        float a = 0;
        if (out.angle > t.frictionFrom) a = std::pow(lim((out.angle - t.frictionFrom) / std::max(1.f, t.maxAngle - t.frictionFrom), 0, 1), 0.90f);
        float drop = (1.f - t.friction) * a * pedal * speed * yaw;
        if (kicking) drop += t.kickDip * kick * pedal * speed * yaw;
        const float f = lim(1.f - drop, 0.35f, 1.f);
        if (f < 0.992f) out.friction = f;
    }
    return out;
}

bool g_power = false;
int g_feel = 0;
struct Pushed {  // what is on the car now
    Vehicle v;
    float torque = 1, top = 0, friction = 1, sentTop = 0, sentFriction = -1, topSpeed = 66.f, kick = 0;
    bool on = false, slippery = false, armed = false, hand = false;
} g_push;
// Engine Power and Top Speed Boost (the Performance page) stay what the player set: ours multiplies the first and adds to the second, and both are put back to
// those rows, not to nothing.
const ui::Item* rowNamed(const char* label) {
    for (int p = 0, n = ui::menuCount(); p < n; ++p)
        for (const ui::Item& it : ui::get(p).items) if (it.label == label && it.i) return &it;
    return nullptr;
}
int* g_engineRow = nullptr;
int* g_topRow = nullptr;
std::vector<float> g_engineSteps;
void findRows() {
    if (const ui::Item* it = rowNamed("Engine Power")) {
        g_engineRow = it->i;
        g_engineSteps.clear();
        for (const std::string& o : it->opts) g_engineSteps.push_back(o.size() > 1 ? std::max(1.f, float(atof(o.c_str() + 1))) : 1.f);  // "x1.5"
    }
    if (const ui::Item* it = rowNamed("Top Speed Boost")) g_topRow = it->i;
}
float engineSet() { return g_engineRow && *g_engineRow > 0 && *g_engineRow < int(g_engineSteps.size()) ? g_engineSteps[size_t(*g_engineRow)] : 1.f; }
float topSet() { return g_topRow ? float(std::clamp(*g_topRow, 0, 100)) : 0.f; }
void sendTorque(const Vehicle& v, float times) { VEHICLE::SET_VEHICLE_CHEAT_POWER_INCREASE(v, std::max(0.f, engineSet() * times - 1.f)); }  // 0: stock
void powerOff() {
    if (g_push.v.valid() && game::exists(g_push.v)) {
        if (g_push.on) sendTorque(g_push.v, 1.f);
        if (g_push.sentTop > 0.01f) VEHICLE::MODIFY_VEHICLE_TOP_SPEED(g_push.v, topSet());
        if (g_push.slippery) VEHICLE::SET_VEHICLE_FRICTION_OVERRIDE(g_push.v, -1.f);
    }
    g_push = Pushed{};
}
void powerTick(const Now& d, float dt) {
    if (!g_power || !d.car) { if (g_push.v.valid()) powerOff(); return; }
    if (!(g_push.v == d.v)) {
        powerOff();
        g_push.v = d.v;
        g_push.topSpeed = VEHICLE::GET_VEHICLE_ESTIMATED_MAX_SPEED(d.v);
    }
    Pushed& k = g_push;
    const Feel& t = kFeels[std::clamp(g_feel, 0, int(std::size(kFeels)) - 1)];
    const Vector3 at = vh::invoke<Vector3>(0x95BE623A0D24F67Eull, d.v, TRUE);  // GET_ENTITY_SPEED_VECTOR on the car's own axes: x to the right, y ahead
    if (!std::isfinite(at.x) || !std::isfinite(at.y)) return;
    // the kick: for a moment after the handbrake is let go
    const float least = t.minForward / 3.6f;
    const bool hand = (at.y >= least || k.hand) && yes(vh::invoke<BOOL>(0x2BDACD959D4223F0ull, d.v));
    if (hand && at.y >= least) k.armed = true;
    if (!hand && k.hand && k.armed) { if (t.kickTime > 0.02f) k.kick = t.kickTime; k.armed = false; }
    else if (!hand && at.y < least) k.armed = false;
    k.hand = hand;
    k.kick = std::max(0.f, k.kick - dt);
    const float kick = t.kickTime > 0.02f ? std::clamp(k.kick / t.kickTime, 0.f, 1.f) : 0.f;
    if ((at.y < least || std::fabs(at.x) < 0.28f) && !k.on && !k.slippery && kick <= 0.01f) return;  // straight on: nothing to do
    if (!yes(vh::invoke<BOOL>(0xD33613CFE552CF8Aull, d.v))) { const Vehicle v = k.v; const float top = k.topSpeed; if (k.on || k.slippery) powerOff(); k.v = v; k.topSpeed = top; return; }  // the engine is off
    SlideIn in;
    in.vx = at.x; in.vy = at.y;
    in.yawRate = vh::invoke<Vector3>(0x9749C5EA51F1FB46ull, d.v).z;  // GET_ENTITY_ROTATION_VELOCITY
    in.steer = vh::invoke<float>(0x44C7D18B3358FD04ull, d.v);
    in.gas = d.gas; in.brake = d.brake; in.kick = kick; in.topSpeed = k.topSpeed; in.wheels = d.wheels;
    const SlideOut want = slidePower(t, in);
    const auto to = [dt](float& a, float b, float rate) { a += (b - a) * (1.f - std::exp(-rate * dt)); };
    to(k.torque, want.torque, want.torque >= k.torque ? t.up : t.down);
    to(k.top, want.top, want.top >= k.top ? t.up : t.down);
    to(k.friction, want.friction, want.friction < k.friction ? t.up * 0.9f : t.down * 1.15f);
    if (k.torque < 1.005f && want.torque <= 1.001f) k.torque = 1.f;
    if (k.top < 0.25f && want.top <= 0.1f) k.top = 0.f;
    if (k.friction > 0.992f && want.friction >= 0.995f) k.friction = 1.f;
    if (k.torque > 1.001f || k.top > 0.1f) {
        sendTorque(d.v, k.torque);  // every frame while it lasts, as Engine Power does
        if (std::fabs(k.top - k.sentTop) > 0.25f) { VEHICLE::MODIFY_VEHICLE_TOP_SPEED(d.v, topSet() + k.top); k.sentTop = k.top; }
        k.on = true;
    } else if (k.on) {
        sendTorque(d.v, 1.f);
        if (k.sentTop > 0.01f) VEHICLE::MODIFY_VEHICLE_TOP_SPEED(d.v, topSet());
        k.sentTop = 0; k.on = false;
    }
    if (k.friction < 0.992f) {
        if (!k.slippery || std::fabs(k.friction - k.sentFriction) > 0.004f) { VEHICLE::SET_VEHICLE_FRICTION_OVERRIDE(d.v, k.friction); k.sentFriction = k.friction; }
        k.slippery = true;
    } else if (k.slippery) { VEHICLE::SET_VEHICLE_FRICTION_OVERRIDE(d.v, -1.f); k.sentFriction = -1.f; k.slippery = false; }  // -1: the car's own
}
