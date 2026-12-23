// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from)
// flying by hand from the flight console (helm.h): who can take the helm, what each key does, what the autopilot was doing
// going on until a key is pressed, and the ship coming to a stop when it is let go of
#include <SFML/Graphics.hpp>
#include <cmath>
#include <filesystem>
#include <iostream>
#include "small_ship.h"
#include "content.h"
#include "decks.h"
#include "helm.h"
#include "player.h"
#include "tileCatalogue.h"
#include "world.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}
static double size(vec2 _v) { return std::hypot(_v.x, _v.y); }

int main()
{
    std::filesystem::current_path(SB_GAME_DIR);
    textureManager tm;
    content::load("content");
    content::loadArt(tm);
    simulationManager sim;
    world w(tm, sim);
    vessel& home = w.add("Test_Port", false);
    decks::startingStation(home.layout);
    w.placeOnGrid(home, { 0, 0 }, 0);
    vessel& ship = w.newShip(smallShip::layout);
    for (int i = 0; i < 30; i++) sim.step();
    if (ship.onGrid) w.leaveGrid(ship);
    flightSystem& f = ship.flight;
    f.position = home.flight.position + vec2(400.0, 0.0);
    f.holdHere();

    // the console, and a tile next to it to stand on
    const isometricLevel& deck = *ship.layout.getIsoLevel(0.f);
    sf::Vector2i console, stand, away;
    for (int y = 1; y <= int(deck.getSizeH()); y++)
        for (int x = 1; x <= int(deck.getSizeW()); x++)
            deck.levelTiles[size_t(deck.coords2TileIndex(x, y))].forEachObject([&](tileObject* _o) { if (_o->type && _o->type->helm) console = { x, y }; });
    walking::ground under(deck);
    for (int y = 1; y <= int(deck.getSizeH()); y++)
        for (int x = 1; x <= int(deck.getSizeW()); x++)
            if (walking::walkable(under, { x, y }))
                (std::max(std::abs(x - console.x), std::abs(y - console.y)) <= 1 ? stand : away) = { x, y };
    check(console.x > 0 && stand.x > 0 && away.x > 0, "the starter ship has a console that can be stood at");

    player you;
    you.placed = true;
    you.vessel = w.numberOf(ship);
    you.position = sf::Vector2f(away);
    helmControl helm;
    std::string why;
    check(!helm.take(w, you, &why) && !why.empty() && !helm.held(), "not from across the cabin");
    you.position = sf::Vector2f(stand);
    ship.owned = false;
    check(!helm.take(w, you), "nor someone else's ship");
    ship.owned = true;
    f.goTo(f.position + vec2(300.0, 0.0));
    check(helm.take(w, you) && helm.held(), "next to the console it is taken");

    // ---- the autopilot goes on until a flying key ----
    manualControls none, e, forwards, turn, back;
    e.slide = 1.0;
    forwards.thrust = 1.0;
    turn.turn = 1.0;
    back.back = 1.0;
    helm.update(w, you, e);
    check(!f.manual && f.order == flightOrder::goTo, "the E that took it isn't a slide");
    helm.update(w, you, none);
    check(!f.manual && f.order == flightOrder::goTo, "the autopilot goes on while no key is down");
    f.velocity = vec2(0.0, 0.0);
    f.spin = 0.0;
    helm.update(w, you, forwards);
    check(f.manual, "a flying key takes over");
    helm.update(w, you, none);
    auto run = [&](const manualControls& _keys, int _ticks) { for (int i = 0; i < _ticks; i++) { helm.update(w, you, _keys); sim.step(); } };
    const vec2 nose = f.directionToArea(f.forwards());
    run(forwards, 20);
    const double fast = f.velocity.x * nose.x + f.velocity.y * nose.y;
    check(fast > 0.1, "W: forwards along its nose");
    run(none, 10);
    check(std::abs(size(f.velocity) - fast) < 0.2, "no key: it coasts");
    run(back, 20);
    check(f.velocity.x * nose.x + f.velocity.y * nose.y < fast, "S: slower");
    const double before = f.heading;
    run(turn, 10);
    check(std::remainder(f.heading - before, 6.283185307) > 0.0, "D: it turns clockwise");
    e.slide = 1.0;
    const vec2 was = f.velocity;
    run(e, 10);
    check(size(f.velocity - was) > 0.001, "E: it slides, now that E was let up");

    // ---- each key shows: a tap turns it to the next of the eight headings, held it goes on round ----
    const double eighth = 3.14159265358979 / 4.0;
    manualControls left;
    left.turn = -1.0;
    f.heading = f.spin = 0.0;
    f.setManual(false);
    f.setManual(true);
    helm.update(w, you, turn);
    helm.update(w, you, none);   // (let go before the ship's next move)
    run(none, 50);
    check(std::abs(std::remainder(f.heading - eighth, 8.0 * eighth)) < 0.03 && std::abs(f.spin) < 0.02, "a tap of D: an eighth clockwise, and it stays there: " + std::to_string(f.heading / eighth));
    helm.update(w, you, left);
    helm.update(w, you, none);
    run(none, 50);
    check(std::abs(std::remainder(f.heading, 8.0 * eighth)) < 0.03, "a tap of A: back again");
    run(turn, 15);
    check(std::remainder(f.heading, 8.0 * eighth) > eighth * 0.5, "D held a second and a half: it is seen to turn");
    run(turn, 60);
    check(f.spin < 1.0, "held on, it turns no faster than it can be steered");
    run(none, 60);
    check(std::abs(std::remainder(f.heading, eighth)) < 0.03 && std::abs(f.spin) < 0.02, "let go of, it stops at one of the eight");
    f.velocity = vec2(0.0, 0.0);
    run(back, 20);
    check(size(f.velocity) > 1.0, "S for two seconds: over 1 m/s back: " + std::to_string(size(f.velocity)));
    check(helm.notAnswering().empty(), "nothing to complain of");
    // a broken gyroscope: it says so
    tileObject* gyro = nullptr;
    isometricLevel& own = *ship.layout.getIsoLevel(0.f);
    for (const int i : own.builtTiles())
        own.levelTiles[size_t(i)].forEachObject([&](tileObject* _o) { if (_o->type && _o->type->gyroTorque > 0.0) gyro = _o; });
    own.setDamage(gyro, 1.0);
    run(turn, 8);
    check(!helm.notAnswering().empty(), "a broken gyroscope: " + helm.notAnswering());
    own.setDamage(gyro, 0.0);
    run(none, 30);

    // ---- let go: it stops ----
    helm.letGo(w);
    check(!helm.held() && !f.manual && f.order == flightOrder::stop, "let go of, the autopilot stops it");
    for (int i = 0; i < 1500 && size(f.velocity) > 0.3; i++) sim.step();
    check(size(f.velocity) <= 0.3, "and it does stop");
    helm.take(w, you);
    f.goTo(f.position + vec2(50.0, 0.0));
    helm.letGo(w);
    check(f.order == flightOrder::goTo, "let go of with the autopilot flying, that goes on");
    helm.take(w, you);
    helm.update(w, you, forwards);
    you.position = sf::Vector2f(away);
    check(!helm.update(w, you, forwards) && !helm.held() && !f.manual, "away from the console it is let go of");
    you.position = sf::Vector2f(stand);

    // ---- a trip to another region, and docking, called off by a key ----
    const int far = w.addTestRegion(5);
    helm.take(w, you);
    if (w.travelTo(ship, far, &why))
    {
        helm.update(w, you, none);
        check(ship.travel.phase == 1, "a trip goes on at the helm");
        helm.update(w, you, forwards);
        sim.step();
        check(ship.travel.phase == 0 && f.manual, "and a key calls it off");
    }
    else
        check(false, "it can travel: " + why);

    // ---- parked: a key does nothing until it leaves ----
    f.setManual(false);
    f.velocity = vec2(0.0, 0.0);
    f.heading = f.spin = 0.0;
    helm.parkHere(w);
    check(ship.parking && !f.manual, "Park here hands it to the autopilot");
    for (int i = 0; i < 3000 && !ship.onGrid; i++) { helm.update(w, you, none); sim.step(); }
    check(ship.onGrid && helm.held(), "it parks, the helm still held");
    helm.update(w, you, forwards);
    check(ship.onGrid && !f.manual && !helm.lastNote().empty(), "parked, the keys only say so");
    helm.leaveDock(w);
    helm.update(w, you, forwards);
    check(!ship.onGrid && f.manual, "it leaves, and flies");
    helm.dockAtNearest(w);
    check(!helm.lastNote().empty(), "no dock that near: it says so");
    std::cout << (failures ? std::to_string(failures) + " FAILED" : std::string("all passed")) << "\n";
    return failures ? 1 : 0;
}
