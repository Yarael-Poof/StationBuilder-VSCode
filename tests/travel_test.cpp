// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// travel between regions: a new game's regions (charted, unexplored, the nearest with asteroids); the quote (time and fuel by distance and
// mass) and what stops a ship going (docked, its fuel); flying to the edge, paying its fuel there, transit (in no
// region, still ticking), its nose coming round to its course and the screen drawing it so, saved and loaded mid-transit, arriving on the far edge facing in (the region waking up, the
// player aboard with it, the region made as it arrives); the debug jump (at once, free); calling it off; a test region
#include <iostream>
#include <filesystem>
#include <cmath>
#include <algorithm>
#include "small_ship.h"
#include "gameManager.h"
#include "tileCatalogue.h"
#include "content.h"
#include "decks.h"
#include "simulation.h"
#include "world.h"
#include "player.h"
#include "shipView.h"
#include "turning.h"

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

// a whole trip, tick by tick: the most its heading, its spin and its speed change from one tick to the next
struct tripLook { double turned = 0.0, spun = 0.0, jolt = 0.0, fastest = 0.0, offAtEdge = 0.0, offAtEnd = 0.0, leftAt = 0.0, endedAt = 0.0; bool arrived = false; };
static tripLook tripOf(world& _w, simulationManager& _sim, vessel& _ship, int _to)
{
    tripLook look;
    const vec2 course = _w.regionAt(_to).sector - _w.regionAt(_ship.region).sector;
    auto off = [&]() {
        const vec2 nose = _ship.flight.directionToArea(_ship.flight.forwards());
        return std::acos(std::clamp((nose.x * course.x + nose.y * course.y) / (len(nose) * len(course)), -1.0, 1.0)) * 180.0 / 3.14159265358979;
    };
    if (!_w.travelTo(_ship, _to))
        return look;
    for (int i = 0; i < 12000 && _ship.travel.phase != 0; i++)
    {
        const double heading = _ship.flight.heading, spin = _ship.flight.spin;
        const vec2 velocity = _ship.flight.velocity;
        const int phase = _ship.travel.phase;
        _sim.step();
        const flightSystem& f = _ship.flight;
        look.turned = std::max(look.turned, std::abs(std::remainder(f.heading - heading, 2.0 * 3.14159265358979)));
        look.spun = std::max(look.spun, std::abs(f.spin - spin));
        look.jolt = std::max(look.jolt, len(f.velocity - velocity));
        if (phase == 1 && _ship.travel.phase == 2) { look.offAtEdge = off(); look.leftAt = len(velocity); }
        if (phase == 2 && _ship.travel.phase == 2) look.fastest = std::max(look.fastest, len(f.velocity));
        if (phase == 2 && _ship.travel.phase == 0) { look.offAtEnd = off(); look.endedAt = len(velocity); look.arrived = _ship.region == _to; }
    }
    return look;
}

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

    // the ship points the way it is going, on the screen too
    const vec2 course = w.regionAt(field).sector - w.regionAt(0).sector;
    auto offCourse = [&](const vec2& _course) {
        const vec2 nose = ship.flight.directionToArea(ship.flight.forwards());
        return std::acos(std::clamp((nose.x * _course.x + nose.y * _course.y) / len(_course), -1.0, 1.0)) * 180.0 / 3.14159265358979;
    };
    const double atEdge = offCourse(course);
    int swinging = 0;
    while (offCourse(course) > 0.5 && ship.travel.phase == 2 && swinging < 300) { sim.step(); swinging++; }
    for (int i = 0; i < 40 && ship.travel.phase == 2; i++) sim.step();
    check(ship.travel.phase == 2 && offCourse(course) < 0.01 && ship.flight.spin == 0.0, "its nose is on its course " + f(swinging * 0.1) + " s into the transit (" + f(atEdge, 0) + " degrees off at the edge)");
    const double steady = ship.flight.heading;
    const vec2 going = ship.flight.velocity;
    bool drawnSo = shipView::turns(ship);
    for (int h = 0; h < 8; h++)
    {
        ship.flight.heading = h * 3.14159265358979 / 4.0;
        ship.flight.velocity = ship.flight.directionToArea(ship.flight.forwards()) * len(going);
        shipView::attitude at;
        at.update(ship, false, 0.f, true);
        // (its nose as its deck is drawn, against the way the stars say it goes)
        const vec2 own = ship.flight.forwards();
        const sf::Vector2f nose = turning::turned(sf::Vector2f(float(own.x), float(own.y)), at.heading);
        const sf::Vector2f shown((nose.x - nose.y) * 32.f, (nose.x + nose.y) * 16.f), way = shipView::motionOf(ship, at.lean).way;
        drawnSo = drawnSo && at.heading == h && (shown.x * way.x + shown.y * way.y) / (std::hypot(shown.x, shown.y) * std::hypot(way.x, way.y)) > 0.999f;
    }
    check(drawnSo, "in transit it is drawn turned to its heading, at each of the eight: the stars go straight back past it");
    ship.flight.heading = steady;
    ship.flight.velocity = going;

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

    // smooth from end to end: a small ship, then the starter ship
    {
        simulationManager sim2;
        world w2(tm, sim2);
        vessel& home2 = w2.add("travelTest2", false);
        decks::derelictStation(home2.layout);
        w2.startingRegions(12345);
        for (const bool small : { true, false })
        {
            vessel& s = small ? w2.newShip(smallShip::layout) : w2.newShip();
            for (int i = 0; i < 10; i++) sim2.step();
            const tripLook l = tripOf(w2, sim2, s, 1);
            const std::string which = small ? "the small ship" : "the starter ship";
            check(l.arrived && l.offAtEdge < 25.0 && l.leftAt > 5.0, which + " leaves nose first and moving: " + f(l.offAtEdge) + " degrees off its course, " + f(l.leftAt) + " m/s");
            check(l.turned < 0.13 && l.spun < 0.25, which + " never snaps round: " + f(l.turned * 180.0 / 3.14159265358979) + " degrees in a tick at most (its spin by " + f(l.spun, 2) + " rad/s)");
            check(l.jolt < 4.0 && l.fastest > travelTuning::cruise * 0.95 && l.endedAt < 1.0, which + " speeds up to " + f(l.fastest, 0) + " m/s and slows to " + f(l.endedAt, 2) + ", " + f(l.jolt, 2) + " m/s in a tick at most");
            check(l.offAtEnd < 0.5, which + " arrives facing the way it flew");
        }
    }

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
