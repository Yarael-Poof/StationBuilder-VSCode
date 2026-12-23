// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// travel between regions: a new game's regions (charted, unexplored, the nearest with asteroids); the quote (time and fuel by distance and
// mass) and what stops a ship going (docked, its fuel); flying to the edge, paying its fuel there, transit (in no
// region, still ticking), saved and loaded mid-transit, arriving on the far edge facing in (the region waking up, the
// player aboard with it, the region made as it arrives); the debug jump (at once, free); calling it off; a test region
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
#include "player.h"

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
static const std::string cases = SB_WORK_DIR "/travel_cases";
static textureManager tm;

static vessel* named(world& _w, const std::string& _name)
{
    for (int i = 0; i < _w.count(); i++)
        if (_w.at(i).name == _name)
            return &_w.at(i);
    return nullptr;
}

int main()
{
    fs::current_path(game);
    content::loadArt(tm);
    simulationManager sim;
    world w(tm, sim);
    vessel& home = w.add("travelTest", false);
    decks::derelictStation(home.layout);
    w.startingRegions(12345);
    const int field = 1;
    const std::string fieldName = w.regionAt(field).name;
    const regionKindInfo* fieldKind = findRegionKind(w.regionAt(field).kind);
    check(w.regionCount() == 1 + regionTuning::startingCount && fieldKind && fieldKind->asteroidsMax > 0 && !w.regionAt(field).generated &&
        w.bodiesIn(field).empty() && !w.regionAt(field).active, "a new game: home, and " + std::to_string(regionTuning::startingCount) +
        " regions charted; the nearest, " + fieldName + " (" + (fieldKind ? fieldKind->name : "?") + "), unexplored: nothing in it yet");
    check(w.distanceBetween(0, field) >= regionTuning::nearestMm && w.distanceBetween(0, field) <= regionTuning::nearestMm + 12.0,
        fieldName + " is " + f(w.distanceBetween(0, field)) + " Mm from home");

    vessel& ship = w.newShip(smallShip::layout);
    const std::string shipName = ship.name;
    for (int i = 0; i < 10; i++) sim.step();
    const world::travelQuote q = w.quoteTravel(ship, field);
    const double tonnes = ship.flight.status().mass / 1000.0;
    check(q.possible && std::abs(q.seconds - q.distance * travelTuning::secondsPerMm) < 1e-9 &&
        std::abs(q.fuelKg - tonnes * q.distance * travelTuning::fuelPerTonneMm) < 1e-6,
        "the quote: " + f(q.seconds, 0) + " s in transit, " + f(q.fuelKg, 0) + " kg of fuel for " + f(tonnes) + " t (it has " +
        f(ship.flight.status().fuelKg, 0) + " kg)");
    check(!w.quoteTravel(ship, 0).possible && !w.quoteTravel(home, field).possible, "not to where it is; not the station");

    // going: to the edge, then in transit
    std::string why;
    check(w.travelTo(ship, field, &why) && ship.travel.phase == 1 && ship.flight.order == flightOrder::goTo, "Travel: it flies to the edge (" + why + ")");
    // (its fuel just before the tick it goes in: what it pays at the edge, apart from that last tick's engines)
    double fuelBefore = ship.flight.status().fuelKg;
    int steps = 0;
    while (ship.travel.phase == 1 && steps < 3000) { fuelBefore = ship.flight.status().fuelKg; sim.step(); steps++; }
    check(ship.travel.phase == 2 && ship.region == -1 && ship.ticking && ship.flight.docked, "at the edge after " + f(steps * 0.1, 0) + " s: in transit, in no region, still ticking");
    sim.step();
    const double paid = fuelBefore - ship.flight.status().fuelKg;
    check(paid >= q.fuelKg - 1.0 && paid < q.fuelKg + 25.0, "it paid " + f(paid, 0) + " kg of fuel at the edge (quoted " + f(q.fuelKg, 0) + ")");
    check(w.regionAt(0).active && !w.regionAt(field).active && !w.regionAt(field).generated, "home still ticks (the station); " + fieldName + " still frozen, still unexplored");
    w.character.placed = true;
    w.character.vessel = w.numberOf(ship);
    w.character.position = { 10.f, 11.f };
    w.updateActive();

    // saved and loaded mid-transit
    fs::create_directories(cases);
    fs::current_path(cases);
    gameManager files;
    const double leftSaved = ship.travel.secondsLeft;
    worldFiles::save(w, files);
    check(worldFiles::load(w, files, tm), "saved and loaded mid-transit");
    vessel* again = named(w, shipName);
    check(again && again->region == -1 && again->travel.phase == 2 && std::abs(again->travel.secondsLeft - leftSaved) < 1e-6 &&
        again->travel.to == w.regionNamed(fieldName) && again->ticking && !w.regionAt(w.regionNamed(fieldName)).generated, "still in transit, " + f(leftSaved, 0) + " s left; its destination still unexplored");
    check(w.character.vessel == w.numberOf(*again), "the player still aboard");
    fs::current_path(game);

    // arriving
    steps = 0;
    while (again->travel.phase == 2 && steps < 4000) { sim.step(); steps++; }
    const int fieldAgain = w.regionNamed(fieldName);
    const region& there = w.regionAt(fieldAgain);
    const vec2 in = there.middle - again->flight.position;
    const vec2 facing = again->flight.directionToArea(again->flight.forwards());
    check(again->region == fieldAgain && again->travel.phase == 0 && !again->flight.docked, "arrived after " + f(steps * 0.1, 0) + " s");
    int asteroidsThere = 0;
    for (int i : w.bodiesIn(fieldAgain)) asteroidsThere += w.at(i).kind == bodyKind::asteroid;
    check(w.regionAt(fieldAgain).generated && asteroidsThere >= fieldKind->asteroidsMin && asteroidsThere <= fieldKind->asteroidsMax,
        "made as it arrived: " + std::to_string(asteroidsThere) + " asteroids (its kind: " + std::to_string(fieldKind->asteroidsMin) + "-" + std::to_string(fieldKind->asteroidsMax) + ")");
    check(std::abs(len(again->flight.position - there.middle) - (there.radius - travelTuning::edgeMargin)) < 1.0 &&
        (in.x * facing.x + in.y * facing.y) / len(in) > 0.99, "on the edge, facing in");
    check(w.regionAt(fieldAgain).active && w.at(w.bodiesIn(fieldAgain)[0]).ticking && w.regionAt(0).active,
        fieldName + " ticks now (the ship and the player are there); home still does");

    // the debug jump: at once, free
    for (int i = 0; i < 5; i++) sim.step();
    const double fuelThere = again->flight.status().fuelKg;
    w.jumpTo(*again, 0);
    sim.step();
    check(again->region == 0 && again->travel.phase == 0 && std::abs(again->flight.status().fuelKg - fuelThere) < 1e-6,
        "jumped home at once, no fuel spent");
    w.character.vessel = 0;
    w.updateActive();
    check(!w.regionAt(fieldAgain).active, fieldName + " frozen again, nothing of the player's left there");

    // calling it off: by its button, and by another order
    check(w.travelTo(*again, fieldAgain) && again->travel.phase == 1, "sent again");
    w.cancelTravel(*again);
    check(again->travel.phase == 0 && again->travel.note == "called off" && again->flight.order == flightOrder::hold, "called off: it holds where it is");
    w.travelTo(*again, fieldAgain);
    again->flight.goTo(again->flight.position + vec2(50.0, 0.0));
    sim.step();
    check(again->travel.phase == 0, "another order calls it off too");

    // short of fuel
    again->flight.burnFuel(1e9);
    sim.step();
    const world::travelQuote dry = w.quoteTravel(*again, fieldAgain);
    check(!dry.possible && dry.whyNot.find("not enough fuel") != std::string::npos, "with its tanks empty: refused (" + dry.whyNot + ")");

    // a test region
    const int test = w.addTestRegion(99);
    const double d = w.distanceBetween(0, test);
    check(test == w.regionCount() - 1 && d >= 20.0 && d <= 60.0 && w.bodiesIn(test).empty() && !w.regionAt(test).generated && findRegionKind(w.regionAt(test).kind),
        "a test region: " + w.regionAt(test).name + ", a content kind, unexplored, " + f(d) + " Mm out");
    w.jumpTo(*again, test);
    check(again->region == test && w.regionAt(test).generated, "jumped there: made as it arrived, " + std::to_string(w.bodiesIn(test).size() - 1) + " bodies besides the ship");

    std::cout << (failures == 0 ? "ALL PASSED" : "SOME FAILED") << ", failures=" << failures << std::endl;
    return failures == 0 ? 0 : 1;
}
