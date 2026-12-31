// The skybase: the two shops, the storage locker and the ammo crate. Included by ported_skybase.cpp. Behind each counter stands somebody who works in such a shop in
// the city. What is sold is read from the lists the menu has anyway (the game's own items); a gun is given and a piece of clothing worn through the menu's own
// functions, so it is kept and saved as from there. Nothing costs anything, and money is never read or written.
}  // namespace
}  // namespace nocat::skybase
#include <mmsystem.h>
#include <map>
namespace weapons { bool giveHand(const Ped& p, uint32_t w); int nocatKindOf(uint32_t w); std::string nocatFitOf(const Ped& p, uint32_t w); int nocatRefit(const Ped& p, const std::string& text); bool nocatHas(uint32_t w); bool nocatClear(const Ped& p, int kind); bool nocatCarry(const Ped& p, uint32_t w); }
namespace util { extern bool g_nocatHush; }
#include <unordered_set>
namespace nativeWardrobe { std::unordered_set<uint32_t> storeHolds(bool wear, int sex); bool storeOpen(int kind, std::string* why); int storeUp(); bool nocatShopUp(); void storeTick(double now); void storeShut(); void storePlace(const Vector3& at, float head); std::string storeState(); int storeProbe(const char* when); void storeLab(uint32_t stock, uint32_t gunFlags, uint32_t wearFlags); bool storeEdition(uint32_t item); void storeNoPrice(bool on); }  // ported_skybase_store.inl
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
struct Seller { const char* models[3]; Vector3 at; const char* line; Ped p; double next = 0; bool turned = false; int which = 0; double asked = 0; bool coming = false; double began = 0, looked = 0, said = -1e9; int line_ = 99; double lineAt = 0; };  // which: the one of the three that is asked for
Seller g_sellers[2] = {{{kCast[kCastGuns].model, kCast[kCastGuns].spare, "s_f_x_aa_shopelectronicshigh_00"}, kClerkAt[0], "Weapons", {}},
                       {{kCast[kCastClothes].model, kCast[kCastClothes].spare, "s_f_x_aa_shopkeeperclothingmid_00"}, kClerkAt[1], "Clothes", {}}};

