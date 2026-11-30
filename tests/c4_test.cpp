// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
#include <iostream>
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
static std::string f(double _x, int _d = 2) { char t[48]; snprintf(t, sizeof(t), "%.*f", _d, _x); return t; }
static textureManager tm;
const double dt = 0.1;

static void put(station& _st, int _x, int _y, const char* _key) { _st.getIsoLevel(0)->addObjectToTile(sf::Vector2f(float(_x), float(_y)), _key); }
static tileObject* objectOn(station& _st, int _x, int _y, const std::string& _key, int _n = 0)
{
    isometricLevel* l = _st.getIsoLevel(0);
    for (tileObject* o : l->levelTiles[l->coords2TileIndex(_x, _y)].allObjects())
        if (o->tileTextureKey == _key && _n-- == 0) return o;
    return nullptr;
}
static int device(const electricalNetwork& _p, const std::string& _key, int _n = 0)
{
    for (int d = 0; d < int(_p.devices().size()); d++) if (_p.devices()[d].type->key == _key && _n-- == 0) return d;
    return -1;
}
// a walled 3x3 room at 2..4, 2..4 with a generator and a heater (and a cable) on its middle tile
static void walledRoom(station& _st)
{
    _st.appendNewIsoLevel(5, 5, 64);
    for (int y = 2; y <= 4; y++) for (int x = 2; x <= 4; x++) put(_st, x, y, "floor");
    for (int i = 2; i <= 4; i++) { put(_st, 2, i, "wallUL"); put(_st, 4, i, "wallLR"); put(_st, i, 2, "wallUR"); put(_st, i, 4, "wallLL"); }
    put(_st, 3, 3, "cable"); put(_st, 3, 3, "generator"); put(_st, 3, 3, "heater");
}

