// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// damage and repairs: an object's damage (clamped, a part reads its machine's, saved with its settings, left out of
// copies); what it does in the simulations (a damaged generator gives less, a broken one is off the network, a broken
// cable breaks the circuit, a damaged one loses more; a broken floor is a hole, a damaged wall leaks more; a broken
// machine stops); repairs (mending over game time, taking iron from storage, waiting when there is none, the generator
// back on the network); the content field; the derelict start; and a save and load keeping the damage
#include <iostream>
#include <filesystem>
#include <cmath>
#include "gameManager.h"
#include "tileCatalogue.h"
#include "content.h"
#include "contentWriter.h"
#include "decks.h"
#include "simulation.h"
#include "world.h"
#include "thermalNetwork.h"
#include "electricalNetwork.h"
#include "processing.h"
#include "repair.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}
static std::string f(double _x, int _d = 2) { char t[48]; snprintf(t, sizeof(t), "%.*f", _d, _x); return t; }
namespace fs = std::filesystem;
static const std::string game = SB_GAME_DIR;
static const std::string cases = SB_WORK_DIR "/damage_cases";
static textureManager tm;

static bool put(isometricLevel& _l, int _x, int _y, const char* _key, const std::string& _settings = "")
{
    return _l.addObjectToTile(sf::Vector2f(float(_x), float(_y)), _key, _settings);
}
static tileObject* find(isometricLevel& _l, int _x, int _y, const char* _key)
{
    tileObject* found = nullptr;
    _l.levelTiles[_l.coords2TileIndex(_x, _y)].forEachObject([&](tileObject* _o) { if (_o->type && _o->type->key == _key) found = _o; });
    return found;
}
static int sourcesOn(const electricalNetwork& _p)
{
    int n = 0;
    for (const electricalDevice& d : _p.devices()) n += d.isSource ? 1 : 0;
    return n;
}

