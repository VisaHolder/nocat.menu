// How fast your health and stamina come back, and how fast stamina runs out.
//   Health Recharge, Stamina Drain, Stamina Recharge    VISE, letilav0, f5f6bc8 (MIT): protagonist_stats.hpp
// The licence is in licenses/ported/mults.txt.
#include "kerosene.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

namespace nocat::ported_mults {
namespace {
constexpr uint64_t kSetHealth = 0x57C5EAAF21E4E6F8ull, kSetDrain = 0x7A276DB410A5C2DDull, kSetBack = 0xC5754B5BCBA36066ull;
constexpr uint64_t kGetDrain = 0xA65F76A47DA0922Aull, kGetBack = 0x09CB540F1897814Dull;
float g_v[3] = {1.f, 1.f, 1.f};              // health recharge, stamina drain, stamina recharge
const uint64_t kSet[3] = {kSetHealth, kSetDrain, kSetBack};
const float kLo[3] = {0.f, 0.f, 0.5f}, kHi[3] = {10.f, 2.f, 10.f};
bool g_on[3] = {};                           // ours is set on g_ped
Ped g_ped{};
double g_next = 0;

void put(const Ped& p, int i, float v) { if (game::nativeOk(kSet[i])) vh::invoke<void>(kSet[i], p, std::isfinite(v) ? std::clamp(v, kLo[i], kHi[i]) : 1.f); }
void letGo() {
    const bool there = g_ped.valid() && game::exists(g_ped);
    for (int i = 0; i < 3; ++i) { if (g_on[i] && there) put(g_ped, i, 1.f); g_on[i] = false; }
}
int pageOf(const char* title) { for (int i = 0, n = ui::menuCount(); i < n; ++i) if (!ui::get(i).copies && ui::get(i).title == title) return i; return -1; }
}  // namespace

void install() {
    util::onPluginUnload(&letGo);
    const int m = pageOf("Health & Abilities");
    if (m < 0) return util::log("mults: no page Health & Abilities");
    ui::Menu& p = ui::get(m);
    const auto changed = [] { g_next = 0; };
    p.real("Health Recharge", &g_v[0], kLo[0], kHi[0], 0.5f, "%.1fx", "How fast your health comes back by itself. 1x is normal, 0x is never.", changed);
    p.real("Stamina Drain", &g_v[1], kLo[1], kHi[1], 0.25f, "%.2fx", "How fast you get tired. 1x is normal, 0x is never.", changed);
    p.real("Stamina Recharge", &g_v[2], kLo[2], kHi[2], 0.5f, "%.1fx", "How fast your stamina comes back. 1x is normal.", changed);
    util::log("mults: installed");
}

void tick(double now) {
    if (now < g_next) return;
    g_next = now + 1.0;  // the game sets its own again after a load or a switch
    bool any = false;
    for (int i = 0; i < 3; ++i) any |= g_on[i] || std::fabs(g_v[i] - 1.f) > 0.01f;
    if (!any) return;
    const Ped me = game::me();
    if (!me.valid() || !game::exists(me)) return;
    if (!(me == g_ped)) { letGo(); g_ped = me; }
    for (int i = 0; i < 3; ++i) {
        const bool want = std::fabs(g_v[i] - 1.f) > 0.01f;
        if (want) put(me, i, g_v[i]);
        else if (g_on[i]) put(me, i, 1.f);
        g_on[i] = want;
    }
}

void off() { for (float& v : g_v) v = 1.f; letGo(); }

}  // namespace nocat::ported_mults
