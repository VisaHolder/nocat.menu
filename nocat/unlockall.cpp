// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// Unlock Everything: cards, treasures, magazines, guns, clothes, skills, the map, the shops' locked things and the collection, all at once or one kind at a time.
// Left alone on purpose: story items and flags, missions, homes and businesses (the game has no way to set them that doesn't risk the save), and paid editions.
#include "kerosene.h"
#include "training_data.h"
#include <algorithm>
#include <map>
#include <string>
#include <vector>
namespace items { int nocatCats(); const char* nocatCat(int c); std::string nocatCatName(int c); std::vector<uint32_t> nocatList(int c); int nocatHave(uint32_t h); void nocatRefresh(); int buildMenu(); }
namespace wardrobe { int nocatMissing(std::vector<uint32_t>* out); int nocatAdd(uint32_t id); int nocatKind(uint32_t id); void nocatReload(); }
namespace weapons { std::vector<uint32_t> nocatGuns(); bool nocatHas(uint32_t w); bool nocatStore(uint32_t w); }
namespace world { void nocatReveal(); }
namespace wallet { int addItems(const Ped& who, const uint32_t* items, int count, int* kept, int* refused); }
namespace nocat::collect { int groups(); const char* groupName(int g); int keyed(int g); int marked(int g); int mark(int g); bool canMark(int g); bool quest(int g); }
namespace nocat::unlocks { void rows(ui::Menu& m); void all(); }
namespace nocat::unlockall {
namespace {
int g_batch = 1;  // in one go
bool g_busy = false, g_stop = false;
std::string g_step;
double g_asked = -100;
const char* kAsk = "";
bool sure(const char* what) {  // a second press: none of it can be undone
    const double now = util::now();
    if (kAsk == what && now - g_asked < 6.0) { g_asked = -100; return true; }
    kAsk = what;
    g_asked = now;
    util::notify("This can't be undone: save in another slot first. Then press again");
    return false;
}
bool lead() {
    const uint32_t m = uint32_t(wardrobe::inventoryOf(game::me()));
    if (m == uint32_t(-1)) return util::notify("Be Jason or Lucia first"), false;
    if (weatherfix::missionNow() > 0) return util::notify("Finish or leave the mission first"), false;
    return true;
}
bool leftOut(int c) { const std::string n = items::nocatCat(c); return n == "Story Items" || n == "Hidden & Unused" || n == "Hunting & Wildlife"; }
// Job: every item of a kind you don't have, 25 in one go as the game's own purchases take them.
int giveItems(int c) {
    items::nocatRefresh();
    std::vector<uint32_t> want;
    for (uint32_t h : items::nocatList(c)) if (items::nocatHave(h) == 0) want.push_back(h);
    const int had = int(want.size());
    int quiet = 0;
    for (size_t i = 0; i < want.size() && !g_stop; i += size_t(g_batch)) {
        const int n = int(std::min<size_t>(size_t(g_batch), want.size() - i));
        int kept = 0, refused = 0;
        const int r = wallet::addItems(game::me(), &want[i], n, &kept, &refused);
        g_step = util::fmt("%s: %d of %d", items::nocatCatName(c).c_str(), int(i) + n, had);
        bool in = false;
        for (int f = 0; r == 0 && f < (quiet >= 3 ? 10 : 45) && !in; ++f) { WAIT(0); in = f % 2 == 1 && items::nocatHave(want[i]) > 0; }
        if (r) WAIT(0);
        quiet = in ? 0 : quiet + 1;  // some kinds (magazines) aren't kept as things: they only count as found
        if (r == 4 || r < 0) break;
        if (r) util::log("unlock: %s: batch at %d answered %d (%d kept, %d refused)", items::nocatCat(c), int(i), r, kept, refused);
    }
    items::nocatRefresh();
    int left = 0;
    for (uint32_t h : want) left += items::nocatHave(h) == 0;
    util::log("unlock: %s: %d were missing, %d still are", items::nocatCat(c), had, left);
    return had - left;
}
int giveGuns() {
    int n = 0;
    const std::vector<uint32_t> all = weapons::nocatGuns();
    for (size_t i = 0; i < all.size() && !g_stop; ++i) {
        g_step = util::fmt("Guns: %d of %d", int(i) + 1, int(all.size()));
        if (weapons::nocatHas(all[i])) continue;
        const bool ok = weapons::nocatStore(all[i]);
        n += ok;
        if (!ok) util::log("unlock: gun %08X not taken", all[i]);
        WAIT(0);
    }
    util::log("unlock: guns: %d new of %d", n, int(all.size()));
    return n;
}
int giveClothes() {
    std::vector<uint32_t> want;
    wardrobe::nocatReload();
    const int before = wardrobe::nocatMissing(&want);
    int left = before, says[12] = {};
    std::map<int, int> full;
    for (size_t i = 0; i < want.size() && !g_stop; ++i) {
        const int kind = wardrobe::nocatKind(want[i]);
        if (full[kind] >= 2) { ++says[10]; if (i % 200 == 199) WAIT(0); if (i + 1 != want.size()) continue; }  // the game keeps 50 of a kind
        const int said = full[kind] >= 2 ? 6 : wardrobe::nocatAdd(want[i]);
        if (said == 6) ++full[kind];
        ++says[std::clamp(said + 4, 0, 11)];
        WAIT(0);
        if (i % 50 != 49 && i + 1 != want.size()) continue;
        g_step = util::fmt("Clothes: %d of %d", int(i) + 1, int(want.size()));
        for (int f = 0; f < 20; ++f) WAIT(0);
        wardrobe::nocatReload();
        const int now = wardrobe::nocatMissing(nullptr);
        left = now;
        util::log("unlock: clothes: %d tried, %d left; answers fault %d, in %d, not ready %d, no transaction %d, nothing %d, no slot %d, full %d", int(i) + 1, left, says[3], says[4], says[5], says[6], says[7], says[9], says[10]);
    }
    util::log("unlock: clothes: %d were missing, %d still are", before, left);
    return before - left;
}
int giveSkills() {
    int n = 0;
    for (int f = 0; f < 600 && training::ready(util::now(), 3) != 3; ++f) WAIT(0);
    for (int who = 0; who < 2; ++who) for (auto k : {training::Strength, training::Cardio, training::Focus}) {
        training::Value v;
        if (!training::read(who, k, v) || v.level >= training::kTopRegular) continue;
        n += training::write(who, k, {training::kTopRegular, 0, 0});
    }
    util::log("unlock: skills: %d raised", n);
    return n;
}
void run(const char* what, std::function<int()> f) {
    if (g_busy) return util::notify("Still busy: %s", g_step.c_str());
    if (!lead()) return;
    g_busy = true;
    g_stop = false;
    g_step = what;
    if (!jobs::post(what, [what = std::string(what), f = std::move(f)] {
            const int n = f();
            g_busy = false;
            util::notify("%s: %d new%s", what.c_str(), n, g_stop ? ", stopped" : "");
            ui::refresh();
        })) g_busy = false;
}
int everything() {
    int n = giveSkills();
    for (int c = 0; c < items::nocatCats() && !g_stop; ++c) if (!leftOut(c)) n += giveItems(c);
    if (!g_stop) n += giveGuns();
    if (!g_stop) n += giveClothes();
    for (int g = 0; g < collect::groups() && !g_stop; ++g) if (collect::canMark(g) && !collect::quest(g)) { g_step = std::string("Collection: ") + collect::groupName(g); n += collect::mark(g); }
    if (!g_stop) { unlocks::all(); world::nocatReveal(); }
    return n;
}
}  // namespace
int buildMenu(int itemsPage, int wardrobePage, int weaponsPage, int collectPage) {
    const int id = ui::create("Unlock Everything"), kinds = ui::create("Unlock Cards and Items"), coll = ui::create("Mark as Found"), shops = ui::create("Shop Unlocks");
    ui::get(id)
        .action("Unlock It All", "Everything on this page for the character you play: cards, treasures, guns, clothes, skills, the map and the collection. Takes a few minutes. Story items, side quests, missions, homes and businesses are left alone.",
                [] { if (g_busy) return util::notify("Still busy: %s", g_step.c_str()); if (sure("all")) run("Unlock It All", everything); })
        .val([] { return g_busy ? g_step : std::string(); })
        .action("Stop", "Stops what is running. What you got stays.", [] { if (g_busy) g_stop = true; else util::notify("Nothing is running"); })
        .link("Cards and Items", kinds, "STAKS cards, treasures, magazines, books, memberships, watches and the rest: a kind at a time.")
        .action("All Guns", "Every gun, put in your locker at home. What you carry stays.", [] { run("All Guns", giveGuns); })
        .action("All Clothes", "Fills the wardrobe of the character you play. The game keeps 50 of each kind (shirts, shoes, tattoos...) at once: the rest is open in the shops with Shop Unlocks.", [] { run("All Clothes", giveClothes); })
        .action("Max Skills", "Strength, cardio and focus at their highest, for both.", [] { run("Max Skills", giveSkills); })
        .action("Whole Map", "Takes the fog off the map.", [] { if (sure("map")) world::nocatReveal(); })
        .link("Shop Unlocks", shops, "Car parts, guns and clothes the shops keep for a challenge or the story.")
        .link("Mark as Found", coll, "Counts cards, magazines, street art and others as found, as if you had picked them up.")
        .link("Pick One Item", itemsPage, "Any card, treasure or other item by name.")
        .link("Pick One Gun", weaponsPage, "Any gun, with its parts.")
        .link("Pick One Piece of Clothing", wardrobePage, "Any piece, put on right away.")
        .link("Go Find Them Yourself", collectPage, "Takes you to every collectable, nearest first.");
    ui::get(kinds).rebuild = [](ui::Menu& m) {
        items::nocatRefresh();
        for (int c = 0; c < items::nocatCats(); ++c) {
            if (leftOut(c)) continue;
            int have = 0;
            const std::vector<uint32_t> l = items::nocatList(c);
            for (uint32_t h : l) have += items::nocatHave(h) > 0;
            const std::string name = items::nocatCatName(c), v = util::fmt("%d / %d", have, int(l.size()));
            m.action("All " + name, "Gives you every one you don't have.", [c, name] { run(("All " + name).c_str(), [c] { return giveItems(c); }); }).val([v] { return v; });
        }
    };
    for (int g = 0; g < collect::groups(); ++g) {
        if (!collect::canMark(g)) continue;
        const std::string name = collect::groupName(g);
        ui::get(coll).action(name, collect::quest(g) ? "Counts all of them as found. Careful: this moves a side quest on. Characters text you and the map changes, as if you had found them yourself." : "Counts all of them as found.", [g, name] { if (sure(collect::groupName(g))) run(name.c_str(), [g] { return collect::mark(g); }); })
            .val([g] { return util::fmt("%d / %d", collect::marked(g), collect::keyed(g)); });
    }
    unlocks::rows(ui::get(shops));
    return id;
}
}  // namespace nocat::unlockall
