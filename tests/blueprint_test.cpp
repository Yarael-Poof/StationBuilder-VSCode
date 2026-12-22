// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// blueprints: copy, turn, check, paste, files; and the game's example production chains (blueprint_test --make writes
// them into StationBuilder/blueprints/examples, built here as a player would build them)
#include <iostream>
#include <fstream>
#include <filesystem>
#include <cmath>
#include <cstring>
#include "gameManager.h"
#include "tileCatalogue.h"
#include "content.h"
#include "blueprint.h"
#include "logistics.h"
#include "electricalNetwork.h"
#include "fluidNetwork.h"
#include "thermalNetwork.h"
#include "processing.h"
#include "old_smelter.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}
static std::string f(double _x, int _d = 1) { char t[48]; snprintf(t, sizeof(t), "%.*f", _d, _x); return t; }
namespace fs = std::filesystem;
static const std::string game = SB_GAME_DIR;
static const std::string cases = SB_WORK_DIR "/blueprint_cases";
static textureManager tm;
//a blueprint's things, without its name and description
static std::string body(blueprint _b) { _b.name.clear(); _b.description.clear(); return blueprints::toText(_b); }
const double dt = 0.1;

static bool put(isometricLevel& _l, int _x, int _y, const char* _key, const std::string& _settings = "")
{
    const bool ok = _l.addObjectToTile(sf::Vector2f(float(_x), float(_y)), _key, _settings);
    if (!ok) std::cout << "  (refused " << _key << " at " << _x << "," << _y << ")\n";
    return ok;
}
static void floors(isometricLevel& _l, int _x0, int _y0, int _x1, int _y1)
{
    for (int y = _y0; y <= _y1; y++) for (int x = _x0; x <= _x1; x++) put(_l, x, y, "floor");
}
static tileObject* find(isometricLevel& _l, int _x, int _y, const std::string& _key)
{
    for (tileObject* o : _l.levelTiles[_l.coords2TileIndex(_x, _y)].allObjects()) if (o->tileTextureKey == _key) return &o->machine();
    return nullptr;
}
//every tileObject of a key on a level (machines once)
static std::vector<tileObject*> all(isometricLevel& _l, const std::string& _key)
{
    std::vector<tileObject*> found;
    for (tile& t : _l.levelTiles)
        for (tileObject* o : t.allObjects())
            if (o->tileTextureKey == _key && !o->isPart()) found.push_back(o);
    return found;
}
//the simulations, ticked together as the game does
struct sim
{
    electricalNetwork power;
    fluidNetwork liquid;
    thermalNetwork heat;
    logisticsNetwork items;
    processingSystem machines;
    explicit sim(station& _st) : power(_st), liquid(_st, &power), heat(_st, &power), items(_st), machines(_st, &power, &liquid, &heat)
    {
        heat.addHeatSource(&liquid);
        heat.addHeatSource(&machines);
        power.setTemperatureSource(&heat);
        liquid.setTemperatureSource(&heat);
    }
    void run(double _seconds) { for (int i = 0; i < int(std::round(_seconds / dt)); i++) { power.tick(dt); liquid.tick(dt); heat.tick(dt); items.tick(dt); machines.tick(dt); } }
};