void calm(const Ped& p) {  // stands there, whatever happens around it
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
    PED::SET_PED_FLEE_ATTRIBUTES(p, 0, FALSE);
    for (const int k : {5, 17, 46}) PED::SET_PED_COMBAT_ATTRIBUTES(p, k, FALSE);  // neither fights nor runs
    PED::SET_PED_KEEP_TASK(p, TRUE);
    PED::SET_PED_CAN_RAGDOLL(p, FALSE);
    ENTITY::SET_ENTITY_INVINCIBLE(p, TRUE);
    ENTITY::SET_ENTITY_CAN_BE_DAMAGED(p, FALSE);
}
#include "ported_skybase_real_clerk.inl"
void dress(const Ped& p, const char* name, int outfit) {  // worker fiber: in that outfit of its model, unseen until it is on. If it can't be: as the game made them
    ENTITY::SET_ENTITY_VISIBLE(p, FALSE);
    beat(14.0);
    const double t0 = util::now();
    std::string why;
    const looks::Result r = looks::wear(p, outfit, &why);
    if (game::exists(p)) ENTITY::SET_ENTITY_VISIBLE(p, TRUE);
    util::log("skybase: %s: outfit %d %s after %.1f s %s", name, outfit, r == looks::Result::Done ? "on" : looks::text(r), util::now() - t0, why.c_str());
}
bool standAt(const char* name, const Vector3& room, float yaw, Ped* out, int outfit = -1) {  // worker fiber
    const uint64_t key = util::modelKey(name);
    if (!scriptRoom(1) || !game::modelValid(key) || !game::loadModel(key, 3000)) return false;
    Ped p;
    const bool ok = game::createPed(key, toWorld(room), facing(yaw), &p) && game::exists(p);
    game::releaseModel(key);
    if (!ok) return false;
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, toWorld(room), FALSE, FALSE, FALSE, -1.0f);
    ENTITY::SET_ENTITY_HEADING(p, facing(yaw));
    calm(p);
    if (outfit >= 0) dress(p, name, outfit);
    if (!game::exists(p)) return false;
    *out = p;
    return true;
}
void sellersGone() { for (Seller& s : g_sellers) { if (s.asked && !s.p.valid() && s.which < 3) game::releaseModel(util::modelKey(s.models[s.which])); gone(s.p); s.p = Ped{}, s.turned = s.coming = false, s.which = 0, s.asked = 0, s.said = -1e9; } }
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
    const bool ok = standAt(name, s.at, kClerkYaw, &p, castOutfit(kCastGuns + int(&s - g_sellers), s.which));
    if (ok) clerkWorks(p), s.began = util::now();
    s.coming = false;
    if (epoch != g_epoch || !g_on) { if (ok) gone(p); return; }
    if (ok) s.p = p;
    else ++s.which, s.asked = 0;
    util::log("skybase: %s: %s after %.1f s", s.line, ok ? "somebody is behind the counter" : "nobody was made", util::now() - t0);
}
void sellersIn() {  // worker fiber, behind the black: whoever can be made now. Without one the counter still works
    for (Seller& s : g_sellers) if (util::now() - g_from < (kFloats ? 14.0 : 9.0) && scriptRoom(1) && !g_cancel && g_on && sellerIn(s, util::now())) beat(14.0), sellerMake(s);
}
void sellersLater(double now) {
    static double s_next = 0;
    if (now < s_next && s_next - now < 2.0) return;
    s_next = now + 0.3;
    for (Seller& s : g_sellers) {
        if (s.coming || !scriptRoom(1) || !sellerIn(s, now) || jobs::queued()) continue;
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
        const bool pushed = std::hypot(r.x - s.at.x, r.y - s.at.y) > 0.6f || std::fabs(r.z - 1.f) > 0.5f;
        if (upset || pushed) TASK::CLEAR_PED_TASKS_IMMEDIATELY(s.p, FALSE, FALSE), calm(s.p);
        if (pushed) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(s.p, toWorld(s.at), FALSE, FALSE, FALSE, -1.0f), ENTITY::SET_ENTITY_HEADING(s.p, facing(kClerkYaw));
        if (upset || pushed) s.began = now - 5.0;  // to work again in a second, when the game has let go of what was
        else if ((now - s.began > 6.0 && !yes(PED::IS_PED_USING_ANY_SCENARIO(s.p, TRUE)))) clerkWorks(s.p), s.began = now;
        const float away = std::hypot(at.x - s.at.x, at.y - s.at.y);
        const bool here = away < (s.turned ? 6.5f : 5.0f);
        if (here && now - s.looked > 2.5) clerkLooks(s.p, 3000), s.looked = now;
        if (here && !s.turned && now - s.said > 45.0) s.line_ = 0, s.lineAt = 0, s.said = now;
        if (s.line_ < 4 && now > s.lineAt) {
            if (yes(AUDIO::IS_ANY_SPEECH_PLAYING(s.p))) util::log("skybase: %s says line %d", s.line, s.line_ - 1), s.line_ = 99;
            else if (!clerkGreets(s.p, int(&s - g_sellers), s.line_++)) s.line_ = 99;
            s.lineAt = now + 0.9;
        }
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
// THE SWITCH: the game's own gun store, clothes store and weapon locker at the two counters and the locker (ported_skybase_store.inl). false: our own pages again.
constexpr bool kGameStores = true;
void openPage(int spot);
int g_coming = 0;  // the counter whose store menu was started and is not up yet
void notOpened(int spot, const char* why) {  // nothing else opens in its place: the prompt is there again and the next press tries again
    util::log("skybase: the game's own menu at spot %d did not open: %s", spot, why);
    util::notify(spot == 4 ? "The locker didn't open. Try again." : "The shop didn't open. Try again.");
}
void shopTick(double now) {
    tabsTick(), tryTick(now);
    static Vector3 s_at{};  // the game holds you still while its store is open, in the air too: whatever carries you off, the store shuts first
    static int s_open = 0;
    if (!nativeWardrobe::storeUp()) s_open = 0;
    else if (const Vector3 p = game::coords(game::me()); !s_open) s_at = p, s_open = 1;
    else if (s_open == 1 && nativeWardrobe::storeUp() == 2 && (game::dist(s_at, p) > 5.f || std::fabs(s_at.z - p.z) > 1.5f) && jobs::post("The store shuts", [] { nativeWardrobe::storeShut(); })) s_open = 2, util::log("skybase: you are no longer at the counter: the store shuts");
    if (!g_coming) return;
    const int up = nativeWardrobe::storeUp();
    if (up == 1) return;
    const int spot = std::exchange(g_coming, 0);
    if (!up && g_on && !g_leaving && alive(game::me())) notOpened(spot, "it was started and never came");
}
// false: our own pages stand in for the game's gun screens
constexpr bool kGunScreens = true;
void openShop(int spot) {
    if (!kGameStores || spot < 2 || spot > 4 || (!kGunScreens && spot != 3)) return openPage(spot);
    static bool s_asked = false;  // from the press until its job is done: the shop settles for up to 25 s before storeUp() says so, and a second press would queue it twice
    if (s_asked || nativeWardrobe::storeUp()) return;
    if (spot == 4 && weapons::carriedList(game::me()).empty()) return util::notify("You have no weapons with you");
    if (!jobs::post("Skybase shop", [spot, was = game::coords(game::me())] {
            const struct Done { ~Done() { s_asked = false; } } done;  // however this ends, the next press counts again
            if (!g_on || g_going || g_leaving || g_fly.on || game::dist(game::coords(game::me()), was) > 3.f) return util::log("skybase: you have left spot %d: nothing opens", spot);
            std::string why;
            if (kOwn && spot == 2) nativeWardrobe::storePlace(toWorld(kBuyAt[0]), facing(kBuyYaw + 180.f));  // the gun an arm's length into the shop, not into the counter before you
            if (spot == 3) nativeWardrobe::storePlace(toWorld(kBuyAt[1]), facing(kBuyYaw + 180.f));  // your back to the counter: nothing of the shop is between you and the camera there
            if (spot == 4) nativeWardrobe::storePlace(spotLocker().position(), facing(kStoneYaw + 180.f));  // the weapons are shown an arm's length before you: into the room, not into the locker
            if (nativeWardrobe::storeOpen(spot == 4 ? 2 : spot - 2, &why)) g_coming = spot;
            else notOpened(spot, why.c_str());
        })) return notOpened(spot, "the menu is busy");
    s_asked = true;
}
void openPage(int spot) {
    if (spot == 3 && !g_look.step) g_look.p = game::me(), g_look.on = piecesOn(g_look.p);
    ui::open();
    const int to = spot == 2 ? g_gunPage : spot == 3 ? g_wearPage : g_lockPage;
    if (ui::currentMenu() != to) ui::push(to);
}
bool loungeSpots(double now, const Vector3& at);
bool liftSpots(double now, const Vector3& at);  // ported_skybase_lift.inl
bool looksSpots(double now, const Vector3& at);  // ported_skybase_looks.inl
void spots(double now, const Vector3& at) {
    static const char* const kLines[] = {"", "Take a parachute", "Weapons", "Clothes", "Storage locker", "Fill your ammo"};
    laterTick(now);
    if (!kOwn || kOwnShops) sellersLater(now), sellerTick(now, at);
    g_atRack = spotChutes().here(at, 1.2f);
    g_spot = 0;
    if (rangeSpot(now, at)) return;
    if (spotAmmo().here(at) && !g_filling) g_spot = 5;
    if (spotLocker().here(at)) g_spot = 4;
    if (g_atRack && !g_giving && !g_chute) g_spot = 1;
    if (!kOwn || kOwnShops) for (int i = 0; i < 2; ++i) if (atCounter(i, at)) g_spot = 2 + i;
    if (!g_spot && liftSpots(now, at)) return;
    if (!g_spot && loungeSpots(now, at)) return;
    if ((!kOwn || kOwnShops) && !g_spot && looksSpots(now, at)) return;
    if (!spotTick(now, g_spot, kLines[g_spot])) return;
    g_spot == 1 ? void(giveChute(true)) : g_spot == 5 ? fillUp() : openShop(g_spot);
}
