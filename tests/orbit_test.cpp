// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files it writes
// orbit (world.h, orbitPlan): a ship arrives in orbit round a planet, comes down and lands, goes up again and travels on from
// there; what is refused meanwhile; saving; and where the planet is on the screen all the way (planetView.h)
#include <SFML/Graphics.hpp>
#include <cmath>
#include <filesystem>
#include <iostream>
#include "small_ship.h"
#include "content.h"
#include "decks.h"
#include "gameManager.h"
#include "planetView.h"
#include "shipView.h"
#include "surroundings.h"
#include "world.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}

int main()
{
    std::filesystem::current_path(SB_GAME_DIR);
    textureManager tm;
    content::load("content");
    content::loadArt(tm);
    simulationManager sim;
    world w(tm, sim);
    vessel& home = w.add("orbitTest", false);
    decks::startingStation(home.layout);
    w.placeOnGrid(home, { 0, 0 }, 0);
    vessel* ship = &w.newShip(smallShip::layout);
    for (int i = 0; i < 5; i++) sim.step();
    const regionKindInfo* dusty = findRegionKind("dusty_moon");
    if (!dusty) { std::cout << "no dusty_moon in the content\n"; return 1; }
    const int moon = w.addRegionOfKind(*dusty, 4242, vec2(3.0, 0.0));
    std::string why;

    check(!w.planetIn(0) && w.planetIn(moon) && !w.surfaceOf(moon), "a landing site's region has a planet, before its site is made; home has none");
    const bool nowhere = !w.goToOrbit(*ship, &why);
    check(nowhere && ship->orbit.phase == orbitPhase::none, "no orbit where there is no planet (" + why + ")");

    // ---- there, by travelling ----
    check(w.travelTo(*ship, moon, &why), "sent to the moon");
    int steps = 0;
    bool sighted = false, always = true;
    double away = 2.0;
    while (ship->region != moon && steps++ < 40000)
    {
        sim.step();
        if (ship->region < 0)
        {
            const planetView::look l = planetView::lookOf(w, *ship, 0.0);
            if (sighted) always = always && l.on && l.away < away;
            if (l.on) { sighted = true; away = l.away; }
        }
    }
    check(ship->region == moon && ship->orbiting() && ship->aloft() && ship->travel.phase == 0, "it arrives in orbit");
    check(sighted && always && away < 0.05, "the planet came in sight before that, and grew all the way");
    const vessel* site = w.surfaceOf(moon);
    check(site != nullptr, "its landing site is made");
    if (!site) return 1;

    // ---- in orbit ----
    const double fuel = ship->flight.status().fuelKg;
    const vec2 there = ship->flight.position;
    for (int i = 0; i < 200; i++) sim.step();
    check(ship->orbiting() && ship->flight.position.x == there.x && ship->flight.position.y == there.y && std::abs(ship->flight.status().fuelKg - fuel) < 1e-3,
        "it stays there, and burns nothing (" + std::to_string(fuel - ship->flight.status().fuelKg) + " kg)");
    const bool already = !w.goToOrbit(*ship, &why);
    check(already, "already there (" + why + ")");
    check(shipView::inSpace(w, *ship), "stars round it");
    {
        sf::View view(ship->layout.getIsoLevel(0.f)->tileCentreWorld({ 8.f, 8.f }), { 1600.f, 900.f });
        const auto about = surroundings::around(w, *ship, 0, true, true, true, view, 0.0);
        check(about.together.empty() && about.apart.empty(), "and nothing of the site is drawn as it is");
    }

    // ---- down ----
    check(w.parkHere(*ship, &why) && ship->orbit.phase == orbitPhase::down, "told to land: on its way down");
    const bool busy = !w.parkHere(*ship, &why) && !w.goToOrbit(*ship, &why);
    check(busy, "it finishes that first (" + why + ")");
    // the planet on the screen: it grows steadily, with no jump anywhere on the way, into the site at its own size
    planetView::painter planets;
    const sf::Vector2u window(1600, 900);
    auto placeNow = [&]() {
        const auto m = ship->flight.centreOnGrid();
        const sf::View view(ship->layout.getIsoLevel(0.f)->tileCentreWorld(sf::Vector2f(float(m.x), float(m.y))), { 1600.f, 900.f });
        return planets.placeOf(w, *ship, 0, planetView::lookOf(w, *ship, 0.0), view, window, 0.0);
    };
    planetView::place last = placeNow();
    const float first = last.scale;
    float biggest = 1.f, furthest = 0.f;
    bool grows = true, shown = false, showsOnce = true;
    steps = 0;
    while (ship->aloft() && steps++ < 1000)
    {
        sim.step();
        const planetView::place now = placeNow();
        grows = grows && now.scale >= last.scale && now.scale <= 1.f;
        biggest = std::max(biggest, now.scale / last.scale);
        furthest = std::max(furthest, std::hypot(now.site.x - last.site.x, now.site.y - last.site.y));
        const bool shows = planetView::groundShows(*ship, 0.0);
        showsOnce = showsOnce && (shows || !shown);
        shown = shows;
        last = now;
    }
    check(std::abs(steps * simulationManager::tickLength - orbitTuning::seconds) < 0.3, "down in " + std::to_string(steps) + " ticks");
    check(first < 0.01f && last.scale == 1.f && grows && biggest < 1.12f, "the planet grows all the way, at most " + std::to_string(biggest) + " times a tick");
    check(furthest < 40.f, "and moves at most " + std::to_string(furthest) + " px a tick");
    check(shown && showsOnce, "its ground shows once, and stays");
    check(!ship->aloft() && ship->parking && !shipView::inSpace(w, *ship), "over the site it goes on to land by itself");
    steps = 0;
    while (!ship->onGrid && steps++ < 6000) sim.step();
    check(ship->onGrid && ship->orbit.phase == orbitPhase::none, "landed");

    // ---- up again ----
    check(w.goToOrbit(*ship, &why) && !ship->onGrid && ship->orbit.phase == orbitPhase::lift && !ship->aloft(), "told to go to orbit: it lifts off");
    ship->flight.goTo(ship->flight.position + vec2(20.0, 0.0));
    sim.step();
    check(ship->orbit.phase == orbitPhase::none, "another order calls that off");
    check(w.goToOrbit(*ship, &why), "told again");
    steps = 0;
    while (ship->orbit.phase == orbitPhase::lift && steps++ < 3000) sim.step();
    check(ship->orbit.phase == orbitPhase::up && ship->height > dockTuning::overGround - 0.05, "up at its height over the ground, it goes on up");
    while (ship->orbit.phase == orbitPhase::up && steps++ < 4000) sim.step();
    check(ship->orbiting(), "in orbit");

    // ---- saved on the way down ----
    w.parkHere(*ship);
    for (int i = 0; i < 40; i++) sim.step();
    const double down = ship->orbit.down;
    const std::filesystem::path cases = std::filesystem::path(SB_WORK_DIR) / "orbit_test";
    std::filesystem::create_directories(cases);
    std::filesystem::current_path(cases);
    gameManager files;
    worldFiles::save(w, files);
    check(worldFiles::load(w, files, tm), "saved and loaded");
    ship = nullptr;
    for (int i = 0; i < w.count(); i++)
        if (w.at(i).ship) ship = &w.at(i);
    check(ship && ship->orbit.phase == orbitPhase::down && std::abs(ship->orbit.down - down) < 1e-3, "still on its way down");
    if (!ship) return 1;
    w.updateActive();
    steps = 0;
    while (!ship->onGrid && steps++ < 6000) sim.step();
    check(ship->onGrid, "and it lands");

    // ---- away from it: up to orbit first ----
    check(w.travelTo(*ship, 0, &why) && ship->orbit.phase == orbitPhase::lift && ship->travel.phase == 1, "sent home from the ground: up to orbit first");
    steps = 0;
    while (!ship->aloft() && steps++ < 3000) sim.step();
    w.cancelTravel(*ship);
    while (!ship->orbiting() && steps++ < 4000) sim.step();
    check(ship->orbiting() && ship->travel.phase == 0, "called off on the way up: it stays in orbit");
    check(w.travelTo(*ship, 0, &why), "sent home from orbit");
    sim.step();
    sim.step();
    check(ship->region == -1 && ship->travel.phase == 2 && !ship->aloft(), "it leaves from there at once");
    const planetView::look behind = planetView::lookOf(w, *ship, 0.0);
    check(behind.on && behind.region == moon && behind.away < 0.05, "the planet behind it, going away");
    steps = 0;
    while (ship->region != 0 && steps++ < 40000) sim.step();
    check(ship->region == 0 && ship->orbit.phase == orbitPhase::none && !ship->flight.docked, "home, on the region's edge, flying");

    check(planetView::altitude(0.0) == "120 km" && planetView::altitude(1.0) != planetView::altitude(0.9), "how high it is, in words: " + planetView::altitude(0.0) + ", " +
        planetView::altitude(0.5) + ", " + planetView::altitude(1.0));

    std::cout << (failures == 0 ? "ALL PASSED" : "SOME FAILED") << ", failures=" << failures << std::endl;
    return failures == 0 ? 0 : 1;
}
