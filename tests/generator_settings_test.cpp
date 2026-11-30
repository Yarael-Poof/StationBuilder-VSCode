// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
#include <iostream>
#include <cstdio>
#include "gameManager.h"
#include "tileCatalogue.h"
#include "electricalNetwork.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}
static bool close(complexd _a, complexd _b, double _rel = 1e-9) { return std::abs(_a - _b) <= _rel * std::max(1.0, std::abs(_b)); }
static std::string f(double _x, int _d = 2) { char t[48]; snprintf(t, sizeof(t), "%.*f", _d, _x); return t; }
static textureManager tm;

const double w50 = 2 * 3.141592653589793 * 50;
const complexd Zs(0.1, w50 * 0.6e-3), Zc(0.01, w50 * 0.5e-6);
const double Rlight = 230.0 * 230.0 / 60.0;

static tileObject* objectOn(station& _st, int _x, int _y, const std::string& _key, int _n = 0)
{
    isometricLevel* l = _st.getIsoLevel(0);
    for (tileObject* o : l->levelTiles[l->coords2TileIndex(_x, _y)].allObjects())
        if (o->tileTextureKey == _key && _n-- == 0) return o;
    return nullptr;
}
static int generatorDevice(const electricalNetwork& _p, int _n = 0)
{
    for (int d = 0; d < int(_p.devices().size()); d++) if (_p.devices()[d].isSource && _n-- == 0) return d;
    return -1;
}
static double lightWatts(const electricalNetwork& _p)
{
    double w = 0; for (const electricalDevice& d : _p.devices()) if (!d.isSource && d.type->key == "light") w += d.power.real();
    return w;
}