//the example production chains, built on a level as a player would
static blueprint ironLine(station& _st)
{
    isometricLevel& l = *_st.getIsoLevel(0);
    floors(l, 1, 2, 11, 5);
    put(l, 1, 2, "cable"); put(l, 1, 3, "cable"); put(l, 1, 3, "generator");
    put(l, 2, 2, "miningIntake");                       // 2,2 - 3,3: power in at 2,2 UL, ore out at 3,3 LR
    put(l, 4, 3, "tube"); put(l, 5, 3, "tube");
    put(l, 6, 3, "smelter");                            // 6,3 - 7,4: ore in at 6,3 UL, power at 7,3 UR, out at 7,4 LR
    put(l, 7, 2, "cable"); put(l, 8, 2, "cable"); put(l, 8, 2, "generator");
    put(l, 8, 4, "tube"); put(l, 9, 4, "tube"); put(l, 10, 4, "tube");
    put(l, 11, 4, "crate", "accept=iron"); put(l, 10, 5, "crate", "accept=slag");
    blueprint b = blueprints::copy(l, sf::Vector2i(1, 1), sf::Vector2i(12, 6));
    b.name = "Iron smelting line";
    b.description = "A mining intake brings in iron ore; a tube takes it to a smelter, and the iron and slag it makes go down "
        "another tube to two crates, one taking only iron and one only slag. Each machine has its own generator.";
    return b;
}
static blueprint iceToWater(station& _st)
{
    isometricLevel& l = *_st.getIsoLevel(0);
    floors(l, 1, 1, 8, 3);
    put(l, 1, 1, "cable"); put(l, 1, 2, "cable"); put(l, 1, 2, "generator");
    put(l, 2, 1, "miningIntake", "rc=1");               // mining ice: 2,1 - 3,2, ice out at 3,2 LR
    put(l, 4, 2, "tube");
    put(l, 5, 2, "recycler", "rc=1");                   // melting ice: 5,2 - 6,2, ice in at 5,2 UL, power 5,2 LL, water out 6,2 LR
    put(l, 5, 3, "cable"); put(l, 5, 3, "generator");
    put(l, 7, 2, "pipe"); put(l, 8, 2, "tank", "@empty");
    blueprint b = blueprints::copy(l, sf::Vector2i(1, 1), sf::Vector2i(9, 4));
    for (blueprintObject& o : b.objects) if (o.key == "tank") o.settings = "@empty";   // it starts empty, to fill with water
    b.name = "Ice to water";
    b.description = "A mining intake brings in ice, a recycler melts it, and the water goes along a pipe into a tank that starts empty.";
    return b;
}
static blueprint wasteRecycling(station& _st)
{
    isometricLevel& l = *_st.getIsoLevel(0);
    floors(l, 1, 1, 6, 3);
    put(l, 1, 2, "crate");                              // waste goes in here (a tube, or its panel's buttons)
    put(l, 2, 2, "tube");
    put(l, 3, 2, "recycler");                           // 3,2 - 4,2: waste in at 3,2 UL, power 3,2 LL, slag out 4,2 UR, water out 4,2 LR
    put(l, 3, 3, "cable"); put(l, 3, 3, "generator");
    put(l, 4, 1, "tube"); put(l, 5, 1, "crate", "accept=slag");
    put(l, 5, 2, "pipe"); put(l, 6, 2, "tank", "@empty");
    blueprint b = blueprints::copy(l, sf::Vector2i(1, 1), sf::Vector2i(7, 4));
    for (blueprintObject& o : b.objects) if (o.key == "tank") o.settings = "@empty";
    b.name = "Waste recycling";
    b.description = "Waste put in the crate on the left goes by tube to a recycler; its slag goes to a crate and its water to a tank.";
    return b;
}
static blueprint poweredRoom(station& _st)
{
    isometricLevel& l = *_st.getIsoLevel(0);
    floors(l, 1, 1, 5, 4);
    for (int x = 1; x <= 5; x++) { put(l, x, 1, "wallUR"); put(l, x, 4, "wallLL"); }
    for (int y = 1; y <= 4; y++) { put(l, 1, y, "wallUL"); put(l, 5, y, "wallLR"); }
    for (int x = 1; x <= 5; x++) put(l, x, 2, "cable");
    put(l, 4, 3, "cable");
    put(l, 1, 2, "generator"); put(l, 3, 2, "light"); put(l, 5, 2, "light"); put(l, 4, 3, "heater");
    blueprint b = blueprints::copy(l, sf::Vector2i(1, 1), sf::Vector2i(5, 4));
    b.name = "Powered room";
    b.description = "A walled room with a generator, a cable along it, two lights and a heater with a thermostat. A start for anything that needs power and warmth.";
    return b;
}

