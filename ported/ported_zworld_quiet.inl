// Zombie World: nothing of the story or the side business starts. Included by ported_zworld.cpp.
// The buttons themselves are kept from the game inside its own reading of the pad and the keyboard (pads.cpp), so no press slips through between ticks.
// Near a mission's mark, a person of a street event, an activity, an easter egg or a collectible the buttons for the game's prompts do nothing, and
// collectibles near you are out of sight and can't be taken. No script is stopped and nothing is marked, found or saved. A mission that starts all the
// same ends Zombie World at once (run()).
namespace places {
#include "../nocat/collect_data.inc"
struct Egg { const char *name, *text, *needs; int group; const char* region; float x, y, z; bool part; };
const Egg kEggs[] = {
#include "../nocat/eggs_data.inc"
};
}  // namespace places
constexpr uint32_t kBlips = 0x7BC6828;  // the list the game's own minimap draws from (ported_fight_shots.inl)
std::vector<int> missionMarks(std::vector<uint32_t>* all = nullptr) {  // missions, objectives, activities; all: every blip's style, for the lab
    std::vector<int> out;
    uintptr_t list = 0, first = 0, wordsAt = 0;
    uint8_t head[0x34], b[0x150];
    uint32_t size = 0, fit = 0, inUse = 0;
    if (!base() || !game::nativeOk(0x684259FCDFE3CE68ull) || !peek(base() + kBlips, &list, sizeof list) || list < 0x10000 || !peek(list, head, sizeof head)) return out;
    memcpy(&first, head, 8), memcpy(&size, head + 8, 4), memcpy(&fit, head + 0xC, 4), memcpy(&wordsAt, head + 0x28, 8), memcpy(&inUse, head + 0x30, 4);
    if (size < sizeof b || size > 0x1000 || !fit || fit > 0x4000 || !inUse) return out;
    static std::vector<uint32_t> words;
    words.resize(fit);
    if (!peek(wordsAt, words.data(), fit * sizeof(uint32_t))) return out;
    static const uint32_t kStart[] = {util::joaat("blip_style_mission"), util::joaat("blip_style_objective"), util::joaat("blip_style_objective_minor"), util::joaat("blip_style_activity"), util::joaat("blip_style_investigation")};
    for (uint32_t i = 0; i < fit && out.size() < 64; ++i) {
        if ((words[i] & inUse) != inUse || !peek(first + uintptr_t(i) * size, b, sizeof b) || b[0x14A]) continue;
        uint32_t style;
        int id;
        memcpy(&style, b + 0x88, 4), memcpy(&id, b + 0x140, 4);
        if (all) all->push_back(style);
        if (std::find(std::begin(kStart), std::end(kStart), style) != std::end(kStart)) out.push_back(id);
    }
    return out;
}

enum Why { kFree, kMissionMark, kEvent, kActivity, kEgg, kCollectible };
Why g_quiet = kFree;
bool g_padKept = false, g_keyKept = false;
struct Mark { Vector3 at; };
std::vector<Mark> g_marks;
double g_quietNext = 0, g_marksNext = 0, g_itemsNext = 0;
unsigned g_told = 0;  // what has been said since it began: each reason once
constexpr uint64_t kPickupIs = 0x52BF8B2E503E358Aull, kPickupObject = 0x9CF4DA51AF6643AAull, kNoCollect = 0x8F449242470AF9DFull;
struct Item { Entity e; bool shown, solid, froze; };  // a pickup, or a thing a collectible is
std::vector<Item> g_items;
Entity g_things[4096];
int g_thingN = 0, g_thingAt = 0;
bool lies(int group) { return group == 0 || group == 1 || (group >= 3 && group <= 5); }  // cards, flamingos, doubloons, the wreck's, meteorites: things that lie or stand there

