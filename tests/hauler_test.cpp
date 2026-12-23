// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// the starter ship (shipLayout::starter), a bulk hauler: all of it placed, its parts powered and fuelled, its cabin shut
// in, how it flies empty and with ore aboard, docking with ore and propellant going through the dock, landing on each kind
// of region with a site, and saving and loading
#include <iostream>
#include <sstream>
#include <filesystem>
#include <cmath>
#include "gameManager.h"
#include "tileCatalogue.h"
#include "content.h"
#include "decks.h"
#include "simulation.h"
#include "world.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << std::endl;
    if (!_ok) failures++;
}
static std::string f(double _x, int _d = 1) { char t[48]; snprintf(t, sizeof(t), "%.*f", _d, _x); return t; }
static double len(vec2 _v) { return std::sqrt(_v.x * _v.x + _v.y * _v.y); }
namespace fs = std::filesystem;
static const std::string game = SB_GAME_DIR;
static const std::string cases = SB_WORK_DIR "/hauler_cases";
static textureManager tm;

static std::vector<tileObject*> partsOf(vessel& _ship, const char* _key)
{
    std::vector<tileObject*> found;
    isometricLevel& deck = *_ship.layout.getIsoLevel(0.f);
    for (const int i : deck.builtTiles())
        deck.levelTiles[size_t(i)].forEachObject([&](tileObject* _o) {
            if (!_o->isPart() && _o->type && _o->type->key == _key)
                found.push_back(_o);
        });
    return found;
}
static double oreIn(vessel& _ship)
{
    double kg = 0.0;
    for (const char* key : { "oreTank", "cargoContainer", "crate" })
        for (const tileObject* o : partsOf(_ship, key))
            kg += storage::amountOf(*o, "iron");
    return kg;
}

