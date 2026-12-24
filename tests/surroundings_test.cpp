// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from)
// what is round a ship under way (surroundings.h): drawn where it really is, on the ship's grid when both stand square and
// apart when they don't; no jump as a ship leaves, docks or parks; and how high a ship flies
#include <algorithm>
#include <SFML/Graphics.hpp>
#include <cmath>
#include <filesystem>
#include <iostream>
#include "small_ship.h"
#include "content.h"
#include "decks.h"
#include "exteriorView.h"
#include "lineArt.h"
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
    vessel& home = w.add("Test_Port", false);
    decks::startingStation(home.layout);
    w.placeOnGrid(home, { 0, 0 }, 0);
    vessel& ship = w.newShip(smallShip::layout);
    for (int i = 0; i < 5; i++) sim.step();
    if (ship.onGrid) w.leaveGrid(ship);
    flightSystem& f = ship.flight;
    const double eighth = 3.14159265358979 / 4.0;

    // where the station's tile 1,1 comes on the ship's screen, from the ship's middle; however it is drawn
    auto stationFrom = [&](vessel& here, bool& found, bool& apart) {
        const auto m = here.flight.centreOnGrid();
        const sf::Vector2f mine = here.layout.getIsoLevel(0.f)->tileCentreWorld(sf::Vector2f(float(m.x), float(m.y)));
        const sf::View view(mine, sf::Vector2f(6000.f, 6000.f));
        const auto s = surroundings::around(w, here, 0, true, false, true, view, 0.0);
        isometricLevel* deck = home.layout.getIsoLevel(0.f);
        const sf::Vector2f tile = deck->tileCentreWorld({ 1.f, 1.f });
        found = apart = false;
        for (const lighting::deck& d : exteriorView::toDraw(here, 0, exteriorView::stackOf(here, 0, s.together, true), true, true))
            if (d.level == deck) { found = true; return d.moved.transformPoint(tile) - mine; }
        for (const auto& g : s.apart)
            for (const lighting::deck& d : g.decks)
                if (d.level == deck) { found = apart = true; return d.moved.transformPoint(tile) + g.shift - mine; }
        return sf::Vector2f();
    };
    auto expected = [&]() {
        const vec2 corner = home.flight.position - home.flight.gridCentreMetres() + vec2(1.0, 1.0) - f.position;   // (tile 1,1's middle)
        return sf::Vector2f(float((corner.x - corner.y) * 16.0), float((corner.x + corner.y) * 8.0 + ship.height * 40.0));
    };
    auto close = [](sf::Vector2f a, sf::Vector2f b, float by) { return std::abs(a.x - b.x) <= by && std::abs(a.y - b.y) <= by; };
    bool found = false, apart = false;
    int right = 0, rightWay = 0;
    for (int h = 0; h < 8; h++)
        for (const vec2 at : { vec2(41.3, 7.7), vec2(-33.1, 20.4) })
        {
            f.position = home.flight.position + at;
            f.heading = h * eighth;
            ship.height = h * 0.3;
            ship.layout.turnTo(h);
            const sf::Vector2f got = stationFrom(ship, found, apart);
            right += found && close(got, expected(), 1.5f);
            rightWay += h == 0 || apart;
        }
    check(right == 16, "the station is drawn where it is, from all eight headings and any height");
    check(rightWay == 16, "apart from the ship while it is turned");
    f.heading = 0.0;
    ship.height = 0.0;
    ship.layout.turnTo(0);
    f.position = home.flight.position + vec2(20.0, 0.0);
    stationFrom(ship, found, apart);
    check(found && !apart, "square and close to it, on the ship's own grid: each hides what is behind it");
    f.position = home.flight.position + vec2(120.0, 0.0);
    stationFrom(ship, found, apart);
    check(found && apart, "square and well clear of it: apart");
    f.heading = eighth;
    f.position = home.flight.position + vec2(900.0, 0.0);
    {
        const sf::View view(ship.layout.getIsoLevel(0.f)->tileCentreWorld({ 12.f, 12.f }), sf::Vector2f(1600.f, 900.f));
        check(surroundings::around(w, ship, 0, true, false, true, view, 0.0).apart.empty(), "far off it isn't drawn at all");
    }
    check(!surroundings::anyWithin(w, ship, 400.0), "nothing near");
    f.position = home.flight.position + vec2(40.0, 0.0);
    check(surroundings::anyWithin(w, ship, 400.0), "the station near");

    // ---- from the station: a ship going by, turned by its own heading ----
    {
        const sf::View view(home.layout.getIsoLevel(0.f)->tileCentreWorld({ 12.f, 12.f }), sf::Vector2f(8000.f, 8000.f));
        f.heading = 3.0 * eighth;
        auto s = surroundings::around(w, home, 0, true, false, true, view, 0.0);
        check(s.apart.size() == 1 && s.apart[0].over && ship.layout.getHeading() == 3 && home.layout.getHeading() == 0, "a ship flying past the station shows turned, over it");
        f.heading = 0.0;
        s = surroundings::around(w, home, 0, true, false, true, view, 0.0);
        check(s.apart.empty() && s.together.size() == 1 && ship.layout.getHeading() == 0, "and square, on its grid with it");
        f.velocity = vec2(10.0, 0.0);
        const sf::Vector2f now = s.together.empty() ? sf::Vector2f() : s.together[0].nudge + sf::Vector2f(float(s.together[0].offset.x) * 32.f, 0.f);
        s = surroundings::around(w, home, 0, true, false, true, view, 0.1);
        const sf::Vector2f before = s.together.empty() ? sf::Vector2f() : s.together[0].nudge + sf::Vector2f(float(s.together[0].offset.x) * 32.f, 0.f);
        check(std::abs(now.x - before.x - 16.f) < 0.1f, "what moves is drawn between two ticks");
        f.velocity = vec2(0.0, 0.0);
    }

    // ---- parking: down (or up) to the grid's deck on the way, and no jump as it stops there ----
    ship.height = 2.0;
    f.position = home.flight.position + vec2(90.0, 0.0);
    f.spin = 0.0;
    ship.layout.turnTo(0);
    std::string why;
    check(w.parkHere(ship, &why), "it goes to park " + why);
    sf::Vector2f last;
    int steps = 0;
    bool high = false;
    while (!ship.onGrid && steps++ < 4000)
    {
        last = stationFrom(ship, found, apart);
        high = std::abs(ship.height) > dockTuning::climbRate * 0.1 + 0.001;   // (it may come down the last of it in the tick it parks)
        sim.step();
    }
    const sf::Vector2f parked = stationFrom(ship, found, apart);
    check(ship.onGrid && !high && found, "it comes level before it is parked");
    check(close(last, parked, 14.f), "nothing jumps as it stops there");
    w.leaveGrid(ship);
    check(close(stationFrom(ship, found, apart), parked, 1.5f) && found, "nor as it leaves");
    // ---- over a world: its shadow is thrown on the ground, and goes as it lands; none in space ----
    auto look = [&] {
        const auto m = f.centreOnGrid();
        const sf::View view(ship.layout.getIsoLevel(0.f)->tileCentreWorld(sf::Vector2f(float(m.x), float(m.y))), sf::Vector2f(1600.f, 900.f));
        return surroundings::around(w, ship, 0, true, true, true, view, 0.0);
    };
    const surroundings::scene inSpace = look();
    bool any = !inSpace.casters.empty() || inSpace.overGround;
    for (const surroundings::group& g : inSpace.apart)
        any = any || !g.casters.empty();
    check(!any, "no shadows, and no air, in space");
    const int moon = w.addRegionOfKind(*findRegionKind("dusty_moon"), 4242, vec2(30.0, 0.0));
    w.jumpTo(ship, moon);
    w.bringDown(ship);
    const vessel* site = w.surfaceOf(moon);
    f.position = site->flight.position;
    f.velocity = vec2(0.0, 0.0);
    const double ground = w.groundUnder(ship);
    ship.height = ground + 4.0;
    auto casterOnGround = [&](const surroundings::scene& _s) {
        for (const surroundings::group& g : _s.apart)
            for (const lighting::deck& d : g.decks)
                if (d.ground && g.casters.size() == 1)
                    return g.casters.front();
        return lighting::shadowCaster();
    };
    const lighting::shadowCaster over = casterOnGround(look());
    check(over.of == &ship.layout && std::abs(over.strength - 1.f) < 0.01f, "in the air it throws a shadow on the ground");
    check(std::abs(over.height - over.under - 160.f) < 0.5f, "from four decks up: " + std::to_string(over.height - over.under) + " px");
    ship.height = ground + 1.0;
    const lighting::shadowCaster lower = casterOnGround(look());
    check(close(over.toFloor, lower.toFloor, 1.5f), "the place under it is the same however high it flies");
    // from inside, coming down: the ground is seen whole and from the one deck all the way (else it is made anew at each)
    {
        std::vector<int> seenFrom;
        bool whole = true;
        for (double up = 6.0; up >= 0.0; up -= 0.5)
        {
            ship.height = ground + up;
            const auto m = f.centreOnGrid();
            const sf::View view(ship.layout.getIsoLevel(0.f)->tileCentreWorld(sf::Vector2f(float(m.x), float(m.y))), sf::Vector2f(1600.f, 900.f));
            const surroundings::scene inside = surroundings::around(w, ship, 0, false, false, false, view, 0.0);
            for (const surroundings::group& g : inside.apart)
                if (g.first == site)
                {
                    seenFrom.push_back(g.deck);
                    whole = whole && g.uncut;
                }
        }
        check(seenFrom.size() == 13 && std::count(seenFrom.begin(), seenFrom.end(), seenFrom.front()) == 13 && whole,
            "from inside a ship coming down, the ground stays whole and drawn from one deck");
    }
    ship.height = ground;
    check(casterOnGround(look()).strength < 0.01f, "none once it is down");
    std::cout << (failures ? std::to_string(failures) + " FAILED" : std::string("all passed")) << "\n";
    return failures ? 1 : 0;
}
