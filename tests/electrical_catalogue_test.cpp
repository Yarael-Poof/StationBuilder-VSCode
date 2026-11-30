// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
#include <iostream>
#include <cmath>
#include "gameManager.h"
#include "tileCatalogue.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}
static bool near(double _a, double _b, double _tol = 1e-6) { return std::abs(_a - _b) <= _tol * std::max(1.0, std::abs(_b)); }

static std::string keysOf(const tile& _tile)
{
    std::string out;
    for (tileObject* o : _tile.allObjects())
        out += (out.empty() ? "" : ",") + o->tileTextureKey;
    return out;
}

int main()
{
    // ---- catalogue data ----
    const tileTypeInfo* cable = findTileType("cable");
    const tileTypeInfo* gen = findTileType("generator");
    const tileTypeInfo* light = findTileType("light");
    const tileTypeInfo* heater = findTileType("heater");
    check(cable && gen && light && heater, "cable, generator, light, heater are in the catalogue");
    if (!(cable && gen && light && heater)) { std::cout << "FAILURES\n"; return 1; }

    check(cable->electrical.conductor && !cable->electrical.source && !cable->electrical.load, "cable is only a conductor");
    check(near(cable->electrical.resistance, 0.01) && near(cable->electrical.inductance, 0.5e-6), "cable 0.01 ohm + 0.5 uH per tile");
    check(gen->electrical.source && !gen->electrical.conductor, "generator is a source");
    check(near(gen->electrical.emf, 230) && near(gen->electrical.frequency, 50) && near(gen->electrical.ratedPower, 5000), "generator 230 V 50 Hz 5 kVA");
    check(gen->electrical.sourceResistance > 0.0, "generator internal resistance above 0");
    check(light->electrical.load && near(light->electrical.loadResistance, 230.0 * 230.0 / 60.0), "light is a load of 230^2/60 = 881.7 ohm");
    check(heater->electrical.load && near(heater->electrical.loadResistance, 26.45), "heater is a load of 26.45 ohm (2 kW)");
    for (const char* key : { "empty", "floor", "wallUL", "wallUR", "wallLL", "wallLR" })
        check(!findTileType(key)->electrical.isElectrical(), std::string(key) + " is not electrical");
    for (const tileTypeInfo& t : tileCatalogue())
        if (t.electrical.conductor) check(t.electrical.resistance > 0.0, t.key + ": conductor resistance above 0");

    // ---- menu summaries ----
    check(electrical::summary(light->electrical) == "Load: 60 W at 230 V", "light summary: [" + electrical::summary(light->electrical) + "]");
    check(electrical::summary(heater->electrical) == "Load: 2000 W at 230 V", "heater summary: [" + electrical::summary(heater->electrical) + "]");
    check(electrical::summary(gen->electrical) == "Generator: 230 V, 50 Hz, 5.0 kVA", "generator summary: [" + electrical::summary(gen->electrical) + "]");
    check(electrical::summary(cable->electrical) == "Cable: 0.010 ohm per tile, 32 A", "cable summary: [" + electrical::summary(cable->electrical) + "]");
    check(cable->electrical.ratedCurrent == 32.0, "cable rated 32 A");
    check(electrical::summary(findTileType("floor")->electrical).empty(), "floor has no summary");
    // inductive: R 20, X 15 at 50 Hz -> |Z| 25, pf 0.8, P = 230^2 * 20 / 625 = 1692.8 W
    const electricalProperties motor = electrical::load(20.0, 15.0 / (2 * 3.14159265358979 * 50));
    check(electrical::summary(motor) == "Load: 1693 W at 230 V, pf 0.80", "inductive load summary: [" + electrical::summary(motor) + "]");

    // ---- placement and draw order ----
    textureManager tm;
    for (const char* key : { "empty", "floor", "wallUL", "wallUR", "wallLL", "wallLR", "light", "cable", "generator", "heater" })
        tm.addTexture(key, "no_such_file.png");

    {
        tile t(sf::Vector2f(0, 0), &tm, "floor");
        t.placeObject(new tileObject(&tm, "generator"));
        t.placeObject(new tileObject(&tm, "cable"));
        check(keysOf(t) == "empty,floor,cable,generator", "cable placed after a generator draws under it: [" + keysOf(t) + "]");
        t.placeObject(new tileObject(&tm, "light"));
        tileObject* second = new tileObject(&tm, "cable");
        check(!t.placeObject(second), "a second cable on the tile is refused: one per tile");
        delete second;
        check(keysOf(t) == "empty,floor,cable,generator,light", "light on top of the generator, the cable under both: [" + keysOf(t) + "]");
        t.removeTopObject();
        check(keysOf(t) == "empty,floor,cable,generator", "bulldozer takes the light first: [" + keysOf(t) + "]");
        t.removeTopObject();
        check(keysOf(t) == "empty,floor,cable", "then the generator: [" + keysOf(t) + "]");
        tileObject* again = new tileObject(&tm, "cable");
        t.removeTopObject();
        check(t.placeObject(again) && keysOf(t) == "empty,floor,cable", "the cable removed, a new one can go down: [" + keysOf(t) + "]");
    }
    {
        tile bare(sf::Vector2f(0, 0), &tm, "empty");
        tileObject* g = new tileObject(&tm, "generator");
        check(!bare.placeObject(g), "generator refused on bare ground (needs a floor or wall)");
        delete g;
        check(blockedMessageFor("generator") == "cannot place a generator here, it needs a floor or wall", "generator has its own blocked message");
        check(blockedMessageFor("heater") == "cannot place a heater here, it needs a floor or wall", "heater has its own blocked message");
    }

    // ---- save / load round trip with the new keys ----
    {
        gameManager gm;
        station st(&tm);
        st.appendNewIsoLevel(4, 3, 64, "floor");
        isometricLevel* l = st.getIsoLevel(0);
        l->addObjectToTile(sf::Vector2f(1, 1), "generator");
        l->addObjectToTile(sf::Vector2f(1, 1), "cable");
        for (int x = 2; x <= 4; x++) l->addObjectToTile(sf::Vector2f(x, 1), "cable");
        l->addObjectToTile(sf::Vector2f(4, 1), "light");
        l->addObjectToTile(sf::Vector2f(2, 2), "cable");
        l->addObjectToTile(sf::Vector2f(2, 2), "heater");
        gm.saveStationToDisc(&st, "testElectricalStation");

        station loaded(&tm);
        check(gm.loadStationFromDisc(&loaded, "testElectricalStation", &tm), "electrical station loads");
        int mismatches = 0;
        for (int i = 0; i < int(l->levelTiles.size()); i++)
            if (keysOf(l->levelTiles[i]) != keysOf(loaded.getIsoLevel(0)->levelTiles[i]))
            {
                mismatches++;
                std::cout << "  tile " << i << ": saved [" << keysOf(l->levelTiles[i]) << "] loaded [" << keysOf(loaded.getIsoLevel(0)->levelTiles[i]) << "]\n";
            }
        check(mismatches == 0, "every tile comes back the same, cables still under the devices");
        check(keysOf(loaded.getIsoLevel(0)->levelTiles[0]) == "empty,floor,cable,generator", "tile 1,1 after load: [" + keysOf(loaded.getIsoLevel(0)->levelTiles[0]) + "]");
    }

    std::cout << (failures ? "FAILURES: " : "ALL PASSED, failures=") << failures << "\n";
    return failures;
}
