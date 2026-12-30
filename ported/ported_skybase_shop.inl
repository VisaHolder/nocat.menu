// The skybase: the two shops, the storage locker and the ammo crate. Included by ported_skybase.cpp. Behind each counter stands somebody who works in such a shop in
// the city. What is sold is read from the lists the menu has anyway (the game's own items); a gun is given and a piece of clothing worn through the menu's own
// functions, so it is kept and saved as from there. Nothing costs anything, and money is never read or written.
}  // namespace
}  // namespace nocat::skybase
#include <mmsystem.h>
#include <map>
namespace weapons { bool giveHand(const Ped& p, uint32_t w); int nocatKindOf(uint32_t w); std::string nocatFitOf(const Ped& p, uint32_t w); int nocatRefit(const Ped& p, const std::string& text); bool nocatHas(uint32_t w); bool nocatClear(const Ped& p, int kind); bool nocatCarry(const Ped& p, uint32_t w); }
namespace util { extern bool g_nocatHush; }
namespace ammo { int nocatExact(const std::vector<std::pair<uint32_t, int>>& want); }
namespace nocat::skybase {
namespace {
namespace stock {  // the menu's lists of the game's items, read here a second time: in their own files they are out of reach
struct CatCategory { const char* name; int group; const char* male; const char* female; };
struct CatItem { uint32_t id; uint16_t cat; uint16_t name, variant; uint8_t gender, flags; uint16_t parts; };
struct ExtraItem { uint32_t item, pack; int16_t cat; uint16_t name, variant; uint8_t gender, kind; uint16_t style = 0; };
struct ColourModel { uint32_t item, pack; uint16_t count; };
struct ExtraColour { uint32_t item, pack; uint16_t kit; };
struct NewPiece { const char* name; uint16_t variant; int16_t cat; uint8_t gender; uint16_t count; };
struct HoodUp { uint32_t item, pack, down; };
struct ThemeItem { uint32_t item, pack; uint8_t theme, extra; };
struct KitAlt { uint32_t item, pack, alt; };
struct KitStyle { uint32_t item, pack; };
struct WornAs { uint32_t item, pack, as, asPack; };
struct WornNamed { uint32_t item; const char* name; };
struct KitPin { uint32_t item; uint64_t model; };
struct KitWith { uint32_t item, pack, with, withPack; };
#include "weapons_catalog.inc"
#include "weapon_mods_catalog.inc"
#include "weapon_info_catalog.inc"
#include "wardrobe_catalog.inc"
#include "../nocat/wardrobe_colours.inc"
}  // namespace stock
std::string tabHint() { return ui::usingPad() ? "LB / RB: the section before or after." : "Q / E: the section before or after."; }
#include "ported_skybase_locker.inl"
struct Seller { const char* models[3]; float x; const char* line; Ped p; double next = 0; bool turned = false; int which = 0; double asked = 0; bool coming = false; };  // which: the one of the three that is asked for
constexpr float kSellerY = -6.75f;
Seller g_sellers[2] = {{{"s_m_x_aa_ammunationcity_00", "s_m_x_aa_pawnshopstaffmid_00", "s_m_x_aa_shopelectronicshigh_00"}, -kShopX, "Weapons", {}},
                       {{"s_f_x_aa_shopkeeperclothinghigh_00", "s_f_x_aa_shopkeeperclothingstorefashion_00", "s_f_x_aa_shopkeeperclothingmid_00"}, kShopX, "Clothes", {}}};

void calm(const Ped& p) {  // stands there, whatever happens around it
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
    PED::SET_PED_FLEE_ATTRIBUTES(p, 0, FALSE);
    for (const int k : {5, 17, 46}) PED::SET_PED_COMBAT_ATTRIBUTES(p, k, FALSE);  // neither fights nor runs
    PED::SET_PED_KEEP_TASK(p, TRUE);
    PED::SET_PED_CAN_RAGDOLL(p, FALSE);
    ENTITY::SET_ENTITY_INVINCIBLE(p, TRUE);
    ENTITY::SET_ENTITY_CAN_BE_DAMAGED(p, FALSE);
    TASK::TASK_STAND_STILL(p, -1);
}
bool standAt(const char* name, const Vector3& room, float yaw, Ped* out) {  // worker fiber
    const uint64_t key = util::modelKey(name);
    if (!game::modelValid(key) || !game::loadModel(key, 3000)) return false;
    Ped p;
    const bool ok = game::createPed(key, toWorld(room), facing(yaw), &p) && game::exists(p);
    game::releaseModel(key);
    if (!ok) return false;
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, toWorld(room), FALSE, FALSE, FALSE, -1.0f);
    ENTITY::SET_ENTITY_HEADING(p, facing(yaw));
    calm(p);
    *out = p;
    return true;
}
void sellersGone() { for (Seller& s : g_sellers) { if (s.asked && !s.p.valid() && s.which < 3) game::releaseModel(util::modelKey(s.models[s.which])); gone(s.p); s.p = Ped{}, s.turned = s.coming = false, s.which = 0, s.asked = 0; } }
bool sellerIn(Seller& s, double now) {  // the model there? Doesn't wait; after 8 s the next one is tried
    if (s.p.valid() || s.which > 2) return false;
    const uint64_t key = util::modelKey(s.models[s.which]);
    if (!s.asked) s.asked = now;
    if (modelIn(key)) return true;
    if (now - s.asked > 8.0) util::log("skybase: %s did not come", s.models[s.which]), game::releaseModel(key), ++s.which, s.asked = 0;
    return false;
}
void sellerMake(Seller& s) {  // worker fiber, its model is in
    const int epoch = g_epoch;
    const char* name = s.models[s.which];
    const double t0 = util::now();
    Ped p;
    const bool ok = standAt(name, v3(s.x, kSellerY, 1.02f), 0.f, &p);
    s.coming = false;
    if (epoch != g_epoch || !g_on) { if (ok) gone(p); return; }
    if (ok) s.p = p;
    else ++s.which, s.asked = 0;
    util::log("skybase: %s: %s after %.1f s", s.line, ok ? "somebody is behind the counter" : "nobody was made", util::now() - t0);
}
void sellersIn() {  // worker fiber, behind the black: whoever can be made now. Without one the counter still works
    for (Seller& s : g_sellers) if (util::now() - g_from < 9.0 && sellerIn(s, util::now())) beat(14.0), sellerMake(s);
}
void sellersLater(double now) {
    static double s_next = 0;
    if (now < s_next && s_next - now < 2.0) return;
    s_next = now + 0.3;
    for (Seller& s : g_sellers) {
        if (s.coming || !sellerIn(s, now) || jobs::queued()) continue;
        s.coming = true;
        Seller* who = &s;
        if (!jobs::post("Shopkeeper", [who] { if (g_on && !g_going && !g_leaving && !g_fly.on) sellerMake(*who); who->coming = false; })) s.coming = false;
    }
}
void sellerTick(double now, const Vector3& at) {
    for (Seller& s : g_sellers) {
        if (now < s.next && s.next - now < 3.0) continue;
        s.next = now + 0.5;
        if (!s.p.valid()) continue;
        if (!game::exists(s.p)) { s.p = Ped{}; continue; }
        const Vector3 r = toRoom(game::coords(s.p));
        const bool upset = yes(PED::IS_PED_FLEEING(s.p)) || yes(PED::IS_PED_IN_COMBAT(s.p, Entity{}));
        if (upset) TASK::CLEAR_PED_TASKS_IMMEDIATELY(s.p, FALSE, FALSE), calm(s.p);
        if (std::hypot(r.x - s.x, r.y - kSellerY) > 0.6f || std::fabs(r.z - 1.f) > 0.5f) {  // pushed away from there
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(s.p, toWorld(v3(s.x, kSellerY, 1.02f)), FALSE, FALSE, FALSE, -1.0f);
            calm(s.p);
        }
        const float away = std::hypot(at.x - s.x, at.y - kSellerY);
        const bool here = away < (s.turned ? 6.5f : 5.0f);
        const Vector3 to = here ? v3(at.x - r.x, at.y - r.y, 0) : v3(0, 1.f, 0);
        const float want = facing(std::atan2(-to.x, to.y) / kDeg), off_ = std::fabs(std::remainder(want - game::heading(s.p), 6.2831853f));
        if (off_ > 0.30f) {
            if (here) TASK::TASK_TURN_PED_TO_FACE_ENTITY(s.p, game::me(), 1500, 0.f, 0.f, 0.f);
            else TASK::TASK_TURN_PED_TO_FACE_COORD(s.p, toWorld(v3(s.x, kSellerY + 5.f, 1.f)), 1500);
        } else if (here != s.turned) TASK::TASK_STAND_STILL(s.p, -1);
        s.turned = here;
    }
}
// ---- your look as it was when you came to the counter ----
struct OldLook { Ped p; std::vector<uint32_t> on; int step = 0; double next = 0, end = 0; } g_look;  // step: 1 the old pieces on again, 2 what is left of the new ones off
std::vector<uint32_t> piecesOn(const Ped& p) {
    std::vector<uint32_t> v;
    std::vector<metaped::RawPiece> raw;
    if (!metaped::rawPieces(p, &raw)) return v;
    for (const metaped::RawPiece& r : raw) if (r.item && wardrobe::itemKind(r.item) && std::find(v.begin(), v.end(), r.item) == v.end()) v.push_back(r.item);
    return v;
}
std::vector<uint32_t> without(const std::vector<uint32_t>& a, const std::vector<uint32_t>& b) { std::vector<uint32_t> v; for (const uint32_t x : a) if (std::find(b.begin(), b.end(), x) == b.end()) v.push_back(x); return v; }
void lookBack() {
    if (g_look.on.empty() || !(g_look.p == game::me())) return util::notify("There is no old look to go back to");
    if (g_look.step) return;
    g_look.step = 1, g_look.next = 0, g_look.end = util::now() + 45.0;
    util::notify("Your old look is coming back");
}
void shopTick(double now);
void lookTick(double now) {  // the old pieces first, so that you are never without; then whatever new is still on
    shopTick(now);
    OldLook& l = g_look;
    if (!l.step || now < l.next || jobs::queued()) return;
    l.next = now + 0.6;
    if (!(l.p == game::me()) || !alive(l.p) || now > l.end) { util::log("skybase: the old look: stopped at step %d", l.step); l.step = 0; return; }
    const std::vector<uint32_t> is = piecesOn(l.p);
    if (is.empty()) return;
    static std::vector<uint32_t> s_tried;
    if (l.end - now > 44.0) s_tried.clear();
    const std::vector<uint32_t> todo = l.step == 1 ? without(l.on, is) : without(is, l.on);
    for (const uint32_t id : todo) {
        const uint32_t mark = id ^ uint32_t(l.step);
        if (std::find(s_tried.begin(), s_tried.end(), mark) != s_tried.end()) continue;
        s_tried.push_back(mark);
        l.step == 1 ? wardrobe::wearItem(l.p, id) : wardrobe::takeOffItem(l.p, id);
        return;
    }
    if (l.step == 1) { l.step = 2; return; }
    l.step = 0;
    util::log("skybase: the old look is back: %zu pieces of it are missing, %zu new ones still on", without(l.on, is).size(), todo.size());
}
#include "ported_skybase_guns.inl"
#include "ported_skybase_wear.inl"
void shopPages() {
    if (g_gunPage >= 0) return;
    gunPages(), wearPages();
    g_lockPage = ui::create("Storage Locker", "nocat_skylocker");
    ui::get(g_lockPage).remember = false, ui::get(g_lockPage).noSearch = true;
    ui::get(g_lockPage).rebuild = lockerRows;
}
void tabsTick() {  // the shoulder buttons go through the sections; while one of these pages is open they do nothing in the game
    static bool s_kept = false;
    const int is = ui::isOpen() && !ui::textInputActive() ? ui::currentMenu() : -1;
    int* const at = is < 0 ? nullptr : is == g_gunList ? &g_gunTab : is == g_wearList ? &g_wearTab : is == g_lockPage ? &g_lockTab : nullptr;
    if (!at) { if (std::exchange(s_kept, false)) pads::nocatWorldPad(0); return; }
    const int n = is == g_gunList ? int(gunSecs().size()) : is == g_wearList ? int(wearSecs().size()) : 3;
    s_kept = true;
    pads::nocatWorldPad(0x0300u), pads::blockKey('Q'), pads::blockKey('E');
    const int went = ui::padBitsNow() & ~ui::padBitsPrev();
    const int by = int((went & 0x0200) || ui::keyPressed('E')) - int((went & 0x0100) || ui::keyPressed('Q'));
    if (!by) return;
    *at = (*at + by + n) % n;
    ui::refresh(), ui::select(0);
}
void shopTick(double now) { tabsTick(), tryTick(now); }
void openShop(int spot) {
    if (spot == 3 && !g_look.step) g_look.p = game::me(), g_look.on = piecesOn(g_look.p);
    ui::open();
    const int to = spot == 2 ? g_gunPage : spot == 3 ? g_wearPage : g_lockPage;
    if (ui::currentMenu() != to) ui::push(to);
}
void spots(double now, const Vector3& at) {
    static const char* const kLines[] = {"", "Take a parachute", "Weapons", "Clothes", "Storage locker", "Fill your ammo"};
    laterTick(now);
    sellersLater(now);
    sellerTick(now, at);
    const bool level = std::fabs(at.z - 1.f) < 1.2f;
    g_atRack = std::hypot(at.x - (kRackX - 0.7f), at.y - kRackY) < 1.5f && level;
    g_spot = 0;
    if (spotAmmo().here(at) && !g_filling) g_spot = 5;
    if (spotLocker().here(at)) g_spot = 4;
    if (g_atRack && !g_giving && !g_chute) g_spot = 1;
    for (int i = 0; i < 2; ++i) if (level && std::fabs(at.x - g_sellers[i].x) < 2.3f && at.y > kCounterY && at.y < kCounterY + 1.9f) g_spot = 2 + i;
    if (!spotTick(now, g_spot, kLines[g_spot])) return;
    g_spot == 1 ? void(giveChute(true)) : g_spot == 5 ? fillUp() : openShop(g_spot);
}
