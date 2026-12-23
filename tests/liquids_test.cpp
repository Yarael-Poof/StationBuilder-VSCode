// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
#include <iostream>
#include <fstream>
#include <filesystem>
#include <cstdio>
#include <cmath>
#include "gameManager.h"
#include "tileCatalogue.h"
#include "content.h"
#include "fluidNetwork.h"
#include "fixed_sizes.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}
static std::string f(double _x, int _d = 3) { char t[48]; snprintf(t, sizeof(t), "%.*f", _d, _x); return t; }
namespace fs = std::filesystem;
static const std::string game = SB_GAME_DIR;
static const std::string cases = SB_WORK_DIR "/liquid_cases";
static textureManager tm;
const double dt = 0.1;

static void put(station& _st, int _x, int _y, const char* _key) { _st.getIsoLevel(0)->addObjectToTile(sf::Vector2f(float(_x), float(_y)), _key); }
static tileObject* objectOn(station& _st, int _x, int _y, const std::string& _key)
{
    isometricLevel* l = _st.getIsoLevel(0);
    for (tileObject* o : l->levelTiles[l->coords2TileIndex(_x, _y)].allObjects()) if (o->tileTextureKey == _key) return o;
    return nullptr;
}
// the ring from the fluid test: 10 tiles round a 4x3 block, a pump on (2,1) pushing to (3,1), a tank on (1,2)
static const sf::Vector2i ring[10] = { {1,1},{2,1},{3,1},{4,1},{4,2},{4,3},{3,3},{2,3},{1,3},{1,2} };
static void buildRing(station& _st, const char* _tank, const char* _at42 = "pipe")
{
    _st.appendNewIsoLevel(6, 5, 64, "floor");
    for (const sf::Vector2i& t : ring)
    {
        if (t == sf::Vector2i(2, 1)) put(_st, 2, 1, "pumpLR");
        else if (t == sf::Vector2i(1, 2)) put(_st, 1, 2, _tank);
        else if (t == sf::Vector2i(4, 2)) put(_st, 4, 2, _at42);
        else put(_st, t.x, t.y, "pipe");
    }
}
static double heatIn(const fluidNetwork& _fl)
{
    double sum = 0.0;   // sum of litres x temperature, for comparing heat between networks of the same size
    for (int n = 0; n < int(_fl.network().nodes().size()); n++) sum += _fl.liquidOnNode(n) * _fl.liquidTemperature(n);
    return sum;
}
static std::string readFile(const std::string& _path)
{
    std::ifstream in(_path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

int main()
{
    if (!fixedSizes::load(SB_WORK_DIR "/liquids_sizes")) return 1;   // (its sums are for containers, tanks and tubes of these sizes)
    for (const char* key : { "empty", "floor", "pipe", "pumpUL", "pumpUR", "pumpLL", "pumpLR", "tank", "coolantTank", "exchanger", "cable", "light" })
        tm.addTexture(key, "no_such_file.png");

    // ---- the liquids ----
    const materialInfo* water = findMaterial("water");
    const materialInfo* coolant = findMaterial("coolant");
    check(water && coolant && water->state == materialInfo::phase::liquid && coolant->state == materialInfo::phase::liquid, "water and coolant are liquids");
    if (!water || !coolant) return 1;
    check(std::abs(water->heatPerLitre() - 4180.0) < 1e-9 && std::abs(coolant->heatPerLitre() - 3531.0) < 1e-9, "heat per litre: water 4180, coolant 3531 J/K");
    check(findTileType("tank")->fluid.liquid == "water" && findTileType("coolantTank")->fluid.liquid == "coolant", "tank: water; coolant tank: coolant");

    // ---- what a tank holds, on the tank ----
    {
        tileObject t(&tm, "tank");
        check(t.holdsContents() && t.contents().size() == 1 && t.contents()[0].material == "water" && t.amountOf("water") == 1000.0, "a new tank: full of water (1000 L)");
        check(t.settingsText().empty(), "full of its own liquid: nothing to save");
        t.setContents("coolant", 500);
        check(t.settingsText() == "@coolant=500", "500 L of coolant saves as '@coolant=500' (got '" + t.settingsText() + "')");
        t.clearContents();
        check(t.settingsText() == "@empty", "empty saves as '@empty'");
        tileObject u(&tm, "tank");
        check(u.applySettingsText("@coolant=250") && u.amountOf("coolant") == 250 && u.amountOf("water") == 0 && u.contents().size() == 1, "'@coolant=250' reads back");
        check(u.applySettingsText("@empty") && u.contents().empty(), "'@empty' reads back");
        check(u.applySettingsText("@coolant=5000") && u.amountOf("coolant") == 1000, "more than it holds: up to its 1000 L");
        tileObject v(&tm, "tank");
        check(!v.applySettingsText("@lava=5") && v.contents().empty(), "a liquid that doesn't exist: reported, the tank comes back empty");
        tileObject w(&tm, "tank");
        check(!w.applySettingsText("@floor=5") && w.contents().empty(), "something that isn't a liquid: the same");
        tileObject p(&tm, "pipe");
        check(!p.holdsContents() && !p.applySettingsText("@water=5") && p.contents().empty() && p.settingsText().empty(), "a pipe holds nothing of its own");
        tileObject c(&tm, "coolantTank");
        check(c.amountOf("coolant") == 1000 && c.settingsText().empty(), "a coolant tank starts full of coolant");
        tileObject g(&tm, "pumpLR");
        check(g.applySettingsText("s=50") && g.settingsText() == "s=50;r=2", "settings still work; an old pumpLR loads as the pump turned twice: '" + g.settingsText() + "'");
    }

    // ---- saved with the station ----
    {
        gameManager gm;
        station st(&tm); st.appendNewIsoLevel(4, 2, 64, "floor");
        put(st, 1, 1, "tank"); put(st, 2, 1, "coolantTank"); put(st, 3, 1, "tank");
        objectOn(st, 1, 1, "tank")->clearContents();
        objectOn(st, 2, 1, "coolantTank")->setContents("coolant", 400);
        gm.saveStationToDisc(&st, "testLiquidsStation");
        const std::string file = readFile("testLiquidsStation/0.level");
        check(file.find("tank{@empty}") != std::string::npos && file.find("coolantTank{@coolant=400}") != std::string::npos && file.find("floor,tank ") != std::string::npos,
            "the save holds tank{@empty}, coolantTank{@coolant=400}, and a full tank as just 'tank'");
        station loaded(&tm);
        check(gm.loadStationFromDisc(&loaded, "testLiquidsStation", &tm), "reload");
        check(objectOn(loaded, 1, 1, "tank")->contents().empty() && objectOn(loaded, 2, 1, "coolantTank")->amountOf("coolant") == 400 &&
            objectOn(loaded, 3, 1, "tank")->amountOf("water") == 1000, "what each tank held comes back");
    }

    // ---- one liquid per network ----
    {
        station st(&tm); buildRing(st, "tank");
        fluidNetwork fl(st, nullptr);
        for (int i = 0; i < 20; i++) fl.tick(dt);
        check(fl.islandState(0) == fluidState::filled && fl.islandLiquidType(0) == water && fl.pumps()[0].flow > 0.1, "a ring with a water tank: water, full, pumping");

        // a coolant tank joins it on (4,2): mixed
        put(st, 4, 2, "coolantTank");
        for (int i = 0; i < 10; i++) fl.tick(dt);
        const std::vector<const materialInfo*> both = fl.islandLiquidTypes(0);
        check(fl.islandState(0) == fluidState::mixed && both.size() == 2 && !fl.islandLiquidType(0), "a coolant tank joined on: mixed (water and coolant)");
        double still = 0.0;
        for (int e = 0; e < int(fl.network().edges().size()); e++) still += std::abs(fl.flow(e));
        check(still == 0.0 && fl.pumps()[0].flow == 0.0, "nothing flows in a mixed network, the pump included");
        const double waterBefore = objectOn(st, 1, 2, "tank")->amountOf("water"), coolantBefore = objectOn(st, 4, 2, "coolantTank")->amountOf("coolant");
        for (int i = 0; i < 50; i++) fl.tick(dt);
        check(objectOn(st, 4, 2, "coolantTank")->amountOf("coolant") == coolantBefore && objectOn(st, 1, 2, "tank")->amountOf("water") == waterBefore,
            "...and neither tank's liquid moves (water " + f(waterBefore, 3) + " L, coolant " + f(coolantBefore, 3) + " L)");

        // drain the coolant tank (as its panel does): water again, and it fills with water
        objectOn(st, 4, 2, "coolantTank")->clearContents();
        st.getIsoLevel(0)->markChanged();
        for (int i = 0; i < 600; i++) fl.tick(dt);
        tileObject* drained = objectOn(st, 4, 2, "coolantTank");
        check(fl.islandState(0) == fluidState::filled && fl.islandLiquidType(0) == water, "the coolant tank drained: water, flowing again");
        check(drained->amountOf("water") > 1.0 && drained->amountOf("coolant") == 0.0,
            "the empty coolant tank takes the network's water (" + f(drained->amountOf("water"), 1) + " L after a minute)");
        double total = 0.0;
        for (const fluidTank& t : fl.tanks()) total += t.contents;
        check(std::abs(total - (1000.0 - fl.islandNeeds(0) + fl.islandNeeds(0))) < 1e-6 * 1000.0, "no water made or lost: " + f(total, 3) + " L in the tanks");

        // a separate coolant network beside it is fine
        put(st, 6, 2, "coolantTank");
        fl.tick(dt);
        const int coolantNode = fl.network().nodeAt(0, sf::Vector2i(6, 2));
        check(fl.network().islands().size() == 2 && fl.islandLiquidType(fl.network().nodes()[coolantNode].island) == coolant && fl.islandLiquidType(fl.network().nodes()[fl.network().nodeAt(0, sf::Vector2i(1, 1))].island) == water,
            "a coolant tank not joined to the ring: two networks, water and coolant");
        // joined by a pipe at (5,2), between (4,2) and (6,2): mixed again; taken away: fine again
        put(st, 5, 2, "pipe");
        fl.tick(dt);
        check(fl.network().islands().size() == 1 && fl.islandState(0) == fluidState::mixed, "a pipe joins them: mixed");
        st.getIsoLevel(0)->removeTopObjectFromTile(sf::Vector2f(5, 2));
        fl.tick(dt);
        check(fl.network().islands().size() == 2 && fl.islandState(fl.network().nodes()[fl.network().nodeAt(0, sf::Vector2i(1, 1))].island) == fluidState::filled,
            "the pipe removed: separate, and flowing again");
    }

    // ---- what the tanks hold survives the network being rebuilt ----
    {
        station st(&tm); buildRing(st, "tank");
        fluidNetwork fl(st, nullptr);
        fl.tick(dt);
        fl.setTankContents(0, 700);
        check(objectOn(st, 1, 2, "tank")->amountOf("water") == 700, "setTankContents writes it onto the tank");
        put(st, 6, 5, "floor");   // a change elsewhere: the same network
        fl.tick(dt);
        check(std::abs(fl.tanks()[0].contents - 700) < 1.0, "after a change that leaves the network alone: still ~700 L (" + f(fl.tanks()[0].contents, 1) + ")");
        put(st, 5, 1, "pipe");    // the network changes
        fl.tick(dt);
        check(std::abs(fl.tanks()[0].contents - 700) < 2.0 && fl.tanks()[0].liquid == water, "after the network is rebuilt: still ~700 L of water (" + f(fl.tanks()[0].contents, 1) + ")");
    }

    // ---- heat per litre from the liquid ----
    {
        station sw(&tm); buildRing(sw, "tank", "exchanger");
        station sc(&tm); buildRing(sc, "coolantTank", "exchanger");
        fluidNetwork fw(sw, nullptr), fc(sc, nullptr);   // no air temperatures: the exchangers see 20 C
        fw.tick(dt); fc.tick(dt);
        check(std::abs(fw.islandHeatPerLitre(0) - 4180.0) < 1e-9 && std::abs(fc.islandHeatPerLitre(0) - 3531.0) < 1e-9, "the networks: 4180 and 3531 J/K per litre");
        for (fluidNetwork* fl : { &fw, &fc })
            for (int n = 0; n < int(fl->network().nodes().size()); n++) fl->setLiquidTemperature(n, 60.0);
        const double w0 = heatIn(fw), c0 = heatIn(fc);
        fw.tick(dt); fc.tick(dt);
        const double ratio = (c0 - heatIn(fc)) / (w0 - heatIn(fw));
        check(std::abs(ratio - 4180.0 / 3531.0) < 0.01 * (4180.0 / 3531.0),
            "the same heat taken out cools the coolant " + f(ratio, 4) + "x as much as the water (4180/3531 = " + f(4180.0 / 3531.0, 4) + ")");
    }

    // ---- the content files: a tank's liquid is checked ----
    {
        fs::remove_all(cases);
        fs::create_directories(cases + "/bad");
        fs::copy(game + "/content", cases + "/bad", fs::copy_options::recursive);
        std::ofstream(cases + "/bad/mine.toml") <<
            "[item.lavaTank]\nart = \"tiles/tank.png\"\nfluid.tank = { litres = 10, conductance = 1, liquid = \"lava\" }\n\n"
            "[material.ore]\nphase = \"solid\"\ndensity = 2000\nheat_capacity = 500\n\n"
            "[item.rockTank]\nart = \"tiles/tank.png\"\nfluid.tank = { litres = 10, conductance = 1, liquid = \"ore\" }\n";
        content::load(cases + "/bad");
        bool lava = false, ore = false;
        for (const content::message& m : content::lastReport().messages)
        {
            lava |= m.error && m.where.find("lavaTank") != std::string::npos && m.text.find("\"lava\" isn't a liquid material") != std::string::npos;
            ore |= m.error && m.where.find("rockTank") != std::string::npos && m.text.find("\"ore\" isn't a liquid material") != std::string::npos;
        }
        check(lava && ore && !findTileType("lavaTank") && !findTileType("rockTank"), "a tank of a liquid that doesn't exist, or of a solid: an error, left out");

        // F5 changes the coolant's heat capacity: a placed coolant network follows at once
        fs::create_directories(cases + "/hot");
        fs::copy(game + "/content", cases + "/hot", fs::copy_options::recursive);
        std::string materials = readFile(cases + "/hot/materials.toml");
        materials.replace(materials.find("heat_capacity = 3300"), 20, "heat_capacity = 2000");
        std::ofstream(cases + "/hot/materials.toml", std::ios::binary) << materials;
        fixedSizes::load(SB_WORK_DIR "/liquids_sizes");
        station st(&tm); buildRing(st, "coolantTank");
        fluidNetwork fl(st, nullptr);
        fl.tick(dt);
        const fs::path before = fs::current_path();
        fs::current_path(game);   // the art paths are from the game folder
        textureManager arts;
        content::reload(cases + "/hot", st, arts);
        fs::current_path(before);
        fl.tick(dt);
        check(std::abs(fl.islandHeatPerLitre(0) - 2000.0 * 1070.0 / 1000.0) < 1e-9 && objectOn(st, 1, 2, "coolantTank")->amountOf("coolant") > 900,
            "F5 with coolant at 2000 J/(kg K): the network carries " + f(fl.islandHeatPerLitre(0), 0) + " J/K per litre now, its tank still full of coolant");
        fixedSizes::load(SB_WORK_DIR "/liquids_sizes");
    }

    std::cout << (failures ? "FAILURES: " : "ALL PASSED, failures=") << failures << "\n";
    return failures;
}
