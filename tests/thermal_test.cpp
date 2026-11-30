// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
#include <iostream>
#include <chrono>
#include <cstdio>
#include "gameManager.h"
#include "tileCatalogue.h"
#include "electricalNetwork.h"
#include "thermalNetwork.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}
static std::string f(double _x, int _d = 3) { char t[48]; snprintf(t, sizeof(t), "%.*f", _d, _x); return t; }
static textureManager tm;
const double dt = 0.1, Ts = thermalTuning::outsideTemperature;

static void put(station& _st, int _level, int _x, int _y, const char* _key)
{
    _st.getIsoLevel(float(_level))->addObjectToTile(sf::Vector2f(float(_x), float(_y)), _key);
}
// one implicit step for a single tile: C/dt (T' - T) = Q - G (T' - Ts)
static double step(double _T, double _C, double _G, double _Q) { return (_C / dt * _T + _Q + _G * Ts) / (_C / dt + _G); }

int main()
{
    for (const char* key : { "empty", "floor", "wallUL", "wallUR", "wallLL", "wallLR", "light", "cable", "riser", "generator", "generator60", "heater" })
        tm.addTexture(key, "no_such_file.png");

    // ---- the catalogue ----
    check(findTileType("floor")->thermal.heatCapacity == 5000 && findTileType("wallLR")->thermal.wallConductance == 0.5 &&
          findTileType("generator")->thermal.heatCapacity == 20000 && findTileType("light")->thermal.heatCapacity == 0,
        "catalogue: floor 5 kJ/K, walls 0.5 W/K, generator +20 kJ/K, light nothing");
    check(tileSides::neighbourStep(0) == sf::Vector2i(-1, 0) && tileSides::neighbourStep(3) == sf::Vector2i(1, 0) && tileSides::opposite(1) == 2,
        "sides: UL faces x-1, LR faces x+1, UR is opposite LL");

    {   // one floored tile, walled on all four sides: cools towards space through its walls
        station st(&tm); st.appendNewIsoLevel(3, 3, 64);   // bare ground, no floors
        put(st, 0, 2, 2, "floor");
        for (const char* w : { "wallUL", "wallUR", "wallLL", "wallLR" }) put(st, 0, 2, 2, w);
        thermalNetwork heat(st, nullptr);
        heat.update();
        check(heat.network().nodes().size() == 1 && heat.temperature(0) == 20.0, "a floored tile: one node, starting at 20 C");
        check(heat.heatCapacity(0) == 5000 && heat.spaceConductance(0) == 4 * 0.5, "it holds 5 kJ/K and leaks 4 x 0.5 W/K through its walls");
        double expected = 20.0;
        for (int i = 0; i < 600; i++) { heat.tick(dt); expected = step(expected, 5000, 2.0, 0.0); }
        check(std::abs(heat.temperature(0) - expected) < 1e-9, "after 60 s: " + f(heat.temperature(0), 4) + " C, the implicit step done by hand gives " + f(expected, 4));
        check(heat.factorisations() == 1, "600 ticks, one factorisation");
    }
    {   // the same tile with no walls: open to space on 4 sides, it freezes within minutes
        station st(&tm); st.appendNewIsoLevel(3, 3, 64);
        put(st, 0, 2, 2, "floor");
        thermalNetwork heat(st, nullptr);
        heat.update();
        check(heat.spaceConductance(0) == 4 * thermalTuning::openToSpace, "no walls: 4 x 20 W/K open to space");
        for (int i = 0; i < 6000; i++) heat.tick(dt);
        check(heat.temperature(0) < -59.9, "10 minutes open to space: down to the outside temperature, " + f(heat.temperature(0), 1) + " C");
    }
    {   // which wall stands between which neighbours
        station st(&tm); st.appendNewIsoLevel(5, 5, 64, "floor");
        thermalNetwork heat(st, nullptr);
        auto edgeBetween = [&](sf::Vector2i _a, sf::Vector2i _b) {
            heat.update();
            const int a = heat.network().nodeAt(0, _a), b = heat.network().nodeAt(0, _b);
            for (int e = 0; e < int(heat.network().edges().size()); e++)
            {
                const networkEdge& edge = heat.network().edges()[e];
                if ((edge.a == a && edge.b == b) || (edge.a == b && edge.b == a)) return heat.edgeConductance(e);
            }
            return -1.0;
        };
        check(edgeBetween({ 2, 2 }, { 3, 2 }) == thermalTuning::openEdge, "open floor between 2,2 and 3,2: 200 W/K");
        put(st, 0, 2, 2, "wallLR");
        check(edgeBetween({ 2, 2 }, { 3, 2 }) == 0.5, "wall LR on 2,2 stands between it and 3,2 (x + 1): 0.5 W/K");
        put(st, 0, 3, 2, "wallUL");
        check(std::abs(edgeBetween({ 2, 2 }, { 3, 2 }) - 0.25) < 1e-12, "and wall UL on 3,2 is the same edge: two walls back to back, 0.25 W/K");
        put(st, 0, 2, 2, "wallLL");
        check(edgeBetween({ 2, 2 }, { 2, 3 }) == 0.5, "wall LL on 2,2 stands between it and 2,3 (y + 1)");
        put(st, 0, 1, 2, "wallLR");
        check(edgeBetween({ 1, 2 }, { 2, 2 }) == 0.5, "wall LR on 1,2 stands between it and 2,2");
        put(st, 0, 2, 1, "wallLL");
        check(edgeBetween({ 2, 1 }, { 2, 2 }) == 0.5, "wall LL on 2,1 stands between it and 2,2: 2,2 is walled on all four sides");
        check(edgeBetween({ 4, 4 }, { 4, 5 }) == thermalTuning::openEdge, "an unwalled pair elsewhere is still open");
        const int centre = heat.network().nodeAt(0, sf::Vector2i(2, 2));
        int walledSides = 0; for (int s = 0; s < 4; s++) walledSides += heat.side(centre, s).walls > 0;
        check(walledSides == 4 && heat.side(centre, 3).walls == 2, "2,2: every side walled, its lower right side twice");
    }
    {   // a wall on a tile with no floor still shuts the floored tile's edge to space
        station st(&tm); st.appendNewIsoLevel(4, 4, 64);
        put(st, 0, 2, 2, "floor");
        put(st, 0, 3, 2, "wallUL");   // on bare ground, facing 2,2
        thermalNetwork heat(st, nullptr); heat.update();
        check(heat.side(0, 3).neighbour == -1 && heat.side(0, 3).walls == 1 && heat.spaceConductance(0) == 3 * 20.0 + 0.5,
            "the wall on the bare tile next door closes 2,2's lower right edge: 3 open sides + 1 walled");
    }
    {   // between levels, through the deck
        station st(&tm); st.appendNewIsoLevel(3, 3, 64); st.appendNewIsoLevel(3, 3, 64);
        put(st, 0, 2, 2, "floor"); put(st, 1, 2, 2, "floor");
        for (int lv = 0; lv < 2; lv++) for (const char* w : { "wallUL", "wallUR", "wallLL", "wallLR" }) put(st, lv, 2, 2, w);
        thermalNetwork heat(st, nullptr); heat.update();
        check(heat.network().edges().size() == 1 && heat.network().edges()[0].vertical && heat.edgeConductance(0) == thermalTuning::deck,
            "floors above each other: linked through the deck at 4 W/K");
        heat.setTemperature(0, 100.0);
        heat.tick(dt);
        check(heat.temperature(1) > 20.0 && heat.heatFlow(0) > 0, "a hot tile downstairs warms the one above (" + f(heat.heatFlow(0), 1) + " W up through the deck)");
    }
    {   // temperatures survive edits; the matrix is only redone when something thermal changes
        station st(&tm); st.appendNewIsoLevel(6, 6, 64);
        for (int x = 1; x <= 3; x++) put(st, 0, x, 1, "floor");
        thermalNetwork heat(st, nullptr);
        heat.tick(dt);
        heat.setTemperature(heat.network().nodeAt(0, sf::Vector2i(2, 1)), 55.0);
        put(st, 0, 5, 5, "floor");
        heat.update();
        check(heat.temperatureAt(0, sf::Vector2i(2, 1)) == 55.0 && heat.temperatureAt(0, sf::Vector2i(5, 5)) == 20.0, "a floor added elsewhere: 2,1 keeps its 55 C, the new floor starts at 20 C");
        heat.tick(dt);
        const int before = heat.factorisations();
        put(st, 0, 2, 1, "light");   // no heat capacity, not a wall: nothing thermal changes
        heat.tick(dt);
        check(heat.factorisations() == before, "a light placed (station changed, nothing thermal): no refactorisation");
        put(st, 0, 1, 1, "wallLR");
        heat.tick(dt);
        check(heat.factorisations() == before + 1, "a wall placed: refactorised once");
        check(std::isnan(heat.temperatureAt(0, sf::Vector2i(4, 4))), "a tile with no floor has no temperature");
    }
    {   // energy balance every tick on a mixed layout, with electrical heat
        station st(&tm); st.appendNewIsoLevel(8, 6, 64); st.appendNewIsoLevel(8, 6, 64);
        for (int y = 1; y <= 4; y++) for (int x = 1; x <= 6; x++) put(st, 0, x, y, "floor");
        for (int y = 2; y <= 3; y++) for (int x = 2; x <= 4; x++) put(st, 1, x, y, "floor");
        for (int x = 1; x <= 6; x++) { put(st, 0, x, 1, "wallUR"); put(st, 0, x, 4, "wallLL"); }
        put(st, 0, 3, 2, "wallLR"); put(st, 0, 3, 3, "wallLR");     // a partition
        for (int x = 1; x <= 3; x++) put(st, 0, x, 2, "cable");
        put(st, 0, 1, 2, "generator"); put(st, 0, 3, 2, "heater"); put(st, 0, 2, 2, "light");
        electricalNetwork power(st);
        thermalNetwork heat(st, &power);
        simulationManager sim; sim.addSystem(&power); sim.addSystem(&heat);
        sim.step();
        double worst = 0.0;
        for (int i = 0; i < 300; i++)
        {
            std::vector<double> before;
            for (int n = 0; n < int(heat.network().nodes().size()); n++) before.push_back(heat.temperature(n));
            sim.step();
            double stored = 0.0, in = 0.0, out = 0.0;
            for (int n = 0; n < int(before.size()); n++)
            {
                stored += heat.heatCapacity(n) * (heat.temperature(n) - before[n]) / dt;
                in += heat.heatInput(n);
                out += heat.spaceConductance(n) * (heat.temperature(n) - Ts);
            }
            worst = std::max(worst, std::abs(stored - (in - out)) / std::max(1.0, in + out));
        }
        check(worst < 1e-9, "every tick: heat stored = heat in - heat lost to space (worst error " + std::to_string(worst) + ")");
        double electricalHeat = 0.0; for (double h : power.nodeHeatWatts()) electricalHeat += h;
        check(std::abs(heat.totalHeatInput() - electricalHeat) < 1e-9 * electricalHeat && electricalHeat > 1900,
            "all " + f(electricalHeat, 1) + " W of electrical heat lands on floored tiles");
        const int heaterTile = heat.network().nodeAt(0, sf::Vector2i(3, 2));
        check(heat.heatCapacity(heaterTile) == 6000 && heat.heatCapacity(heat.network().nodeAt(0, sf::Vector2i(1, 2))) == 25000,
            "heater tile holds 5 + 1 kJ/K, generator tile 5 + 20");
        check(heat.temperatureAt(0, sf::Vector2i(3, 2)) > heat.temperatureAt(0, sf::Vector2i(6, 2)), "the heater's side of the partition is warmer");
    }
    {   // the pace: a 2 kW heater in a walled 3x3 room
        station st(&tm); st.appendNewIsoLevel(5, 5, 64);
        for (int y = 2; y <= 4; y++) for (int x = 2; x <= 4; x++) put(st, 0, x, y, "floor");
        for (int i = 2; i <= 4; i++) { put(st, 0, 2, i, "wallUL"); put(st, 0, 4, i, "wallLR"); put(st, 0, i, 2, "wallUR"); put(st, 0, i, 4, "wallLL"); }
        put(st, 0, 3, 3, "cable"); put(st, 0, 3, 3, "generator"); put(st, 0, 3, 3, "heater");
        electricalNetwork power(st);
        thermalNetwork heat(st, &power);
        simulationManager sim; sim.addSystem(&power); sim.addSystem(&heat);
        for (int i = 0; i < 600; i++) sim.step();
        const double after1 = heat.averageTemperature();
        for (int i = 0; i < 5400; i++) sim.step();
        const double after10 = heat.averageTemperature();
        std::cout << "  walled 3x3 room, 2 kW heater: " << f(after1, 1) << " C after 1 min, " << f(after10, 1) << " C after 10 min (game time)\n";
        check(after1 > 20.8 && after10 > 30.0 && after10 < 50.0, "a heater warms a small walled room noticeably within minutes");
        check(heat.maximumTemperature() - heat.minimumTemperature() < 5.0, "the room's air is mixed: tiles within 5 C of each other");
    }
    {   // a big station: 2 levels of 40x40 floor
        station st(&tm); st.appendNewIsoLevel(40, 40, 64, "floor"); st.appendNewIsoLevel(40, 40, 64, "floor");
        thermalNetwork heat(st, nullptr);
        auto t0 = std::chrono::steady_clock::now();
        heat.tick(dt);
        auto t1 = std::chrono::steady_clock::now();
        for (int i = 0; i < 20; i++) heat.tick(dt);
        auto t2 = std::chrono::steady_clock::now();
        std::cout << "  2 x 40x40 floors (" << heat.network().nodes().size() << " tiles, " << heat.network().edges().size() << " links): first tick "
                  << std::chrono::duration<double, std::milli>(t1 - t0).count() << " ms, then " << std::chrono::duration<double, std::milli>(t2 - t1).count() / 20 << " ms a tick\n";
        check(heat.network().nodes().size() == 3200 && heat.network().edges().size() == 2 * 3120 + 1600, "3200 tiles, 2 x 3120 links on each level + 1600 through the deck");
        auto timeIt = [&](const char* _what, auto _action) {
            auto a = std::chrono::steady_clock::now();
            _action();
            heat.tick(dt);
            std::cout << "  " << _what << ": " << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count() << " ms\n";
        };
        timeIt("place a light (no thermal change), then tick", [&] { put(st, 1, 10, 10, "light"); });
        timeIt("place a wall (refactorise), then tick", [&] { put(st, 1, 10, 10, "wallLR"); });
        timeIt("remove a floor (network rebuild), then tick", [&] { st.getIsoLevel(1)->removeTopObjectFromTile(sf::Vector2f(30, 30)); });
        for (int i = 0; i < 3000; i++) heat.tick(dt);
        check(heat.temperatureAt(1, sf::Vector2i(1, 1)) < 0.0 && std::abs(heat.temperatureAt(1, sf::Vector2i(20, 20)) - 20.0) < 0.5,
            "5 min with open edges: the corner is " + f(heat.temperatureAt(1, sf::Vector2i(1, 1)), 1) + " C, the middle still " + f(heat.temperatureAt(1, sf::Vector2i(20, 20)), 2) + " C");
    }

    std::cout << (failures ? "FAILURES: " : "ALL PASSED, failures=") << failures << "\n";
    return failures;
}