int main()
{
    fs::current_path(game);
    content::loadArt(tm);
    fs::create_directories(cases);
    fs::current_path(cases);

    // ---- its parts ----
    simulationManager sim;
    world w(tm, sim);
    vessel& home = w.add("haulerTestStation", false);
    decks::startingStation(home.layout);
    std::ostringstream said;
    std::streambuf* const screen = std::cout.rdbuf(said.rdbuf());
    vessel& ship = w.newShip();
    std::cout.rdbuf(screen);
    check(said.str().find("couldn't place") == std::string::npos, "every part of it is placed " + said.str());
    for (int i = 0; i < 20; i++) sim.step();
    flightSystem& fl = ship.flight;
    const flightStatus& st = fl.status();
    check(st.engines == 2 && st.thrusters == 2 && st.gyroscopes == 4 && st.helms == 2 && st.helmPowered, "two engines, two thrusters, four gyroscopes and two flight consoles with power");
    check(std::abs(st.fuelKg - 44000.0) < 50.0, "the propellant of both side tanks reaches the engines: " + f(st.fuelKg, 0) + " kg");
    std::cout << "     mass " << f(st.mass / 1000.0) << " t, delta-v " << f(st.deltaV, 0) << " m/s, inertia " << f(st.inertia / 1e6) << "e6 kg m2, gyroscopes " <<
        f(st.gyroTorque / 1e6, 2) << " MN m, thrusters " << f(st.thrusterThrust / 1000.0) << " kN, engine torque " << f(st.engineTorque / 1000.0) << " kN m" << std::endl;
    check(partsOf(ship, "oreTank").size() == 2 && partsOf(ship, "fuelTank").size() == 2 && partsOf(ship, "cargoContainer").size() == 4, "two ore tanks, two propellant tanks, four containers");
    // its air: a floor with no wall at an edge would let it out
    {
        const isometricLevel& deck = *ship.layout.getIsoLevel(0.f);
        int floors = 0, gaps = 0;
        for (const int i : deck.builtTiles())
        {
            const sf::Vector2i t(i % int(deck.getSizeW()) + 1, i / int(deck.getSizeW()) + 1);
            if (!deck.hasFloor(t))
                continue;
            floors++;
            for (int side = 0; side < 4; side++)
                gaps += !deck.hasFloor(t + footprint::step(side)) && !deck.levelTiles[size_t(i)].wallAt(side);
        }
        check(floors > 100 && gaps == 0, std::to_string(floors) + " tiles of floor, shut in all round");
    }

    // ---- how it flies ----
    auto fly = [&](simulationManager& _sim, flightSystem& _f, int _maxTicks) {
        for (int i = 0; i < _maxTicks; i++)
        {
            _sim.step();
            if (_f.status().arrived)
                return i / 10.0;
        }
        return -1.0;
    };
    auto trip = [&](const std::string& _how) {
        const vec2 to = fl.position + vec2(600.0, 300.0);
        fl.goTo(to);
        const double took = fly(sim, fl, 12000);
        check(took >= 0.0 && len(fl.position - to) < shipTuning::arriveRadius, _how + ": 670 m to the side in " + f(took, 0) + " s, " + f(st.mainThrust / st.mass, 2) + " m/s2");
        fl.setManual(true);
        const double from = fl.heading;
        fl.controls.turn = 1.0;
        int ticks = 0;
        while (std::abs(fl.heading - from) < 3.14159265 / 2.0 && ticks < 2000)
        {
            sim.step();
            ticks++;
        }
        fl.controls.turn = 0.0;
        check(ticks < 300, _how + ": a quarter turn by hand in " + f(ticks / 10.0) + " s");
        fl.stopHere();
        fly(sim, fl, 6000);
    };
    trip("empty");
    for (tileObject* tank : partsOf(ship, "oreTank"))
        storage::put(*tank, *findMaterial("iron"), 1e9);
    const double loaded = oreIn(ship);
    for (int i = 0; i < 5; i++) sim.step();
    check(loaded > 200000.0, "iron in its ore tanks: " + f(loaded / 1000.0, 0) + " t, so " + f(st.mass / 1000.0, 0) + " t in all, delta-v " + f(st.deltaV, 0) + " m/s");
    trip("loaded");

    // ---- saved and loaded ----
    {
        gameManager files;
        const double fuel = st.fuelKg;
        worldFiles::save(w, files);
        check(worldFiles::load(w, files, tm) && w.count() == 2, "saved and loaded");
        vessel& again = w.at(1);
        for (int i = 0; i < 5; i++) sim.step();
        check(again.flight.status().engines == 2 && std::abs(again.flight.status().fuelKg - fuel) < 100.0 && std::abs(oreIn(again) - loaded) < 100.0, "with its engines, propellant and ore");
    }

    // ---- docking ----
    {
        simulationManager sim2;
        world w2(tm, sim2);
        vessel& port = w2.add("haulerDockStation", false);
        decks::startingStation(port.layout);
        isometricLevel& d0 = *port.layout.getIsoLevel(0.f);
        auto put = [&](int _x, int _y, const char* _key) { return d0.addObjectToTile(sf::Vector2f(float(_x), float(_y)), _key); };
        bool built = put(31, 24, "dockingJetty");
        for (const sf::Vector2i at : { sf::Vector2i(30, 22), sf::Vector2i(30, 23), sf::Vector2i(31, 22), sf::Vector2i(32, 22), sf::Vector2i(31, 23), sf::Vector2i(32, 23) })
            built = put(at.x, at.y, "frame") && built;
        built = put(30, 22, "pipe") && put(30, 23, "pipe") && put(31, 22, "propellantTank") && built;
        tileObject* jetty = nullptr;
        for (tileObject* o : d0.levelTiles[size_t(d0.coords2TileIndex(33, 24))].allObjects())
            if (o->tileTextureKey == "dockingJetty") jetty = &o->machine();
        check(built && jetty && storage::put(*jetty, *findMaterial("iron"), 500.0) > 499.0, "a jetty with a propellant tank, 500 kg of iron in its hold");
        vessel& s = w2.newShip();
        for (int i = 0; i < 10; i++) sim2.step();
        const std::vector<world::dockChoice> choices = w2.dockChoices(s);
        std::string why;
        check(choices.size() == 1 && choices[0].usable && w2.startDocking(s, choices[0].dock, &why), "it can dock there " + why);
        int took = -1;
        for (int i = 0; i < 20000 && took < 0; i++)
        {
            sim2.step();
            if (w2.linkOf(s) && w2.linkOf(s)->docked) took = i;
        }
        dockLink* link = w2.linkOf(s);
        check(took >= 0, "docked after " + f(took / 10.0) + " s (" + s.flight.status().state + ")");
        if (link && link->docked)
        {
            link->cargo = 1;
            for (int i = 0; i < 400; i++) sim2.step();
            check(std::abs(oreIn(s) - 500.0) < 1.0, "the iron is aboard: " + f(oreIn(s)) + " kg (" + link->cargoNote + ")");
            link->cargo = -1;
            for (int i = 0; i < 900; i++) sim2.step();
            check(oreIn(s) < 1.0, "and back on the station: " + f(oreIn(s)) + " kg left (" + link->cargoNote + ")");
            link->cargo = 0;
            const double before = s.flight.status().fuelKg;
            link->liquid = 1;
            for (int i = 0; i < 200; i++) sim2.step();
            check(s.flight.status().fuelKg > before + 100.0, "propellant to the ship: " + f(s.flight.status().fuelKg - before) + " kg (" + link->liquidNote + ")");
        }
    }

    // ---- landing, and leaving again ----
    for (const regionKindInfo& kind : regionKindCatalogue())
    {
        if (!kind.hasSurface)
            continue;
        simulationManager sim3;
        world w3(tm, sim3);
        decks::startingStation(w3.add("haulerLandStation", false).layout);
        w3.newShip();
        std::string why;
        const int n = w3.debugLand(kind, &why);
        check(n >= 0 && w3.at(n).onGrid, kind.key + ": it lands " + why);
        if (n < 0)
            continue;
        vessel& down = w3.at(n);
        for (int i = 0; i < 5; i++) sim3.step();
        const sf::Vector2i was = down.gridOffset;
        down.flight.goTo(down.flight.position + vec2(120.0, 0.0));
        w3.leaveGrid(down);
        down.flight.goTo(down.flight.position + vec2(120.0, 0.0));
        const double away = fly(sim3, down.flight, 6000);
        check(away >= 0.0 && !down.onGrid && down.height > 1.0, kind.key + ": it takes off and flies 120 m, " + f(down.height) + " decks up");
        const bool sent = w3.parkHere(down, &why);
        for (int i = 0; sent && i < 12000 && !down.onGrid; i++) sim3.step();
        check(sent && down.onGrid, kind.key + ": and lands by itself " + (sent ? down.flight.status().state : why) + ", " + std::to_string(down.gridOffset.x - was.x) + " tiles along");
    }

    std::cout << (failures ? "FAILURES: " + std::to_string(failures) : "ALL PASSED, failures=0") << std::endl;
    return failures ? 1 : 0;
}