void quietBack() {
    for (const Item& i : g_items) {
        if (!game::exists(i.e)) continue;
        if (game::nativeOk(kNoCollect) && !i.solid) vh::invoke<void>(kNoCollect, i.e, FALSE);
        if (i.solid) ENTITY::SET_ENTITY_COLLISION(i.e, TRUE, TRUE, FALSE);
        if (i.froze) ENTITY::FREEZE_ENTITY_POSITION(i.e, FALSE);
        if (i.shown) ENTITY::SET_ENTITY_VISIBLE(i.e, TRUE);
    }
    g_items.clear();
    g_marks.clear();
    g_quiet = kFree;
    g_padKept = g_keyKept = false;
    pads::nocatWorldPad(0);
    g_thingN = g_thingAt = 0;
    g_quietNext = g_marksNext = g_itemsNext = 0;
}
bool heldItem(const Entity& e) { for (const Item& i : g_items) if (i.e == e) return true; return false; }
float toCollectible(const Vector3& at, float level = 6.f) {
    float best = 1e9f;
    for (const places::Spot& s : places::kSpots) if (lies(s.group)) { const float d = std::hypot(s.x - at.x, s.y - at.y); if (d < best && (s.z == 0.f || std::fabs(s.z - at.z) < level)) best = d; }
    return best;
}
void holdPickup(const Entity& e) {
    if (heldItem(e) || g_items.size() >= 64 || game::spawnedByKerosene(e)) return;
    const bool shown = yes(ENTITY::IS_ENTITY_VISIBLE(e));
    if (game::nativeOk(kNoCollect)) vh::invoke<void>(kNoCollect, e, TRUE);
    if (shown) ENTITY::SET_ENTITY_VISIBLE(e, FALSE);
    g_items.push_back({e, shown, false, false});
    ++g_count.items;
}
void holdThing(const Entity& e) {  // no pickup: out of sight, and a shot goes through (the flamingos count by being shot)
    if (heldItem(e) || g_items.size() >= 64 || game::spawnedByKerosene(e) || !yes(ENTITY::IS_ENTITY_VISIBLE(e)) || !game::nativeOk(kIsFrozen)) return;
    const bool frozen = yes(vh::invoke<BOOL>(kIsFrozen, e));
    if (!frozen) ENTITY::FREEZE_ENTITY_POSITION(e, TRUE);
    vanish(e);
    g_items.push_back({e, true, true, !frozen});
    ++g_count.items;
}
void itemsTick(double now, const Vector3& you) {
    for (int k = 0; k < 60 && g_thingAt < g_thingN; ++k) {
        const Entity e = g_things[g_thingAt++];
        if (game::exists(e) && game::dist(game::coords(e), you) < 70.f && toCollectible(game::coords(e)) < 1.6f && !heldItem(e)) holdThing(e);
    }
    if (g_thingAt < g_thingN || (now < g_itemsNext && g_itemsNext - now < 5.0)) return;
    g_itemsNext = now + 2.0;
    g_items.erase(std::remove_if(g_items.begin(), g_items.end(), [](const Item& i) { return !game::exists(i.e); }), g_items.end());
    if (toCollectible(you, 60.f) > 60.f) return;
    static Entity picks[256];
    const int n = game::nativeOk(kPickupIs) && game::nativeOk(kPickupObject) ? std::clamp(worldGetAll(VH_WORLD_PICKUPS, picks, 256), 0, 256) : 0;
    for (int i = 0; i < n; ++i) {
        if (!yes(vh::invoke<BOOL>(kPickupIs, picks[i]))) continue;
        const Entity o = vh::invoke<Entity>(kPickupObject, picks[i]);
        if (o.valid() && game::exists(o) && toCollectible(game::coords(o)) < 5.f) holdPickup(o);
    }
    g_thingN = std::clamp(worldGetAll(VH_WORLD_OBJECTS, g_things, 4096), 0, 4096);
    g_thingAt = 0;
}
Why quietHere(const Vector3& at) {
    for (const Mark& m : g_marks) if (flat(m.at, at) < 15.f) return kMissionMark;
    for (const Hidden& h : g_hidden) if (h.ped && h.script && game::exists(h.e) && game::dist(game::coords(h.e), at) < 6.f) return kEvent;
    for (const places::Spot& s : places::kSpots) if (std::hypot(s.x - at.x, s.y - at.y) < (lies(s.group) ? 6.f : 12.f) && (s.z == 0.f || std::fabs(s.z - at.z) < 8.f)) return lies(s.group) ? kCollectible : kActivity;
    for (const places::Egg& e : places::kEggs) if (std::hypot(e.x - at.x, e.y - at.y) < 10.f && (e.z == 0.f || std::fabs(e.z - at.z) < 12.f)) return kEgg;
    return kFree;
}
bool phoneOut(const Ped& me) { return game::nativeOk(0x7D0DA88AD501AD08ull) && (yes(PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(me, FALSE)) || yes(PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(me, TRUE))); }
void quietTick(double now, const Ped& me) {
    const Vector3 you = game::coords(me);
    if (now >= g_marksNext || g_marksNext - now > 5.0) {
        g_marksNext = now + 3.0;
        g_marks.erase(std::remove_if(g_marks.begin(), g_marks.end(), [&](const Mark& m) { return flat(m.at, you) > 40.f; }), g_marks.end());  // the map drops a mark now and then (phone out, a card on screen): the one you stand at stays
        for (const int id : missionMarks()) { const Vector3 at = HUD::GET_BLIP_COORDS(id); if (flat(at, you) < 400.f && std::none_of(g_marks.begin(), g_marks.end(), [&](const Mark& m) { return flat(m.at, at) < 1.f; })) g_marks.push_back({at}); }
    }
    if (now >= g_quietNext || g_quietNext - now > 2.0) {
        g_quietNext = now + 0.3;
        g_quiet = quietHere(you);
        static const char* const kSay[] = {nullptr, "Missions wait until you end Zombie World", "Nobody is here to help you until you end Zombie World", "Activities wait until you end Zombie World", nullptr, "Collectibles wait until you end Zombie World"};  // an egg would give itself away
        if (kSay[g_quiet] && !(g_told & 1u << g_quiet)) g_told |= 1u << g_quiet, util::notify("%s", kSay[g_quiet]);
    }
    itemsTick(now, you);
    static bool s_kept = false;
    if (g_quiet == kFree || phoneOut(me)) { g_padKept = g_keyKept = false; if (std::exchange(s_kept, false)) pads::nocatWorldPad(0); return; }
    // On foot: triangle and D-pad right on a pad, E on a keyboard. Triangle stays yours beside a car you could take, and everything does in one.
    static double s_carNext = 0;
    static bool s_car = false;
    if (now >= s_carNext || s_carNext - now > 2.0) {
        s_carNext = now + 0.4;
        s_car = false;
        static Entity s_cars[512];
        for (int i = 0, n = std::clamp(nocatAll(1, s_cars, 512), 0, 512); i < n && !s_car; ++i) s_car = game::exists(s_cars[i]) && game::dist(game::coords(s_cars[i]), you) < 4.5f;
    }
    if (!game::vehicle().valid()) {
        s_kept = true;
        g_padKept = pads::nocatWorldPad(s_car ? 0x0008u : 0x8008u);
        g_keyKept = pads::blockKey('E');
    } else { g_padKept = g_keyKept = false; if (std::exchange(s_kept, false)) pads::nocatWorldPad(0); }
    static const uint32_t kPrompts[] = {  // never the ones for cars, weapons and healing
        util::joaat("INPUT_CONTEXT"), util::joaat("INPUT_CONTEXT_SECONDARY"), util::joaat("INPUT_CONTEXT_A"), util::joaat("INPUT_CONTEXT_B"), util::joaat("INPUT_CONTEXT_X"), util::joaat("INPUT_CONTEXT_Y"),
        util::joaat("INPUT_CONTEXT_LT"), util::joaat("INPUT_CONTEXT_RT"), util::joaat("INPUT_TALK"), util::joaat("INPUT_INTERACT_LOCKON"), util::joaat("INPUT_INTERACT_LOCKON_Y"), util::joaat("INPUT_INTERACT_LOCKON_ROB"),
        util::joaat("INPUT_INTERACT_OPTION"), util::joaat("INPUT_INTERACT_OPTION1"), util::joaat("INPUT_INTERACT_OPTION2"), util::joaat("INPUT_SHOP_BUY"), util::joaat("INPUT_MINIGAME_ACTION")};
    static const uint32_t kTake[] = {util::joaat("INPUT_LOOT"), util::joaat("INPUT_LOOT2"), util::joaat("INPUT_PICKUP"), util::joaat("INPUT_PICKUP_CARRIABLE"), util::joaat("INPUT_PICKUP_CARRIABLE2")};
    for (const uint32_t c : kPrompts) for (const int group : {0, 2}) PAD::DISABLE_CONTROL_ACTION(group, c, TRUE);
    if (g_quiet == kCollectible || g_quiet == kEgg) for (const uint32_t c : kTake) for (const int group : {0, 2}) PAD::DISABLE_CONTROL_ACTION(group, c, TRUE);
}