int main()
{
    for (const char* key : { "empty", "floor", "wallUL", "wallUR", "wallLL", "wallLR", "light", "cable", "riser", "generator", "generator60", "heater" })
        tm.addTexture(key, "no_such_file.png");

    // ---- the catalogue and the rules ----
    const tileTypeInfo* heater = findTileType("heater");
    const itemSetting* thermostat = findSetting(*heater, "t");
    check(findSetting(*heater, "on") && thermostat && thermostat->defaultValue == 21 && thermostat->minimum == 5 && thermostat->maximum == 40,
        "heater: a Running switch and a thermostat, 21 C by default, 5..40 C");
    check(findTileType("generator")->electrical.efficiency == 0.75 && findTileType("generator60")->electrical.efficiency == 0.75, "generators are 75% efficient");
    using thermalEffects::deratingFactor;
    check(deratingFactor(20) == 1.0 && deratingFactor(40) == 1.0 && std::abs(deratingFactor(60) - 0.72) < 1e-12 && deratingFactor(90) == 0.3 &&
          deratingFactor(300) == 0.3 && deratingFactor(std::nan("")) == 1.0,
        "derating: full rating to 40 C, 72% at 60 C, never under 30%; no temperature counts as cool");

    {   // the thermostat holds the heater's tile around its setting
        station st(&tm); walledRoom(st);
        st.getIsoLevel(0)->changeObjectSetting(objectOn(st, 3, 3, "heater"), "t", 25);
        electricalNetwork power(st);
        thermalNetwork heat(st, &power);
        power.setTemperatureSource(&heat);
        simulationManager sim; sim.addSystem(&power); sim.addSystem(&heat);
        int switches = 0;
        bool wasHeating = true, reached = false;
        double low = 1e9, high = -1e9;
        for (int i = 0; i < 12000; i++)   // 20 minutes
        {
            sim.step();
            const bool heating = power.thermostatHeating(device(power, "heater"));
            if (heating != wasHeating) { switches++; wasHeating = heating; }
            const double t = heat.temperatureAt(0, sf::Vector2i(3, 3));
            if (t > 25.0) reached = true;
            if (reached) { low = std::min(low, t); high = std::max(high, t); }
        }
        std::cout << "  thermostat at 25 C: " << switches << " switches in 20 min, heater tile kept between " << f(low) << " and " << f(high) << " C\n";
        check(reached && switches >= 2 && switches < 40, "it reaches its setting, then switches off and on again, without chattering");
        check(low > 23.5 && high < 26.5, "the heater's tile stays within 1.5 C of 25 C once there");
        check(power.devices()[device(power, "heater")].power.real() == 0.0 || power.thermostatHeating(device(power, "heater")),
            "while idle it draws nothing");
    }
    {   // set below the room: idle straight away; switched off: never on
        station st(&tm); walledRoom(st);
        st.getIsoLevel(0)->changeObjectSetting(objectOn(st, 3, 3, "heater"), "t", 10);
        electricalNetwork power(st);
        thermalNetwork heat(st, &power);
        power.setTemperatureSource(&heat);
        simulationManager sim; sim.addSystem(&power); sim.addSystem(&heat);
        sim.step(); sim.step();
        const int h = device(power, "heater");
        check(!power.thermostatHeating(h) && power.devices()[h].power.real() == 0.0, "thermostat at 10 C in a 20 C room: idle, 0 W");
        st.getIsoLevel(0)->changeObjectSetting(objectOn(st, 3, 3, "heater"), "t", 30);
        for (int i = 0; i < 3; i++) sim.step();
        check(power.thermostatHeating(device(power, "heater")) && power.devices()[device(power, "heater")].power.real() > 1900, "turned up to 30 C: heating, ~2 kW");
        st.getIsoLevel(0)->changeObjectSetting(objectOn(st, 3, 3, "heater"), "on", 0);
        sim.step();
        check(!power.devices()[device(power, "heater")].switchedOn && power.devices()[device(power, "heater")].power.real() == 0.0, "switched off: 0 W even though it is cold for its thermostat");
    }
    {   // no temperature source: thermostats keep calling, nothing derates
        station st(&tm); walledRoom(st);
        electricalNetwork power(st);
        power.tick(dt);
        check(power.thermostatHeating(device(power, "heater")) && power.devices()[device(power, "heater")].power.real() > 1900, "with no heat simulation the heater just runs");
        check(power.generatorStatus(device(power, "generator"))->effectiveRating == 5000, "and the generator has its full rating");
    }
    {   // waste heat
        station st(&tm); st.appendNewIsoLevel(6, 3, 64, "floor");
        for (int x = 1; x <= 3; x++) put(st, x, 1, "cable");
        put(st, 1, 1, "generator"); put(st, 3, 1, "heater");
        electricalNetwork power(st);
        power.tick(dt);
        const electricalDevice& g = power.devices()[device(power, "generator")];
        const int genNode = g.node;
        const double linkLoss = power.islandSolution(0).branchLoss[0];
        const double expected = g.power.real() / 3.0 + std::norm(g.current) * 0.1 + 0.5 * linkLoss;
        check(std::abs(power.nodeHeatWatts()[genNode] - expected) < 1e-9 * expected,
            "generator tile heat: waste " + f(g.power.real() / 3.0, 1) + " W (a third of its " + f(g.power.real(), 0) + " W, at 75%) + internal losses + half its cable link");
    }
    {   // a hot generator loses capacity and trips under a load it would carry when cool
        for (const double tileC : { 20.0, 65.0 })
        {
            station st(&tm); st.appendNewIsoLevel(6, 3, 64, "floor");
            for (int x = 1; x <= 3; x++) put(st, x, 1, "cable");
            put(st, 1, 1, "generator"); put(st, 3, 1, "heater"); put(st, 3, 1, "heater");
            for (int i = 0; i < 2; i++) st.getIsoLevel(0)->changeObjectSetting(objectOn(st, 3, 1, "heater", i), "t", 40);   // keep them on
            electricalNetwork power(st);
            thermalNetwork heat(st, &power);
            power.setTemperatureSource(&heat);
            heat.update();
            heat.setTemperature(heat.network().nodeAt(0, sf::Vector2i(1, 1)), tileC);   // only the electrical side ticks, so it stays there
            for (int i = 0; i < 40; i++) power.tick(dt);
            const generatorState* s = power.generatorStatus(device(power, "generator"));
            if (tileC == 20.0)
                check(!s->tripped && s->effectiveRating == 5000, "2 heaters (~3.9 kW) on a 20 C generator: fine, full 5 kVA");
            else
                check(s->tripped && std::abs(s->effectiveRating - 3250) < 1e-6, "the same on a 65 C generator: rated 3.25 kVA there, overloaded, tripped within 4 s");
        }
    }
    {   // cable temperatures: rise with current squared, settle over ~20 s
        station st(&tm); st.appendNewIsoLevel(6, 3, 64, "floor");
        put(st, 1, 1, "cable"); put(st, 2, 1, "cable");
        for (int i = 0; i < 3; i++) put(st, 1, 1, "generator");
        for (int i = 0; i < 6; i++) { put(st, 2, 1, "heater"); }
        for (int i = 0; i < 6; i++) st.getIsoLevel(0)->changeObjectSetting(objectOn(st, 2, 1, "heater", i), "t", 40);
        electricalNetwork power(st);
        for (int i = 0; i < 2000; i++) power.tick(dt);   // 200 s, no heat simulation: tiles at 20 C
        const double amps = std::abs(power.edgeCurrent(0));
        const double expected = 20.0 + thermalEffects::cableRiseAtRating * (amps / 32.0) * (amps / 32.0);
        const double t = power.cableTemperature(power.network().nodeAt(0, sf::Vector2i(2, 1)));
        check(std::abs(t - expected) < 0.01, "6 heaters through one cable link (" + f(amps, 1) + " A on a 32 A cable): cables at " + f(t, 1) + " C, 20 + 45 x (I/32)^2 = " + f(expected, 1));
        check(t > thermalEffects::cableOverheating, "...past 90 C: overheating");
        check(power.generatorStatus(device(power, "generator", 0))->tripped == false, "the three generators share it without tripping");
        put(st, 5, 3, "cable"); put(st, 5, 3, "light");   // something else changes: a rebuild
        power.tick(dt);
        check(std::abs(power.cableTemperature(power.network().nodeAt(0, sf::Vector2i(2, 1))) - t) < 0.5, "a rebuild keeps the cable's temperature");
        check(std::isnan(power.cableTemperature(-1)), "no node: no cable temperature");
        // a lightly loaded cable stays near its tile's temperature
        for (int i = 0; i < 5; i++) st.getIsoLevel(0)->removeTopObjectFromTile(sf::Vector2f(2, 1));   // 5 heaters off the tile
        for (int i = 0; i < 2000; i++) power.tick(dt);
        const double cool = power.cableTemperature(power.network().nodeAt(0, sf::Vector2i(2, 1)));
        check(cool < 25.0, "one heater left (" + f(std::abs(power.edgeCurrent(0)), 1) + " A): the cable cools back to " + f(cool, 1) + " C");
    }

    std::cout << (failures ? "FAILURES: " : "ALL PASSED, failures=") << failures << "\n";
    return failures;
}
