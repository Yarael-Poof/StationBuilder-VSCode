// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// ships: frames (open structure: what goes on them, no air), the world of vessels, the starter ship (parts, mass, fuel),
// flying it by hand (thrust, turning, the spin damped), the autopilot (go to a point to the side and behind, stop,
// hold), no power at the flight console, and saving and loading the ships
#include <iostream>
#include <filesystem>
#include <cmath>
#include "small_ship.h"
#include "gameManager.h"
#include "tileCatalogue.h"
#include "content.h"
#include "decks.h"
#include "simulation.h"
#include "world.h"
#include "thermalNetwork.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}
static std::string f(double _x, int _d = 1) { char t[48]; snprintf(t, sizeof(t), "%.*f", _d, _x); return t; }
static double len(vec2 _v) { return std::sqrt(_v.x * _v.x + _v.y * _v.y); }
namespace fs = std::filesystem;
static const std::string game = SB_GAME_DIR;
static const std::string cases = SB_WORK_DIR "/ship_cases";
static textureManager tm;

static bool put(isometricLevel& _l, int _x, int _y, const char* _key, const std::string& _settings = "")
{
    return _l.addObjectToTile(sf::Vector2f(float(_x), float(_y)), _key, _settings);
}
static tile& at(isometricLevel& _l, int _x, int _y) { return _l.levelTiles[_l.coords2TileIndex(_x, _y)]; }