int main()
{
    fs::current_path(game);
    content::loadArt(tm);
    fs::create_directories(cases);
    const double dt = simulationManager::tickLength;

    // ---- an object's damage ----
    {
        station st(&tm);
        st.appendNewIsoLevel(8, 8, 64, "floor");
        isometricLevel& l = *st.getIsoLevel(0);
        put(l, 2, 2, "cable"); put(l, 2, 2, "generator");
        tileObject* gen = find(l, 2, 2, "generator");
        const std::uint64_t before = l.getRevision();
        l.setDamage(gen, 0.6);
        check(std::abs(gen->damage() - 0.6) < 1e-9 && std::abs(gen->condition() - 0.4) < 1e-9 && !gen->broken() && l.getRevision() != before,
            "damage 0.6: condition 0.4, not broken, the level marked changed");
        const std::uint64_t at6 = l.getRevision();
        l.setDamage(gen, 0.65);
        check(l.getRevision() == at6, "a step within the same tenth leaves the level as it is (no network rebuild)");
        l.setDamage(gen, 1.7);
        check(gen->damage() == 1.0 && gen->broken(), "clamped to 1: broken");
        l.setDamage(gen, 0.6);
        const std::string saved = gen->settingsText();
        check(saved.find("damage=0.6") != std::string::npos && gen->settingsText(false).find("damage") == std::string::npos,
            "saved with its settings (" + saved + "), left out of a copy");
        tileObject copy(&tm, "generator");
        copy.setTypeFromKey("generator");
        copy.applySettingsText(saved);
        check(std::abs(copy.damage() - 0.6) < 1e-9, "read back from its settings");
        put(l, 5, 5, "smelter");
        tileObject* smelter = find(l, 5, 5, "smelter");
        tileObject* part = nullptr;
        for (tile& t : l.levelTiles) t.forEachObject([&](tileObject* _o) { if (_o->isPart() && smelter && _o->owner == &smelter->machine()) part = _o; });
        l.setDamage(smelter ? &smelter->machine() : nullptr, 0.3);
        check(part && std::abs(part->damage() - 0.3) < 1e-9, "a big machine's part reads its machine's damage");
    }

    // ---- the networks ----
    {
        station st(&tm);
        st.appendNewIsoLevel(10, 4, 64, "floor");
        isometricLevel& l = *st.getIsoLevel(0);
        for (int x = 1; x <= 8; x++) put(l, x, 2, "cable");
        put(l, 1, 2, "generator");
        put(l, 8, 2, "heater");
        electricalNetwork power(st);
        power.tick(dt);
        auto heaterWatts = [&]() { for (const electricalDevice& d : power.devices()) if (!d.isSource) return d.power.real(); return -1.0; };
        const double whole = heaterWatts();
        tileObject* gen = find(l, 1, 2, "generator");
        l.setDamage(gen, 0.5);
        power.tick(dt);
        double rated = 0.0;
        for (const electricalDevice& d : power.devices()) if (d.isSource) rated = d.ratedPower();
        check(std::abs(rated - 2500.0) < 1.0, "a generator half damaged is rated at half (" + f(rated, 0) + " VA of 5000)");
        l.setDamage(gen, 1.0);
        power.tick(dt);
        check(sourcesOn(power) == 0 && std::abs(heaterWatts()) < 1.0, "broken: off the network, the heater gets nothing");
        l.setDamage(gen, 0.0);
        for (int x = 2; x <= 7; x++) l.setDamage(find(l, x, 2, "cable"), 0.9);
        for (int i = 0; i < 5; i++) power.tick(dt);
        const double worn = heaterWatts();
        check(worn < whole - 1.0 && worn > 0.0, "damaged cables lose more: the heater gets " + f(worn, 0) + " W instead of " + f(whole, 0) + " W");
        l.setDamage(find(l, 4, 2, "cable"), 1.0);
        for (int i = 0; i < 5; i++) power.tick(dt);
        check(std::abs(heaterWatts()) < 1.0 || heaterWatts() < 0.0, "a broken cable breaks the circuit");
    }
    {
        station st(&tm);
        st.appendNewIsoLevel(6, 6, 64, "floor");
        isometricLevel& l = *st.getIsoLevel(0);
        thermalNetwork heat(st, nullptr);
        heat.update();
        const double whole = heat.temperatureAt(0, { 3, 3 });
        l.setDamage(find(l, 3, 3, "floor"), 1.0);
        heat.update();
        check(!std::isnan(whole) && std::isnan(heat.temperatureAt(0, { 3, 3 })), "a broken floor is a hole: no air on its tile");
        // a wall on the edge of the deck: damaged, more heat through it to space
        put(l, 1, 2, "wallUL");
        heat.update();
        const int node = heat.network().nodeAt(0, { 1, 2 });
        const double tight = heat.spaceConductance(node);
        l.setDamage(find(l, 1, 2, "wallUL"), 0.8);
        heat.update();
        const double leaky = heat.spaceConductance(node);
        check(leaky > tight * 2.0, "a damaged wall leaks more to space (" + f(tight) + " W/K, then " + f(leaky) + " W/K)");
        l.setDamage(find(l, 1, 2, "wallUL"), 1.0);
        heat.update();
        check(heat.spaceConductance(node) >= thermalTuning::openToSpace, "a broken one is no wall (" + f(heat.spaceConductance(node)) + " W/K)");
        l.setDamage(find(l, 2, 4, "floor"), 0.5);
        const int cracked = heat.network().nodeAt(0, { 2, 4 }), sound = heat.network().nodeAt(0, { 4, 4 });
        heat.update();
        check(heat.spaceConductance(heat.network().nodeAt(0, { 2, 4 })) > heat.spaceConductance(heat.network().nodeAt(0, { 4, 4 })) + 4.0,
            "a cracked floor leaks to space");
        (void)cracked; (void)sound;
    }
    {
        station st(&tm);
        st.appendNewIsoLevel(9, 7, 64, "floor");
        isometricLevel& l = *st.getIsoLevel(0);
        put(l, 3, 3, "smelter");
        put(l, 4, 2, "cable"); put(l, 5, 2, "cable"); put(l, 5, 2, "generator");
        tileObject* furnace = &find(l, 3, 3, "smelter")->machine();
        l.setDamage(furnace, 1.0);
        electricalNetwork power(st);
        processingSystem machines(st, &power, nullptr, nullptr);
        power.tick(dt); machines.tick(dt);
        const processorState* state = machines.stateOf(*furnace);
        check(state && state->status == machineStatus::broken, "a broken machine says so (" + (state ? processingSystem::describe(*state) : std::string("none")) + ")");
    }

    // ---- the content field ----
    {
        const tileTypeInfo* floor = findTileType("floor");
        check(floor && floor->repairCost.size() == 1 && floor->repairCost[0].first == "iron" && floor->repairCost[0].second == 4.0, "a floor's repair: 4 kg of iron");
        const tileTypeInfo* tank = findTileType("tank");
        check(tank && tank->repairCost.empty(), "a tank lists nothing: it repairs free");
        tileTypeInfo read;
        const auto problems = content::readItemText("[item.x]\nname = \"X\"\nart = \"tiles/crate.png\"\nrepair = { water = 3, nothing = 1 }\n", "x", "test", read);
        int errors = 0, warnings = 0;
        for (const auto& p : problems) (p.error ? errors : warnings) += p.text.find("repair") != std::string::npos ? 1 : 0;
        check(errors == 0 && warnings == 2 && read.repairCost.empty(),
            "repair takes solids only: water and an unknown material left out with a warning each, the item still loads");
        check(contentWriter::itemText(*floor).find("repair = { iron = 4 }") != std::string::npos, "written back: repair = { iron = 4 }");
    }

    // ---- the derelict start, and repairing it ----
    simulationManager sim;
    world w(tm, sim);
    vessel& home = w.add("derelictTest", false);
    decks::derelictStation(home.layout);
    isometricLevel& low = *home.layout.getIsoLevel(0);
    int floors = 0, damagedFloors = 0, holes = 0, brokenWalls = 0;
    tileObject* generator = nullptr;
    tileObject* crate = nullptr;
    for (tile& t : low.levelTiles)
        t.forEachObject([&](tileObject* _o) {
            if (!_o->type) return;
            if (_o->type->key == "floor") { floors++; damagedFloors += _o->damage() > 0.0; holes += _o->broken(); }
            if (_o->layer == tileLayer::wall && _o->broken()) brokenWalls++;
            if (_o->type->key == "generator") generator = _o;
            if (_o->type->key == "crate") crate = _o;
        });
    check(floors > 100 && damagedFloors == floors && holes >= 3 && holes < floors / 4,
        "the derelict room and annex: " + std::to_string(floors) + " floors, every one damaged, " + std::to_string(holes) + " broken through");
    check(brokenWalls >= 3, std::to_string(brokenWalls) + " walls broken (the breaches)");
    check(generator && generator->broken() && crate && std::abs(storage::amountOf(*crate, "iron") - 450.0) < 1e-6,
        "a broken generator, and a crate of 450 kg of salvaged iron");
    for (int i = 0; i < 5; i++) sim.step();
    check(sourcesOn(home.power) == 0, "no generator on the network to begin with");
    int ga = 0;
    {
        // the generator's tile
        for (int y = 1; y <= int(low.getSizeH()); y++)
            for (int x = 1; x <= int(low.getSizeW()); x++)
                if (find(low, x, y, "generator")) ga = low.coords2TileIndex(x, y);
    }
    const sf::Vector2i genTile(ga % int(low.getSizeW()) + 1, ga / int(low.getSizeW()) + 1);
    check(home.repairs.mark(0, genTile) >= 1 && home.repairs.marked(generator), "marked for repair (with what else is damaged on its tile)");
    for (int i = 0; i < 60; i++) sim.step();   // 6 s
    check(generator->damage() > 0.35 && generator->damage() < 0.45 && std::abs(storage::amountOf(*crate, "iron") - (450.0 - 60.0 * 0.6) + 0.0) < 3.0,
        "6 s in: 60% mended (damage " + f(generator->damage()) + "), its iron taken as it goes (" + f(storage::amountOf(*crate, "iron"), 1) + " kg left)");
    for (int i = 0; i < 60; i++) sim.step();
    check(generator->damage() == 0.0 && !home.repairs.marked(generator), "mended in 10 s, and off the list");
    check(sourcesOn(home.power) == 1, "the generator back on the network");
    // short of iron: it waits
    tileObject* wall = nullptr;
    low.levelTiles[low.coords2TileIndex(18, 20)].forEachObject([&](tileObject* _o) { if (_o->layer == tileLayer::wall && !wall) wall = _o; });
    storage::empty(*crate);
    home.repairs.mark(0, { 18, 20 });
    sim.step();
    bool waiting = false;
    for (const repairJob& j : home.repairs.jobs()) waiting = waiting || j.waitingFor == "iron";
    const double wallBefore = wall ? wall->damage() : -1.0;
    for (int i = 0; i < 20; i++) sim.step();
    check(waiting && wall && wall->damage() == wallBefore, "with no iron in storage it waits, mending nothing");
    storage::put(*crate, *findMaterial("iron"), 50.0);
    for (int i = 0; i < 20; i++) sim.step();
    check(wall && wall->damage() < wallBefore, "iron back in the crate: it goes on");
    home.repairs.cancel(0, { 18, 20 });
    check(home.repairs.jobs().empty() || !home.repairs.marked(wall), "called off");

    // ---- saved and loaded, damaged ----
    fs::current_path(cases);
    gameManager files;
    tileObject* aFloor = find(low, 20, 22, "floor");
    const double floorDamage = aFloor ? aFloor->damage() : -1.0;
    worldFiles::save(w, files);
    const bool loaded = worldFiles::load(w, files, tm);
    isometricLevel& again = *w.home().layout.getIsoLevel(0);
    tileObject* floorAgain = find(again, 20, 22, "floor");
    check(loaded && floorAgain && std::abs(floorAgain->damage() - floorDamage) < 1e-3, "saved and loaded: a floor keeps its damage (" + f(floorDamage) + ")");

    std::cout << (failures == 0 ? "ALL PASSED" : "SOME FAILED") << ", failures=" << failures << std::endl;
    return failures == 0 ? 0 : 1;
}
