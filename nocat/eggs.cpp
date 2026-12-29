// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// Teleport > Easter Eggs: every secret whose place is known, with a hint and what the story needs first. The list is eggs_data.inc.
#include "kerosene.h"
#include <algorithm>
#include <cstring>
#include <string>
#include <vector>
namespace nocat::ported_zworld { bool on(); }  // Zombie World: no secrets meanwhile
namespace nocat::eggs {
int buildMenu();
namespace {
struct Egg { const char *name, *text, *needs; int group; const char* region; float x, y, z; bool part; };
const Egg kEggs[] = {
#include "eggs_data.inc"
};
struct Group { int id; const char *name, *text; };
const Group kGroups[] = {
    {0, "Any Time", "Nothing needed first, as far as the guides say."},
    {1, "Chapter 1", "Eggs you can get from Chapter 1 on."},
    {2, "Chapter 2", "Eggs that need Chapter 2."},
    {3, "Chapter 3", "Eggs that need Chapter 3."},
    {4, "Chapter 4", "Eggs that need Chapter 4."},
    {5, "Chapter 5", "Eggs that need Chapter 5."},
    {6, "Chapter 6", "Eggs that need Chapter 6."},
    {7, "Needs a Mission", "Eggs tied to a mission or a side quest: the row says which."},
    {8, "Chapter Not Known", "Nobody has said yet what these need. Try them."},
};
std::string title(const Egg& e) {  // an extra spot, away from the egg it belongs to: with that egg's name
    const Egg* main = &e;
    while (main->part) --main;
    return main == &e ? std::string(e.name) : std::string(main->name) + ": " + (e.name + 3);
}
void go(const Egg& e) {
    if (nocat::ported_zworld::on()) { util::notify("Easter eggs wait until you end Zombie World"); return; }
    teleport::Request r;
    r.to = game::vec(e.x, e.y, e.z);
    r.mode = teleport::Mode::Ground;
    r.label = title(e);
    teleport::go(r);
}
void row(ui::Menu& m, const Egg& e, bool alone = false) {
    m.action(alone ? title(e) : std::string(e.name), e.text, [&e] { go(e); }).val([&e] { return std::string(e.needs); });
}
int count(int group, const char* region) {
    int n = 0;
    for (const Egg& e : kEggs) n += !e.part && (group < 0 || e.group == group) && (!region || !strcmp(e.region, region));
    return n;
}
}  // namespace

int buildMenu() {
    const int id = ui::create("Easter Eggs"), all = ui::create("All Easter Eggs"), close = ui::create("Nearest Easter Eggs");
    ui::get(close).rebuild = [](ui::Menu& m) {
        std::vector<std::pair<float, const Egg*>> v;
        const Vector3 me = game::coords(game::me());
        for (const Egg& e : kEggs) { const float dx = e.x - me.x, dy = e.y - me.y; v.push_back({dx * dx + dy * dy, &e}); }
        std::sort(v.begin(), v.end());
        for (size_t i = 0; i < v.size() && i < 25; ++i) row(m, *v[i].second, true);
    };
    for (const Egg& e : kEggs) row(ui::get(all), e);
    ui::get(id).link("Nearest to You", close, "The 25 closest to where you are now.")
        .link("All of Them", all, util::fmt("%d easter eggs, with the extra spots some of them have.", count(-1, nullptr)));
    for (const Group& g : kGroups) {
        const int n = count(g.id, nullptr);
        if (!n) continue;
        const int page = ui::create(util::fmt("Easter Eggs: %s", g.name).c_str());
        for (const Egg& e : kEggs) if (e.group == g.id) row(ui::get(page), e);
        ui::get(id).link(g.name, page, g.text).val([n] { return util::fmt("%d", n); });
    }
    return id;
}
}  // namespace nocat::eggs
