// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
#include <iostream>
#include <fstream>
#include <filesystem>
#include <cmath>
#include "gameManager.h"
#include "tileCatalogue.h"
#include "content.h"
#include "logistics.h"
#include "lineArt.h"
#include "fixed_sizes.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}
static bool near(double _a, double _b, double _tol = 1e-6) { return std::abs(_a - _b) <= _tol * std::max(1.0, std::abs(_b)); }
static std::string f(double _x, int _d = 2) { char t[48]; snprintf(t, sizeof(t), "%.*f", _d, _x); return t; }
namespace fs = std::filesystem;
static const std::string game = SB_GAME_DIR;
static const std::string cases = SB_WORK_DIR "/logistics_cases";
static textureManager tm;
const double dt = 0.1;

static bool put(station& _st, int _x, int _y, const char* _key, int _level = 0)
{
    return _st.getIsoLevel(float(_level))->addObjectToTile(sf::Vector2f(float(_x), float(_y)), _key);
}
static tileObject* find(station& _st, int _x, int _y, const std::string& _key, int _level = 0)
{
    isometricLevel* l = _st.getIsoLevel(float(_level));
    for (tileObject* o : l->levelTiles[l->coords2TileIndex(_x, _y)].allObjects()) if (o->tileTextureKey == _key) return &o->machine();
    return nullptr;
}
//the items network a tile is on
static const logisticsIsland& at(const logisticsNetwork& _items, int _x, int _y, int _level = 0)
{
    const int node = _items.network().nodeAt(_level, sf::Vector2i(_x, _y));
    return _items.island(node >= 0 ? _items.network().nodes()[node].island : -1);
}
static void run(logisticsNetwork& _items, double _seconds)
{
    for (int i = 0; i < int(std::round(_seconds / dt)); i++) _items.tick(dt);
}