int main()
{
    fs::current_path(game);
    content::loadArt(tm);
    fs::create_directories(cases);
    fs::current_path(cases);

    // ---- frames ----
    {
        station st(&tm);
        st.appendNewIsoLevel(14, 14, 64);
        isometricLevel& l = *st.getIsoLevel(0);
        for (int y = 3; y <= 5; y++) for (int x = 3; x <= 5; x++) put(l, x, y, "floor");
        check(put(l, 6, 4, "frame") && !at(l, 6, 4).hasFloor() && at(l, 6, 4).hasFrame() && !l.hasFloor(sf::Vector2i(6, 4)),
            "a frame goes on a bare tile, and isn't a floor");
        check(!put(l, 4, 4, "frame"), "not on a floor");
        put(l, 7, 4, "frame");
        check(put(l, 6, 4, "cable") && put(l, 6, 4, "pipe") && put(l, 7, 4, "tube"), "cables, pipes and tubes go on frames");
        check(!put(l, 7, 4, "light") && !put(l, 7, 4, "heater") && !put(l, 7, 4, "crate") && !put(l, 7, 4, "exchanger"),
            "lights, heaters, crates and heat exchangers don't (they need a floor)");
        check(!put(l, 4, 4, "propellantTank"), "a propellant tank goes outside, not on a floor");
        // a frame island away from the hull: outside things mount on it
        for (int y = 9; y <= 10; y++) for (int x = 9; x <= 10; x++) put(l, x, y, "frame");
        check(put(l, 9, 9, "propellantTank"), "a propellant tank on frames well away from the hull");
        check(!put(l, 12, 12, "thrusters"), "but not on a bare tile with nothing to hold it");
        thermalNetwork heat(st, nullptr);
        heat.update();
        check(heat.network().nodes().size() == 9, "only the 9 floors hold air, not the frames (" + std::to_string(heat.network().nodes().size()) + " nodes)");
    }

    // ---- the world: the station and a starter ship ----
    simulationManager sim;
    world w(tm, sim);
    vessel& home = w.add("shipTestStation", false);
    decks::startingStation(home.layout);
    vessel& ship = w.newShip(smallShip::layout);
    check(w.count() == 2 && ship.ship && ship.name == "Ship 1" && w.nextShipName() == "Ship 2", "a new ship joins the station: Ship 1");
    for (int i = 0; i < 5; i++) sim.step();
    flightSystem& fl = ship.flight;
    const flightStatus& st = fl.status();
    double drawn = 0.0;
    for (const electricalDevice& d : ship.power.devices())
        if (!d.isSource) drawn += d.power.real();
    check(drawn > 300.0 && drawn < 500.0, "at rest it draws only the console and the light: " + f(drawn, 0) + " W (the engine and gyroscope are idle)");
    check(st.engines == 1 && st.thrusters == 1 && st.gyroscopes == 1 && st.helms == 1, "the starter ship has an engine, thrusters, a gyroscope and a flight console");
    check(std::abs(st.mainThrust - 120000.0) < 1.0 && std::abs(st.thrusterThrust - 24000.0) < 1.0, "120 kN of engine, 24 kN of thrusters");
    check(std::abs(st.fuelKg - 4400.0) < 5.0, "4000 L of propellant at 1.1 kg/L: " + f(st.fuelKg) + " kg");
    check(st.mass > 20000.0 && st.mass < 60000.0, "its mass: " + f(st.mass / 1000.0) + " t");
    const double expectedDv = 9000.0 * std::log(st.mass / (st.mass - st.fuelKg));
    check(std::abs(st.deltaV - expectedDv) < 1.0 && st.deltaV > 500.0, "delta-v from the rocket equation: " + f(st.deltaV, 0) + " m/s");
    check(st.helmPowered, "the flight console has power");
    const vec2 facing = fl.directionToArea(fl.forwards());
    check(std::abs(facing.x) < 1e-6 && std::abs(facing.y + 1.0) < 1e-6, "it starts facing up the map");
    check(len(fl.position) > home.flight.radius() + fl.radius(), "clear of the station (" + f(len(fl.position), 0) + " m out)");
    check(fl.status().state == "holding at the target" && len(fl.velocity) < 0.01, "holding where it was made: " + fl.status().state);

    // ---- by hand: full thrust for 5 s ----
    fl.setManual(true);
    fl.controls.thrust = 1.0;
    const double mass0 = st.mass, fuel0 = st.fuelKg;
    const vec2 start = fl.position;
    for (int i = 0; i < 50; i++) sim.step();
    fl.controls.thrust = 0.0;
    const double a = 120000.0 / mass0;
    check(std::abs(len(fl.velocity) - a * 4.9) < a * 0.5 && fl.velocity.y < 0.0 && std::abs(fl.velocity.x) < 0.05 * len(fl.velocity),
        "5 s of full thrust: " + f(len(fl.velocity), 2) + " m/s up the map (a = " + f(a, 2) + " m/s2), " + f(fl.velocity.x, 3) +
        " m/s sideways, heading off by " + f(fl.heading - 3.14159265 / 2, 4) + " rad; engine torque " + f(fl.status().engineTorque / 1000.0) +
        " kN m vs gyroscopes " + f(fl.status().gyroTorque / 1000.0) + " kN m");
    const double burnt = fuel0 - fl.status().fuelKg;
    check(std::abs(burnt - 120000.0 / 9000.0 * 4.9) < 3.0, "it burnt " + f(burnt) + " kg of propellant (13.3 kg/s)");
    check(fl.position.y < start.y, "and moved up the map");
    // turning
    fl.controls.turn = 1.0;
    for (int i = 0; i < 20; i++) sim.step();
    const double spun = fl.spin;
    fl.controls.turn = 0.0;
    for (int i = 0; i < 60; i++) sim.step();
    check(spun > 0.05 && std::abs(fl.spin) < 0.01, "D turns it clockwise (" + f(spun, 3) + " rad/s); let go, the gyroscopes stop it (" + f(fl.spin, 4) + ")");

    // ---- the autopilot ----
    auto flyUntilArrived = [&](int _maxTicks) {
        for (int i = 0; i < _maxTicks; i++)
        {
            sim.step();
            if (fl.status().arrived)
                return i;
        }
        return -1;
    };
    // stop first
    fl.stopHere();
    int took = flyUntilArrived(3000);
    check(took >= 0 && len(fl.velocity) < shipTuning::arriveSpeed, "stop: " + f(len(fl.velocity), 2) + " m/s after " + f(took / 10.0) + " s");
    // a point 600 m to the side (it has to turn to burn, then turn round to brake)
    const vec2 side = fl.position + vec2(600.0, 0.0);
    fl.goTo(side);
    double closest = 1e9, overshoot = 0.0;
    took = -1;
    for (int i = 0; i < 6000; i++)
    {
        sim.step();
        closest = std::min(closest, len(fl.position - side));
        overshoot = std::max(overshoot, fl.position.x - side.x);
        if (fl.status().arrived) { took = i; break; }
    }
    check(took >= 0 && len(fl.position - side) < shipTuning::arriveRadius, "go to 600 m to the side: there in " + f(took / 10.0) + " s, " +
        f(len(fl.position - side), 2) + " m off, overshot by " + f(overshoot, 1) + " m");
    check(overshoot < 30.0, "without overshooting far");
    // and behind it
    const vec2 back = fl.position + fl.directionToArea(-fl.forwards()) * 300.0;
    fl.goTo(back);
    took = flyUntilArrived(6000);
    check(took >= 0 && len(fl.position - back) < shipTuning::arriveRadius, "go to 300 m behind it: there in " + f(took / 10.0) + " s");
    // hold against a push
    fl.holdHere();
    const vec2 held = fl.position;
    fl.velocity += vec2(1.5, 0.0);
    took = flyUntilArrived(3000);
    check(took >= 0 && len(fl.position - held) < shipTuning::arriveRadius, "hold: pushed off, it comes back (" + f(len(fl.position - held), 2) + " m off after " + f(took / 10.0) + " s)");
    check(home.flight.position.x == 0.0 && home.flight.position.y == 0.0 && !home.flight.canMove(), "the station keeps still");

    // ---- no power at the flight console: no orders ----
    vessel& dark = w.newShip(smallShip::layout);
    isometricLevel& deck = *dark.layout.getIsoLevel(0);
    deck.removeTopObjectFromTile(sf::Vector2f(10.f, 11.f));   // the generator
    for (int i = 0; i < 5; i++) sim.step();
    const vec2 before = dark.flight.position;
    dark.flight.goTo(before + vec2(0.0, -200.0));
    for (int i = 0; i < 100; i++) sim.step();
    check(!dark.flight.status().helmPowered && dark.flight.status().state == "the flight console has no power" && len(dark.flight.position - before) < 0.01,
        "no generator: the flight console is dark, it goes nowhere (" + dark.flight.status().state + ")");

    // ---- an electric drive: no fuel, thrust on power alone ----
    {
        vessel& volt = w.newShip(smallShip::layout);
        isometricLevel& d = *volt.layout.getIsoLevel(0);
        d.removeTopObjectFromTile(sf::Vector2f(18.f, 11.f));   // the main engine (kept on its front tile)
        const bool placed = put(d, 17, 10, "electricDrive");   // its power port faces the cable at 16,11
        for (int i = 0; i < 5; i++) sim.step();
        flightSystem& v = volt.flight;
        const flightStatus& vs = v.status();
        check(placed && vs.engines == 1 && std::abs(vs.mainThrust - 15000.0) < 1.0 && std::abs(vs.electricThrust - 15000.0) < 1.0 && std::isinf(vs.deltaV),
            "an electric drive in place of the engine: 15 kN, all electric, unlimited delta-v");
        v.setManual(true);
        v.controls.thrust = 1.0;
        const double fuelBefore = vs.fuelKg, massBefore = vs.mass;
        for (int i = 0; i < 50; i++) sim.step();
        v.controls.thrust = 0.0;
        const double a = 15000.0 / massBefore;
        check(std::abs(len(v.velocity) - a * 4.9) < a * 0.6 && std::abs(vs.fuelKg - fuelBefore) < 2.0,
            "5 s on power alone: " + f(len(v.velocity), 2) + " m/s (a = " + f(a, 3) + " m/s2), fuel in the tank changed by " + f(vs.fuelKg - fuelBefore, 3) + " kg");
        for (int i = 0; i < 3; i++) sim.step();   // it goes idle, then the network sees it
        double drawn = 0.0;
        for (const electricalDevice& dev : volt.power.devices())
            if (!dev.isSource && dev.type && dev.type->key == "electricDrive") drawn += dev.power.real();
        check(drawn < 1.0, "idle again, it draws nothing (" + f(drawn, 1) + " W)");
        // and the loader: an engine with no fuel and no power is refused
        tileTypeInfo read;
        const std::vector<content::message> problems = content::readItemText("[item.weird]\nname = \"Weird\"\nart = \"tiles/frame.png\"\nengine = { newtons = 1000 }\n", "weird", "", read);
        bool saysPower = false;
        for (const content::message& m : problems) saysPower = saysPower || (m.error && m.text.find("electrical.load") != std::string::npos);
        check(saysPower, "an engine with no fuel and no power load: the loader asks for electrical.load");
    }

    // ---- saving and loading ----
    gameManager files;
    fl.goTo(fl.position + vec2(1000.0, 0.0));
    for (int i = 0; i < 30; i++) sim.step();
    const vec2 savedPosition = fl.position, savedVelocity = fl.velocity, savedTarget = fl.target;
    const double savedHeading = fl.heading;
    worldFiles::save(w, files);
    check(fs::exists("shipTestStation.world") && fs::exists("ships/Ship_1/0.level") && fs::exists("ships/Ship_2/0.level") && fs::exists("ships/Ship_3/0.level"), "saved: the .world file and the three ships' decks");
    w.newShip(smallShip::layout);   // something to be undone by the load
    const bool loaded = worldFiles::load(w, files, tm);
    check(loaded && w.count() == 4, "loaded: the station and the three saved ships (" + std::to_string(w.count()) + " vessels)");
    check(w.at(3).flight.status().engines == 1 && std::abs(w.at(3).flight.status().electricThrust - 15000.0) < 1.0, "Ship 3 still has its electric drive");
    vessel& again = w.at(1);
    const flightSystem& g = again.flight;
    again.flight.update();
    check(again.name == "Ship 1" && len(g.position - savedPosition) < 1e-6 && len(g.velocity - savedVelocity) < 1e-6 && std::abs(g.heading - savedHeading) < 1e-9 &&
        g.order == flightOrder::goTo && len(g.target - savedTarget) < 1e-6, "Ship 1 is where it was, moving as it was, still going where it was told");
    check(g.status().engines == 1 && g.status().helms == 1 && g.status().thrusters == 1, "with its decks: engine, console and thrusters");
    for (int i = 0; i < 5; i++) sim.step();
    check(g.status().fuelKg < 4400.0 && g.status().fuelKg > 3000.0,
        "its tank as it was (" + f(g.status().fuelKg) + " kg)");

    // ---- docking ----
    {
        simulationManager sim2;
        world w2(tm, sim2);
        vessel& port = w2.add("dockStation", false);
        decks::startingStation(port.layout);
        isometricLevel& d0 = *port.layout.getIsoLevel(0);
        // a jetty on the room's right (30-33, 24): ships dock at its far end, 33,24, face LR. a propellant depot on frames
        // above it, piped to the jetty's liquid port (its hull end's upper right face, onto 30,23)
        check(put(d0, 31, 24, "dockingJetty"), "a docking jetty beside the station's room");
        for (const sf::Vector2i at : { sf::Vector2i(30, 22), sf::Vector2i(30, 23), sf::Vector2i(31, 22), sf::Vector2i(32, 22), sf::Vector2i(31, 23), sf::Vector2i(32, 23) })
            put(d0, at.x, at.y, "frame");
        const bool piped = put(d0, 30, 22, "pipe") && put(d0, 30, 23, "pipe") && put(d0, 31, 22, "propellantTank");
        check(piped, "and a propellant tank on frames, piped to the jetty");
        tileObject* jetty = nullptr;
        for (tileObject* o : at(d0, 33, 24).allObjects()) if (o->tileTextureKey == "dockingJetty") jetty = &o->machine();
        check(jetty && storage::put(*jetty, *findMaterial("iron"), 500.0) > 499.0, "500 kg of iron in the jetty's hold");
        const std::vector<dockPoint>& stationDocks = w2.docksOf(port);
        check(stationDocks.size() == 1 && stationDocks[0].tile == sf::Vector2i(33, 24) && stationDocks[0].face == 3, "the station's dock: the jetty's far end, 33,24, facing LR");

        vessel& s1 = w2.newShip(smallShip::layout);
        const std::vector<dockPoint>& shipDocks = w2.docksOf(s1);
        check(shipDocks.size() == 1 && shipDocks[0].tile == sf::Vector2i(7, 11) && shipDocks[0].face == 0, "the starter ship's collar: its nose, 7,11, facing UL");
        std::vector<world::dockChoice> choices = w2.dockChoices(s1);
        check(choices.size() == 1 && choices[0].usable, "it can use the jetty: " + (choices.empty() ? std::string("none") : choices[0].label));
        for (int i = 0; i < 10; i++) sim2.step();
        std::string why;
        check(w2.startDocking(s1, choices[0].dock, &why), "Dock: " + why);
        flightSystem& sf1 = s1.flight;
        int took = -1;
        std::string lastState;
        for (int i = 0; i < 8000; i++)
        {
            sim2.step();
            lastState = sf1.status().state;
            if (w2.linkOf(s1) && w2.linkOf(s1)->docked) { took = i; break; }
        }
        dockLink* link = w2.linkOf(s1);
        check(took >= 0 && link && link->docked && sf1.docked, "docked by the autopilot after " + f(took / 10.0) + " s (" + lastState + ")");
        check(link && link->offset == sf::Vector2i(34, 24) - sf::Vector2i(7, 11) && link->deckOffset == 0 && std::abs(sf1.heading) < 1e-9,
            "square to the station, its collar on the tile across the jetty's end (34,24)");
        const std::vector<besideVessel> besides = w2.beside(port);
        check(besides.size() == 1 && besides[0].other == &s1 && besides[0].offset == link->offset, "drawn beside the station");
        // cargo: the jetty's iron to the ship's crate
        link->cargo = 1;
        for (int i = 0; i < 300; i++) sim2.step();
        tileObject* crate = nullptr;
        for (tileObject* o : at(*s1.layout.getIsoLevel(0), 8, 12).allObjects()) if (o->tileTextureKey == "crate") crate = o;
        check(crate && std::abs(storage::amountOf(*crate, "iron") - 500.0) < 1.0 && storage::amountOf(*jetty, "iron") < 1.0,
            "cargo to the ship: the 500 kg of iron is in its crate (" + f(crate ? storage::amountOf(*crate, "iron") : -1.0) + " kg)");
        link->cargo = -1;
        for (int i = 0; i < 300; i++) sim2.step();
        check(crate && storage::amountOf(*crate, "iron") < 1.0 && std::abs(storage::amountOf(*jetty, "iron") - 500.0) < 1.0, "and back to the station");
        link->cargo = 0;
        // fuel: the station's propellant into the ship's tank (it burnt some flying in)
        const double shipFuel = sf1.status().fuelKg;
        link->liquid = 1;
        for (int i = 0; i < 200; i++) sim2.step();
        const double gained = sf1.status().fuelKg - shipFuel;
        check(gained > 1.0 && std::abs(link->liquidRate) < 1e-9 + 20.0, "fuel to the ship: " + f(gained) + " kg in (it was down " + f(4400.0 - shipFuel) + " kg)");
        check(sf1.status().fuelKg > 4399.0 || std::abs(link->liquidRate) > 0.0, "until its tank is full (" + f(sf1.status().fuelKg) + " kg, " + link->liquidNote + ")");
        link->liquid = 0;
        // a second ship: the dock is taken
        vessel& s2 = w2.newShip(smallShip::layout);
        choices = w2.dockChoices(s2);
        check(choices.size() == 1 && !choices[0].usable && choices[0].whyNot.find("taken") != std::string::npos, "a second ship: " + (choices.empty() ? std::string("") : choices[0].whyNot));
        // its collar turned the wrong way: it can't use a free dock either
        isometricLevel& s2deck = *s2.layout.getIsoLevel(0);
        s2deck.removeTopObjectFromTile(sf::Vector2f(7.f, 11.f));
        put(s2deck, 7, 11, "dockingCollar");   // unturned: facing LR
        w2.undock(s1);
        choices = w2.dockChoices(s2);
        check(choices.size() == 1 && !choices[0].usable && choices[0].whyNot.find("face UL") != std::string::npos, "a collar facing LR: " + (choices.empty() ? std::string("") : choices[0].whyNot));
        // undocked, it backs out
        for (int i = 0; i < 1500; i++) sim2.step();
        check(!sf1.docked && !w2.linkOf(s1) && len(sf1.position - (sf1.berth + sf1.berthOutwards * shipTuning::dockStandoff)) < shipTuning::arriveRadius,
            "undocked, it backs out to the stand-off point (" + sf1.status().state + ")");
        // docked again by hand, and saved
        sf1.position = sf1.berth + vec2(0.5, 0.0);
        sf1.velocity = vec2(0.0, 0.0);
        sf1.heading = 0.01;
        check(w2.dockNow(s1, w2.docksOf(port)[0], &why), "Dock now, close and square enough: " + why);
        w2.linkOf(s1)->liquid = -1;
        sf1.position = vec2(1e6, 1e6);   // the save must put it back by its dock, not here
        sim2.step();
        gameManager files2;
        worldFiles::save(w2, files2);
        check(worldFiles::load(w2, files2, tm) && w2.count() == 3, "saved and loaded");
        vessel& again = w2.at(1);
        dockLink* back = w2.linkOf(again);
        check(back && back->docked && back->liquid == -1 && again.flight.docked && len(again.flight.position) < 1000.0, "Ship 1 is back on its dock, fuel still going to the station");
    }

    std::cout << (failures ? "FAILURES: " + std::to_string(failures) : "ALL PASSED, failures=0") << std::endl;
    return failures ? 1 : 0;
}
