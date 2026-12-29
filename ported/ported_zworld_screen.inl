// Zombie World: the loading screen, at the start and at the end. Included by ported_zworld.cpp. The game's own fade is black under it, so nothing shows
// through should a frame of ours be missed. All sizes are parts of the screen's height: the same at any resolution, whatever size the menu has.
struct Screen {
    bool on = false, ending = false;
    double since = 0, leave = 0, soft = 0.9, last = 0;
    float want = 0, shown = 0;
    const char* line = "";
} g_screen;
void screenIn(bool ending) {
    g_screen = Screen{};
    g_screen.on = true, g_screen.ending = ending;
    g_screen.since = g_screen.last = util::now();
}
void step(float to, const char* line = nullptr) {  // the bar follows what is really done, and never goes back
    g_screen.want = std::max(g_screen.want, to);
    if (line) g_screen.line = line;
}
void screenOut(double wait, double soft) {
    if (!g_screen.on || g_screen.leave > 0) return;
    g_screen.leave = util::now() + wait, g_screen.soft = soft;
}
bool screenFull() { return !g_screen.on || g_screen.shown > 0.995f; }
void screenDraw(double now) {
    Screen& s = g_screen;
    if (!s.on) return;
    if (s.leave <= 0 && now - s.since > 32.0) s.leave = now;  // whatever happens
    const float gone_ = s.leave > 0 ? float(std::clamp((now - s.leave) / s.soft, 0.0, 1.0)) : 0.f;
    if (gone_ >= 1.f) { s.on = false; return; }
    const float dt = float(std::clamp(now - s.last, 0.0, 0.1));
    s.last = now;
    bool still = false;
    if (!still) s.shown = std::min(s.want, s.shown + std::max(0.12f, (s.want - s.shown) * 5.f) * dt);
    if (ui::hidden()) return;  // Clean Recording Mode: plain black
    const float in = float(std::clamp((now - s.since) / 0.35, 0.0, 1.0)), a = in * (1.f - gone_ * gone_ * (3.f - 2.f * gone_)), t = a * a;
    const auto c = [](uint32_t rgb, float by) { return rgb << 8 | uint32_t(std::clamp(by, 0.f, 1.f) * 255.f); };
    const float k = ui::PX(1.f) / ui::PY(1.f), left = 0.10f * k, right = 1.f - left, thin = std::max(ui::PY(2.f), 0.0028f);  // k: as wide as one of these is high
    ui::rect(0.f, 0.f, 1.f, 1.f, c(0x08090A, a));
    ui::nocatFace(2, "Zombie World", left, 0.715f, 0.078f, c(0xECEAE6, t), 0);
    ui::nocatFace(0, s.line, left, 0.800f, 0.0215f, c(0x9C9B98, t), 0);
    ui::nocatFace(1, util::fmt("%d%%", int(s.shown * 100.f + 0.5f)), right, 0.800f, 0.0215f, c(0x9C9B98, t), 2);
    ui::rect(left, 0.832f, right - left, thin, c(0x242526, t));
    ui::rect(left, 0.832f, (right - left) * s.shown, thin, c(0x8C1F1F, t));
    ui::nocatFace(0, s.ending ? "Your weather, your people and your saves come back" : "To end it, open the menu and choose End Zombie World", left, 0.880f, 0.0185f, c(0x5F5F5E, t), 0);
}