int main()
{
    if (!fixedSizes::load(SB_WORK_DIR "/logistics_sizes")) return 1;   // (its sums are for containers, tanks and tubes of these sizes)
    for (const char* key : { "empty", "floor", "tube", "riserTube", "crate", "cargoContainer", "slowTube" })
        tm.addTexture(key, "no_such_file.png");
    const materialInfo& ore = *findMaterial("iron_ore");
    const materialInfo& ice = *findMaterial("ice");

    // ---- the catalogue ----
    const tileTypeInfo* tube = findTileType("tube");
    check(tube && tube->items.tube && !tube->items.vertical && tube->items.rate == 2.0 && findSetting(*tube, "c") && tube->drawArms == "cross",
        "the item tube: 2 kg/s, a line piece with a shape");
    check(findTileType("riserTube") && findTileType("riserTube")->items.vertical && kindFamilyOf("riserTube") && kindFamilyOf("riserTube")->labels[3] == "Tube",
        "the tube riser is the Riser's fourth kind");
    check(items::summary(tube->items) == "Item tube: 2.0 kg/s", "summary: " + items::summary(tube->items));

    // ---- a container's out port to a crate ----
    {
        station st(&tm); st.appendNewIsoLevel(9, 5, 64, "floor");
        put(st, 2, 2, "cargoContainer");                     // 2,2 - 3,2: in on the UL face of 2,2, out on the LR face of 3,2
        put(st, 4, 2, "tube"); put(st, 5, 2, "tube");
        put(st, 6, 2, "crate");
        tileObject* container = find(st, 3, 2, "cargoContainer");
        tileObject* crate = find(st, 6, 2, "crate");
        storage::put(*container, ore, 100);
        logisticsNetwork items(st);
        run(items, 1.0);
        check(items.network().islands().size() == 2 && items.endpoints().size() == 3 && items.network().nodes()[items.network().nodeAt(0, sf::Vector2i(3, 2))].island ==
            items.network().nodes()[items.network().nodeAt(0, sf::Vector2i(6, 2))].island, "the container's out port and the crate are one network (its in port, unjoined, another)");
        check(near(storage::amountOf(*crate, "iron_ore"), 2.0) && near(storage::amountOf(*container, "iron_ore"), 98.0),
            "after 1 s at the tube's 2 kg/s: 2 kg in the crate, 98 kg left (" + f(storage::amountOf(*crate, "iron_ore")) + ")");
        check(near(items.rateOf(*container), -2.0) && near(items.rateOf(*crate), 2.0) && near(items.totalMoving(), 2.0), "rates: -2 out of the container, +2 into the crate");
        check(lineArt::linkedSides(st, 0, sf::Vector2i(4, 2), *find(st, 4, 2, "tube")) == 1 + 8, "the tube at 4,2 draws arms to the container's port (UL) and on (LR)");
        check(!put(st, 4, 2, "tube"), "one tube per tile");
        // the crate full: the container's out port is blocked
        storage::put(*crate, ore, 5000);
        run(items, 0.5);
        check(at(items, 4, 2).blocked == 1 && at(items, 4, 2).blockedWhat == "Iron ore" && near(items.totalMoving(), 0.0), "the crate full: the output is blocked (iron ore)");
    }

    // ---- out to in first; then buffers; buffers supply in ports ----
    {
        station st(&tm); st.appendNewIsoLevel(10, 5, 64, "floor");
        put(st, 2, 2, "cargoContainer");                     // A: out at 3,2 LR
        for (int x = 4; x <= 6; x++) put(st, x, 2, "tube");
        put(st, 7, 2, "cargoContainer");                     // B: in at 7,2 UL (facing 6,2)
        put(st, 5, 3, "crate");                              // a buffer off the tube at 5,2
        tileObject* a = find(st, 3, 2, "cargoContainer");
        tileObject* b = find(st, 8, 2, "cargoContainer");
        tileObject* crate = find(st, 5, 3, "crate");
        storage::put(*a, ore, 100);
        logisticsNetwork items(st);
        run(items, 2.0);
        check(near(storage::amountOf(*b, "iron_ore"), 4.0) && storage::amountOf(*crate, "iron_ore") == 0.0, "out to in first: 4 kg into B in 2 s, none to the crate");
        // B can take no more ore (full by weight): the overflow goes to the buffer
        storage::put(*b, *findMaterial("iron"), 20000);
        run(items, 2.0);
        check(near(storage::amountOf(*crate, "iron_ore"), 4.0) && near(storage::amountOf(*b, "iron_ore"), 4.0), "B full: the next 4 kg go to the buffer crate");
        // a filter on the crate that doesn't take ore: blocked
        crate->setAccepts("ice");
        run(items, 1.0);
        check(at(items, 5, 2).blocked == 1 && near(storage::amountOf(*crate, "iron_ore"), 4.0), "the crate only takes ice: ore has nowhere to go (blocked)");
        crate->setAccepts("");
        // the buffer supplies an in port: empty A and B, put ice in the crate
        storage::empty(*a); storage::empty(*b); storage::empty(*crate);
        storage::put(*crate, ice, 10);
        run(items, 1.5);
        check(near(storage::amountOf(*b, "ice"), 3.0) && near(storage::amountOf(*crate, "ice"), 7.0), "the buffer crate supplies B's in port: 3 kg of ice in 1.5 s");
        check(storage::amountOf(*a, "ice") == 0.0, "but never A (its port only sends)");
    }

    // ---- buffers don't pass between themselves; a container never sends to itself ----
    {
        station st(&tm); st.appendNewIsoLevel(10, 5, 64, "floor");
        put(st, 2, 2, "crate"); put(st, 3, 2, "tube"); put(st, 4, 2, "crate");
        storage::put(*find(st, 2, 2, "crate"), ore, 50);
        logisticsNetwork items(st);
        run(items, 2.0);
        check(near(storage::amountOf(*find(st, 2, 2, "crate"), "iron_ore"), 50.0) && items.totalMoving() == 0.0, "crate to crate: nothing moves (both are buffers)");

        station loop(&tm); loop.appendNewIsoLevel(10, 6, 64, "floor");
        put(loop, 3, 3, "cargoContainer");                  // 3,3 - 4,3: in UL of 3,3 (from 2,3), out LR of 4,3 (to 5,3)
        for (sf::Vector2i p : { sf::Vector2i(2, 3), sf::Vector2i(2, 2), sf::Vector2i(3, 2), sf::Vector2i(4, 2), sf::Vector2i(5, 2), sf::Vector2i(5, 3) })
            put(loop, p.x, p.y, "tube");
        tileObject* container = find(loop, 4, 3, "cargoContainer");
        storage::put(*container, ore, 30);
        logisticsNetwork items2(loop);
        run(items2, 2.0);
        check(items2.network().islands().size() == 1 && near(storage::amountOf(*container, "iron_ore"), 30.0) && items2.totalMoving() == 0.0,
            "its out port tubed round to its own in port: it doesn't send to itself");
    }

    // ---- the slowest tube sets the rate; ports touching with no tube ----
    {
        const std::string folder = cases + "/slow";
        fs::remove_all(folder);
        fs::create_directories(folder);
        fs::copy(game + "/content", folder, fs::copy_options::recursive);
        std::ofstream(folder + "/extra.toml") << "[item.slowTube]\nart = \"tiles/tube.png\"\nshape = true\nitems.tube = { kg_per_s = 0.5 }\n";
        content::load(folder);
        station st(&tm); st.appendNewIsoLevel(9, 5, 64, "floor");
        put(st, 2, 2, "cargoContainer");
        put(st, 4, 2, "tube"); put(st, 5, 2, "slowTube"); put(st, 6, 2, "tube");
        put(st, 7, 2, "crate");
        storage::put(*find(st, 3, 2, "cargoContainer"), ore, 100);
        logisticsNetwork items(st);
        run(items, 2.0);
        check(near(at(items, 5, 2).capacity, 0.5) && near(storage::amountOf(*find(st, 7, 2, "crate"), "iron_ore"), 1.0), "a 0.5 kg/s tube in the line: 1 kg in 2 s");
        fixedSizes::load(SB_WORK_DIR "/logistics_sizes");

        station touch(&tm); touch.appendNewIsoLevel(9, 5, 64, "floor");
        put(touch, 2, 2, "cargoContainer");
        put(touch, 4, 2, "crate");                          // right against its out port
        storage::put(*find(touch, 3, 2, "cargoContainer"), ore, 100);
        logisticsNetwork items2(touch);
        run(items2, 2.0);
        check(near(at(items2, 4, 2).capacity, logisticsTuning::directRate) && near(storage::amountOf(*find(touch, 4, 2, "crate"), "iron_ore"), 2.0 * logisticsTuning::directRate),
            "a crate right against the port, no tube: the direct rate (" + f(logisticsTuning::directRate) + " kg/s)");
    }

    // ---- nothing made or lost ----
    {
        station st(&tm); st.appendNewIsoLevel(12, 6, 64, "floor");
        put(st, 2, 2, "cargoContainer"); put(st, 2, 4, "cargoContainer");
        for (int x = 4; x <= 9; x++) put(st, x, 2, "tube");
        put(st, 4, 3, "tube"); put(st, 4, 4, "tube");
        put(st, 10, 2, "cargoContainer");                   // in at 10,2 UL
        put(st, 6, 3, "crate"); put(st, 8, 3, "crate");
        storage::put(*find(st, 3, 2, "cargoContainer"), ore, 400);
        storage::put(*find(st, 3, 4, "cargoContainer"), ice, 300);
        storage::put(*find(st, 6, 3, "crate"), *findMaterial("slag"), 50);
        auto total = [&]() {
            double kg = 0.0;
            for (tileObject* o : { find(st, 3, 2, "cargoContainer"), find(st, 3, 4, "cargoContainer"), find(st, 11, 2, "cargoContainer"), find(st, 6, 3, "crate"), find(st, 8, 3, "crate") })
                kg += storage::usedKg(*o);
            return kg;
        };
        logisticsNetwork items(st);
        run(items, 60.0);
        check(near(total(), 750.0, 1e-9) && near(storage::amountOf(*find(st, 11, 2, "cargoContainer"), "iron_ore") + storage::amountOf(*find(st, 11, 2, "cargoContainer"), "ice"), 120.0, 1e-6),
            "a minute of two senders sharing a 2 kg/s network: 120 kg delivered, 750 kg in all as before");
        check(storage::amountOf(*find(st, 11, 2, "cargoContainer"), "iron_ore") > 30.0 && storage::amountOf(*find(st, 11, 2, "cargoContainer"), "ice") > 30.0,
            "both senders get their turn (ore " + f(storage::amountOf(*find(st, 11, 2, "cargoContainer"), "iron_ore"), 0) + " kg, ice " +
            f(storage::amountOf(*find(st, 11, 2, "cargoContainer"), "ice"), 0) + " kg)");
    }

    // ---- saved: the filter and what moved ----
    {
        gameManager gm;
        station st(&tm); st.appendNewIsoLevel(6, 3, 64, "floor");
        put(st, 2, 2, "crate");
        tileObject* crate = find(st, 2, 2, "crate");
        crate->setAccepts("ice");
        storage::put(*crate, ice, 12);
        check(crate->settingsText() == "@ice=12;accept=ice", "a crate's text: '@ice=12;accept=ice' (got '" + crate->settingsText() + "')");
        gm.saveStationToDisc(&st, "testLogisticsStation");
        station loaded(&tm);
        check(gm.loadStationFromDisc(&loaded, "testLogisticsStation", &tm) && find(loaded, 2, 2, "crate")->accepts() == "ice" &&
            near(storage::amountOf(*find(loaded, 2, 2, "crate"), "ice"), 12.0), "the filter and the ice come back");
        tileObject odd(&tm, "crate");
        check(!odd.applySettingsText("accept=water") && odd.accepts().empty(), "a filter of a liquid: refused");
    }

    // ---- tube risers join levels ----
    {
        station st(&tm); st.appendNewIsoLevel(8, 4, 64, "floor"); st.appendNewIsoLevel(8, 4, 64, "floor");
        put(st, 2, 2, "cargoContainer");
        put(st, 4, 2, "tube"); put(st, 5, 2, "riserTube");
        put(st, 5, 2, "riserTube", 1); put(st, 6, 2, "crate", 1);
        storage::put(*find(st, 3, 2, "cargoContainer"), ore, 10);
        logisticsNetwork items(st);
        run(items, 1.0);
        check(at(items, 4, 2).moving > 0.0 && near(storage::amountOf(*find(st, 6, 2, "crate", 1), "iron_ore"), 2.0), "up a tube riser to a crate on level 1: 2 kg in 1 s");
    }

    std::cout << (failures ? "FAILURES: " : "ALL PASSED, failures=") << failures << "\n";
    return failures;
}