int main(int argc, char** argv)
{
    check(oldSmelter::load(cases + "_old_smelter"), "the game's content loads with the old smelter (the iron line is made for it)");
    for (const char* key : { "empty", "floor", "wallUL", "wallUR", "wallLL", "wallLR", "cable", "generator", "light", "heater", "tube", "crate", "pipe", "tank",
        "miningIntake", "smelter", "recycler" })
        tm.addTexture(key, "no_such_file.png");
    const bool make = argc > 1 && std::strcmp(argv[1], "--make") == 0;
    typedef blueprint (*maker)(station&);
    const std::vector<std::pair<std::string, maker>> examples = {
        { "iron_smelting_line.toml", ironLine }, { "ice_to_water.toml", iceToWater }, { "waste_recycling.toml", wasteRecycling }, { "powered_room.toml", poweredRoom } };
    if (make)
    {
        for (const auto& [file, build] : examples)
        {
            station st(&tm); st.appendNewIsoLevel(16, 10, 64);
            blueprint b = build(st);
            std::string error;
            const bool ok = blueprints::save(b, game + "/blueprints/examples/" + file, error);
            std::cout << (ok ? "wrote " : "FAIL ") << file << ": " << b.objects.size() << " things, " << b.size.x << " x " << b.size.y << " " << error << "\n";
        }
        return 0;
    }

    // ---- copying: trimmed to what is there; machines all or nothing ----
    {
        station st(&tm); st.appendNewIsoLevel(16, 10, 64);
        isometricLevel& l = *st.getIsoLevel(0);
        const blueprint line = ironLine(st);
        check(line.size == sf::Vector2i(11, 4) && line.objects.size() == 44 + 15, "the iron line: 11 x 4 tiles, 44 floors and 15 more things (" +
            std::to_string(line.objects.size()) + ", " + std::to_string(line.size.x) + " x " + std::to_string(line.size.y) + ")");
        int at = 0;
        for (const blueprintObject& o : line.objects) { if (o.key != "floor") break; at++; }
        check(at == 44, "floors first");
        const auto smelter = std::find_if(line.objects.begin(), line.objects.end(), [](const blueprintObject& _o) { return _o.key == "smelter"; });
        check(smelter != line.objects.end() && smelter->at == sf::Vector2i(5, 1), "the smelter at its upper tile, 5,1 from the copy's corner");
        const auto ironCrate = std::find_if(line.objects.begin(), line.objects.end(), [](const blueprintObject& _o) { return _o.key == "crate" && _o.settings == "accept=iron"; });
        check(ironCrate != line.objects.end(), "a crate's filter is copied");
        int leftOut = 0;
        const blueprint part = blueprints::copy(l, sf::Vector2i(6, 3), sf::Vector2i(6, 4), &leftOut);
        check(leftOut == 1 && part.objects.size() == 2 && part.size == sf::Vector2i(1, 2), "half the smelter selected: it is left out, just the 2 floors (" +
            std::to_string(part.objects.size()) + " things)");
        storage::put(*find(l, 11, 4, "crate"), *findMaterial("iron"), 50);
        const blueprint again = blueprints::copy(l, sf::Vector2i(1, 1), sf::Vector2i(12, 6));
        check(body(again) == body(line), "what a crate holds isn't copied");
    }

    // ---- files ----
    {
        station st(&tm); st.appendNewIsoLevel(16, 10, 64);
        const blueprint line = ironLine(st);
        blueprint read;
        std::string error;
        check(blueprints::fromText(blueprints::toText(line), read, error) && blueprints::toText(read) == blueprints::toText(line) && read.name == line.name &&
            read.description == line.description && read.size == line.size, "written and read back the same " + error);
        check(!blueprints::fromText("name = \"x\"\n", read, error) && error.find("objects") != std::string::npos, "no objects: " + error);
        check(!blueprints::fromText("objects = [ { key = \"floor\" } ]\n", read, error) && error.find("at = [x, y]") != std::string::npos, "an object with no tile: " + error);
        check(blueprints::fileName("Iron line 2!") == "iron_line_2.toml" && blueprints::fileName("  ") == "blueprint.toml", "file names: " + blueprints::fileName("Iron line 2!"));
        fs::remove_all(cases);
        blueprint saved = line;
        check(blueprints::save(saved, cases + "/mine/iron.toml", error) && saved.file == cases + "/mine/iron.toml", "saved, into a new folder");
        std::ofstream(cases + "/broken.toml") << "objects = [";
        std::vector<std::string> problems;
        const std::vector<blueprint> found = blueprints::loadAll(cases, problems);
        check(found.size() == 1 && found[0].name == "Iron smelting line" && problems.size() == 1 && problems[0].find("broken.toml") != std::string::npos,
            "the folder read: one blueprint, one problem (" + (problems.empty() ? std::string() : problems[0]) + ")");
    }

    // ---- placing: on bare tiles (its floors first), again (all there already), over something in the way ----
    {
        station source(&tm); source.appendNewIsoLevel(16, 10, 64);
        const blueprint line = ironLine(source);
        station st(&tm); st.appendNewIsoLevel(20, 14, 64);
        isometricLevel& l = *st.getIsoLevel(0);
        const std::vector<blueprints::objectCheck> before = blueprints::check(l, line, sf::Vector2i(3, 3));
        check(std::all_of(before.begin(), before.end(), [](const blueprints::objectCheck& _c) { return _c.fits && !_c.already; }), "on bare tiles, everything fits (its floors come first)");
        const blueprints::pasteResult first = blueprints::paste(l, line, sf::Vector2i(3, 3));
        check(first.placed == int(line.objects.size()) && first.refused == 0 && first.already == 0, "placed all " + std::to_string(first.placed));
        check(body(blueprints::copy(l, sf::Vector2i(1, 1), sf::Vector2i(20, 14))) == body(line), "copied back: the same blueprint");
        const blueprints::pasteResult second = blueprints::paste(l, line, sf::Vector2i(3, 3));
        check(second.placed == 0 && second.already == int(line.objects.size()) && second.refused == 0, "placed again on itself: all there already");
        // over a cable in the way of a tube, and off the edge of the level
        put(l, 15, 9, "floor"); put(l, 15, 9, "cable");
        const blueprint tubeLine = blueprints::copy(*source.getIsoLevel(0), sf::Vector2i(8, 4), sf::Vector2i(10, 4));
        const std::vector<blueprints::objectCheck> blocked = blueprints::check(l, tubeLine, sf::Vector2i(14, 9));
        int fits = 0;
        for (const blueprints::objectCheck& c : blocked) fits += c.fits;
        check(fits == int(blocked.size()), "three tubes over a cable: all fit (a tube and a cable can share a tile): " + std::to_string(fits) + " of " +
            std::to_string(blocked.size()));
        put(l, 16, 9, "floor"); put(l, 16, 9, "tube", "c=6");   // a tube of another shape in the way
        const std::vector<blueprints::objectCheck> inTheWay = blueprints::check(l, tubeLine, sf::Vector2i(14, 9));
        check(!inTheWay.back().fits && !inTheWay.back().already, "a different tube in the way: that one won't fit");
        const blueprints::pasteResult third = blueprints::paste(l, tubeLine, sf::Vector2i(14, 9));
        check(third.placed == 3 && third.already == 2 && third.refused == 1 && third.firstRefused.find("at 16,9") != std::string::npos,
            "placed 3 (a floor, two tubes), 2 floors there already, 1 refused: " + third.firstRefused);
        const blueprints::pasteResult offEdge = blueprints::paste(l, line, sf::Vector2i(15, 12));
        check(offEdge.refused > 0 && offEdge.placed > 0, "hanging off the level: what is on it goes, the rest is refused (" + std::to_string(offEdge.placed) + " placed, " +
            std::to_string(offEdge.refused) + " refused)");
    }

    // ---- turning: four turns are no turn; a turned line still works ----
    {
        station source(&tm); source.appendNewIsoLevel(16, 10, 64);
        const blueprint line = ironLine(source);
        const blueprint once = line.turned();
        check(once.size == sf::Vector2i(4, 11), "turned once: 4 x 11");
        const auto smelter = std::find_if(once.objects.begin(), once.objects.end(), [](const blueprintObject& _o) { return _o.key == "smelter"; });
        check(smelter->settings == "r=1" && smelter->at == sf::Vector2i(1, 5), "the smelter turned (r=1), upper tile 1,5: " + smelter->settings + " at " +
            std::to_string(smelter->at.x) + "," + std::to_string(smelter->at.y));
        station a(&tm); a.appendNewIsoLevel(20, 20, 64);
        station b(&tm); b.appendNewIsoLevel(20, 20, 64);
        blueprints::paste(*a.getIsoLevel(0), line, sf::Vector2i(2, 2));
        blueprints::paste(*b.getIsoLevel(0), line.turned().turned().turned().turned(), sf::Vector2i(2, 2));
        check(blueprints::toText(blueprints::copy(*a.getIsoLevel(0), sf::Vector2i(1, 1), sf::Vector2i(20, 20))) ==
            blueprints::toText(blueprints::copy(*b.getIsoLevel(0), sf::Vector2i(1, 1), sf::Vector2i(20, 20))), "four turns: the same as none");
        // walls turn onto their new edges
        station rs(&tm); rs.appendNewIsoLevel(10, 10, 64);
        const blueprint room = poweredRoom(rs).turned();
        int ur = 0;
        for (const blueprintObject& o : room.objects) ur += o.key == "wallUR";
        check(ur == 4 && room.size == sf::Vector2i(4, 5), "the room turned: its 4 upper left walls now on the upper right edges (" + std::to_string(ur) + " wallUR)");
        station turned(&tm); turned.appendNewIsoLevel(20, 20, 64);
        const blueprints::pasteResult placed = blueprints::paste(*turned.getIsoLevel(0), once, sf::Vector2i(3, 3));
        check(placed.refused == 0, "the turned line placed whole");
        sim s(turned);
        s.run(60.0);
        isometricLevel& tl = *turned.getIsoLevel(0);
        double iron = 0, slag = 0, wrong = 0;
        for (tileObject* crate : all(tl, "crate"))
        {
            iron += storage::amountOf(*crate, "iron");
            slag += storage::amountOf(*crate, "slag");
            if (crate->accepts() == "iron") wrong += storage::amountOf(*crate, "slag");
        }
        check(iron >= 18.0 && slag >= 12.0 && wrong == 0.0, "turned, it still works: after 60 s " + f(iron) + " kg iron and " + f(slag) + " kg slag in their crates");
    }

    // ---- the game's examples: each places whole on bare tiles, and works ----
    {
        std::vector<std::string> problems;
        const std::vector<blueprint> found = blueprints::loadAll(game + "/blueprints", problems);
        int examples = 0;
        for (const blueprint& b : found) examples += b.example;
        check(examples == 4 && problems.empty(), std::to_string(examples) + " examples in blueprints/examples, no problems");
        for (const blueprint& b : found)
        {
            if (!b.example) continue;
            station st(&tm); st.appendNewIsoLevel(20, 14, 64);
            isometricLevel& l = *st.getIsoLevel(0);
            const blueprints::pasteResult r = blueprints::paste(l, b, sf::Vector2i(2, 2));
            check(r.refused == 0 && r.placed == int(b.objects.size()), b.name + ": placed whole on bare tiles (" + std::to_string(r.placed) + " things)");
            sim s(st);
            if (b.name == "Waste recycling")
                for (tileObject* crate : all(l, "crate")) if (crate->accepts().empty()) storage::put(*crate, *findMaterial("waste"), 60);
            s.run(60.0);
            if (b.name == "Iron smelting line")
            {
                double iron = 0, slag = 0;
                for (tileObject* crate : all(l, "crate")) { iron += storage::amountOf(*crate, "iron"); slag += storage::amountOf(*crate, "slag"); }
                check(iron >= 18.0 && slag >= 12.0, b.name + ": 60 s makes " + f(iron) + " kg iron, " + f(slag) + " kg slag");
                for (const processorState& m : s.machines.machines())
                    check(m.status != machineStatus::tooHot && m.status != machineStatus::noPower, b.name + ": " + m.machine->type->name + " " + processingSystem::describe(m));
            }
            else if (b.name == "Ice to water")
            {
                const double water = all(l, "tank").front()->amountOf("water");
                check(water >= 60.0, b.name + ": 60 s fills the tank with " + f(water) + " L of water");
            }
            else if (b.name == "Waste recycling")
            {
                double slag = 0;
                for (tileObject* crate : all(l, "crate")) slag += storage::amountOf(*crate, "slag");
                const double water = all(l, "tank").front()->amountOf("water");
                check(slag >= 12.0 && water >= 18.0, b.name + ": 60 kg of waste makes " + f(slag) + " kg slag and " + f(water) + " L water");
            }
            else if (b.name == "Powered room")
            {
                int lit = 0;
                for (const electricalDevice& d : s.power.devices()) lit += !d.isSource && d.type->key == "light" && d.power.real() > 50.0;
                check(lit == 2, b.name + ": both lights lit");
            }
        }
    }

    std::cout << (failures == 0 ? "all passed" : std::to_string(failures) + " failed") << "\n";
    return failures == 0 ? 0 : 1;
}