int main()
{
    for (const char* key : { "empty", "floor", "wallUL", "wallUR", "wallLL", "wallLR", "light", "cable", "generator", "generator60", "heater" })
        tm.addTexture(key, "no_such_file.png");

    {   // switching off and on, and the revision only moving on a real change
        station st(&tm); st.appendNewIsoLevel(6, 4, 64, "floor");
        isometricLevel* l = st.getIsoLevel(0);
        l->addObjectToTile(sf::Vector2f(1, 1), "cable");
        l->addObjectToTile(sf::Vector2f(1, 1), "generator");
        l->addObjectToTile(sf::Vector2f(1, 1), "light");
        electricalNetwork p(st);
        p.tick(0.1);
        check(lightWatts(p) > 59.9, "generator on: the light gets ~60 W");
        tileObject* gen = objectOn(st, 1, 1, "generator");
        const auto rev = st.getRevision();
        check(!l->changeObjectSetting(gen, "on", 1) && st.getRevision() == rev, "setting it to what it already is changes nothing");
        check(l->changeObjectSetting(gen, "on", 0) && st.getRevision() > rev, "switching off changes the station");
        p.tick(0.1);
        check(!p.devices()[generatorDevice(p)].switchedOn && p.islandSolution(0).state == islandState::dead && lightWatts(p) == 0,
            "switched off: disconnected, the network is dead, the light gets nothing");
        check(!l->changeObjectSetting(gen, "hz", 60), "a setting it doesn't have can't be changed");
        l->changeObjectSetting(gen, "on", 1);
        p.update();   // straight away, without waiting for a tick
        check(lightWatts(p) > 59.9, "switched back on: lit again at once (update, no tick needed)");
        check(p.deviceAt(0, sf::Vector2i(1, 1), 1) == generatorDevice(p), "deviceAt finds the generator as the tile's 2nd electrical object (after the cable)");
    }
    {   // output voltage
        station st(&tm); st.appendNewIsoLevel(6, 4, 64, "floor");
        isometricLevel* l = st.getIsoLevel(0);
        l->addObjectToTile(sf::Vector2f(1, 1), "cable");
        l->addObjectToTile(sf::Vector2f(1, 1), "generator");
        l->addObjectToTile(sf::Vector2f(1, 1), "light");
        l->changeObjectSetting(objectOn(st, 1, 1, "generator"), "v", 240);
        electricalNetwork p(st); p.tick(0.1);
        const complexd V = 240.0 * Rlight / (Zs + Rlight);
        const int node = p.network().nodeAt(0, sf::Vector2i(1, 1));
        check(close(p.nodeVoltage(node), V), "240 V setting: the tile is at " + f(std::abs(V)) + " V (the divider with a 240 V EMF)");
        check(std::abs(lightWatts(p) - std::norm(V) / Rlight) < 1e-6, "the light gets " + f(lightWatts(p)) + " W, more than its 60");
    }
    {   // two generators at different voltages, nothing else: current circulates from the higher to the lower
        station st(&tm); st.appendNewIsoLevel(8, 2, 64, "floor");
        isometricLevel* l = st.getIsoLevel(0);
        for (int x = 1; x <= 5; x++) l->addObjectToTile(sf::Vector2f(float(x), 1), "cable");
        l->addObjectToTile(sf::Vector2f(1, 1), "generator");
        l->addObjectToTile(sf::Vector2f(5, 1), "generator");
        l->changeObjectSetting(objectOn(st, 1, 1, "generator"), "v", 232);
        electricalNetwork p(st); p.tick(0.1);
        const complexd I = (232.0 - 230.0) / (2.0 * Zs + 4.0 * Zc);
        const electricalDevice& high = p.devices()[generatorDevice(p, 0)];
        const electricalDevice& low = p.devices()[generatorDevice(p, 1)];
        check(close(high.current, I) && close(low.current, -I), "232 V vs 230 V: " + f(std::abs(I)) + " A flows between them, (E1 - E2) / (2 Zs + 4 Zc)");
        check(high.power.real() > 0 && low.power.real() < 0, "the 232 V one supplies " + f(high.power.real(), 1) + " W, the 230 V one takes " + f(-low.power.real(), 1) + " W back");
        check(std::abs(p.islandSolution(0).generatedWatts - p.islandSolution(0).lossWatts) < 1e-9 * std::abs(high.power.real()),
            "with no loads, the net generation is just the cable losses");
        // 10 V apart: enough circulating current to overload them both
        l->changeObjectSetting(objectOn(st, 1, 1, "generator"), "v", 240);
        p.tick(0.1);
        const generatorState* hs = p.generatorStatus(generatorDevice(p, 0));
        check(hs->demand > 1.0, "240 V vs 230 V with no load: the circulating current alone asks " + f(100 * hs->demand, 0) + "% of the rating");
    }
    {   // an off generator is never overloaded; reset clears a trip but respects the switch
        station st(&tm); st.appendNewIsoLevel(6, 4, 64, "floor");
        isometricLevel* l = st.getIsoLevel(0);
        l->addObjectToTile(sf::Vector2f(1, 1), "cable");
        l->addObjectToTile(sf::Vector2f(1, 1), "generator");
        for (int i = 0; i < 3; i++) l->addObjectToTile(sf::Vector2f(1, 1), "heater");
        electricalNetwork p(st);
        for (int i = 0; i < 30; i++) p.tick(0.1);
        check(p.generatorStatus(generatorDevice(p))->tripped, "3 heaters: tripped after 3 s");
        l->changeObjectSetting(objectOn(st, 1, 1, "generator"), "v", 220);   // a settings change rebuilds the network...
        p.tick(0.1);
        check(p.generatorStatus(generatorDevice(p))->tripped, "...and the trip survives it");
        l->changeObjectSetting(objectOn(st, 1, 1, "generator"), "on", 0);
        p.tick(0.1);
        check(p.resetGenerator(generatorDevice(p)), "reset while switched off: the trip is cleared");
        const generatorState* s = p.generatorStatus(generatorDevice(p));
        check(!s->tripped && p.islandSolution(0).state == islandState::dead, "...but it stays disconnected: it is switched off");
        for (int i = 0; i < 50; i++) p.tick(0.1);
        check(!p.generatorStatus(generatorDevice(p))->tripped && p.generatorStatus(generatorDevice(p))->overloadSeconds == 0,
            "5 s switched off with 3 heaters on it: no overload count, no trip");
        l->changeObjectSetting(objectOn(st, 1, 1, "generator"), "on", 1);
        p.tick(0.1);
        check(p.islandSolution(0).state == islandState::live, "switched on: live again (and overloaded, as before)");
        check(!p.resetGenerator(generatorDevice(p)), "resetting a generator that isn't tripped does nothing");
    }
    {   // saved settings drive the simulation after a load
        gameManager gm;
        station st(&tm); st.appendNewIsoLevel(6, 4, 64, "floor");
        isometricLevel* l = st.getIsoLevel(0);
        for (int x = 1; x <= 4; x++) l->addObjectToTile(sf::Vector2f(float(x), 2), "cable");
        l->addObjectToTile(sf::Vector2f(1, 2), "generator");
        l->addObjectToTile(sf::Vector2f(4, 2), "generator");
        l->addObjectToTile(sf::Vector2f(2, 2), "light");
        l->changeObjectSetting(objectOn(st, 1, 2, "generator"), "on", 0);
        l->changeObjectSetting(objectOn(st, 4, 2, "generator"), "v", 245);
        gm.saveStationToDisc(&st, "testGeneratorSettings");
        station loaded(&tm);
        gm.loadStationFromDisc(&loaded, "testGeneratorSettings", &tm);
        electricalNetwork p(loaded); p.tick(0.1);
        check(!p.devices()[generatorDevice(p, 0)].switchedOn && p.devices()[generatorDevice(p, 1)].switchedOn, "after loading: the first generator is off, the second on");
        const int lightNode = p.network().nodeAt(0, sf::Vector2i(2, 2));
        check(std::abs(p.nodeVoltage(lightNode)) > 240.0, "the light is fed at " + f(std::abs(p.nodeVoltage(lightNode))) + " V from the 245 V generator");
    }

    std::cout << (failures ? "FAILURES: " : "ALL PASSED, failures=") << failures << "\n";
    return failures;
}
