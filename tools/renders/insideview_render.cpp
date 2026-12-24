// what a frame costs seen from inside a ship (its shown deck, all else cut there) against from outside (the whole stack): in
// empty space, near and beside an asteroid, over a world and landed on it, and in a building there. decks are drawn as main
// draws them. prints ms a frame, to where the graphics card has finished, by part; and saves a picture of each. hidden, 1920 x 1080
#include <SFML/Graphics.hpp>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <iostream>
#include "content.h"
#include "decks.h"
#include "exteriorView.h"
#include "frameTiming.h"
#include "gameManager.h"
#include "lineArt.h"
#include "shipView.h"
#include "surroundings.h"
#include "terrainView.h"
#include "world.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "insideview";
    const int frames = argc > 2 ? std::max(std::atoi(argv[2]), 2) : 40;
    sf::RenderWindow window(sf::VideoMode(1920, 1080), "inside view", sf::Style::None);
    window.setVisible(false);
    window.setVerticalSyncEnabled(false);
    textureManager tm;
    content::load("content");
    content::loadArt(tm);
    simulationManager sim;
    world w(tm, sim);
    vessel& home = w.add("Haxel_Port", false);
    decks::startingStation(home.layout);
    w.placeOnGrid(home, { 0, 0 }, 0);
    vessel& ship = w.newShip();
    if (ship.onGrid) w.leaveGrid(ship);
    for (int i = 0; i < 10; i++) sim.step();
    lighting::renderer lit;
    surroundings::painter round;

    vec2 going(0.0, 0.0);   // metres a frame the ship moves
    double climbing = 0.0;  // and decks
    using clock = std::chrono::steady_clock;
    // _moving: the view goes along as if someone walked
    auto run = [&](vessel& here, int deck, sf::Vector2f tile, const std::string& name, bool outside, float zoom, bool moving) {
        const char* parts[] = { "colours set back", "tile under the mouse", "what is round it", "the stack", "ready to draw", "others drawn", "drawn" };
        double sums[7] = {}, total = 0.0, slowest = 0.0;
        const bool underWay = shipView::turns(here);
        here.layout.setCurrentLevel(deck);
        size_t shownDecks = 0, apart = 0;
        for (int i = -3; i < frames; i++)
        {
            if (underWay)
            {
                here.flight.position += going;
                here.height += climbing;
            }
            here.layout.turnTo(underWay ? shipView::headingFor(here.flight.heading, here.layout.getHeading()) : 0);
            if (here.lineArtRevision != here.layout.getRevision())
            {
                lineArt::update(here.layout, tm);
                here.lineArtRevision = here.layout.getRevision();
            }
            isometricLevel& level = *here.layout.getIsoLevel(float(deck));
            const sf::View view(level.tileCentreWorld(tile) + (moving ? sf::Vector2f(3.f, 1.5f) * float(i) : sf::Vector2f()), sf::Vector2f(1920.f, 1080.f) * zoom);
            window.setView(view);
            window.clear(sf::Color(9, 10, 13));
            const auto start = clock::now();
            auto last = start;
            auto part = [&](int k) {
                const auto now = clock::now();
                if (i >= 0) sums[k] += std::chrono::duration<double, std::milli>(now - last).count();
                last = now;
            };
            here.layout.highlightAllTiles(sf::Color::White, here.ground != nullptr);
            part(0);
            if (here.ground) pickOnTerrain(level, *here.ground, view.getCenter(), deck, outside);
            part(1);
            const auto about = surroundings::around(w, here, deck, outside, outside, outside, view, 0.0);
            part(2);
            const auto stack = exteriorView::stackOf(here, deck, about.together, outside, outside);
            part(3);
            auto shown = exteriorView::toDraw(here, deck, stack, outside, outside);
            if (underWay)
                for (auto& d : shown) d.builtOnly = true;
            part(4);
            shownDecks = shown.size();
            apart = about.apart.size();
            lit.outside = outside && !(lit.sun && lit.sun->moves());
            round.draw(window, about, false, lit, 0.016f, false);
            part(5);
            lit.casters = about.casters;
            lit.overGround = about.overGround;
            lit.floorOverGround = about.floorOverGround;
            lit.overBackdrop = true;
            lit.draw(window, shown, 0.016f, false, false);
            window.setActive(true);
            frameTiming::finish();
            part(6);
            round.draw(window, about, true, lit, 0.016f, false);
            window.setActive(true);
            frameTiming::finish();
            part(5);
            const double ms = std::chrono::duration<double, std::milli>(clock::now() - start).count();
            if (i >= 0) total += ms, slowest = std::max(slowest, ms);
            if (i + 1 == frames && !moving)
            {
                sf::Texture grab;
                grab.create(1920, 1080);
                grab.update(window);
                grab.copyToImage().saveToFile(out + "_" + name + (outside ? "_outside" : "_inside") + ".png");
            }
        }
        std::printf("%-22s %-8s %-6s mean %7.2f  slowest %7.2f ms  (%d decks, %d apart)", name.c_str(), outside ? "outside" : "inside", moving ? "moving" : "still", total / frames, slowest, int(shownDecks), int(apart));
        for (int k = 0; k < 7; k++)
            if (sums[k] / frames > 0.05) std::printf("  %s %.2f", parts[k], sums[k] / frames);
        std::printf("\n");
        std::fflush(stdout);
    };
    auto both = [&](vessel& here, int deck, sf::Vector2f tile, const std::string& name) {
        for (const bool moving : { false, true })
            for (const bool outside : { true, false })
                run(here, deck, tile, name, outside, 1.f, moving);
        // (zoomed right out)
        for (const bool outside : { true, false })
            run(here, deck, tile, name + std::string(", from afar"), outside, 3.f, false);
    };
    auto middle = [](const vessel& v) { const auto m = v.flight.centreOnGrid(); return sf::Vector2f(float(m.x), float(m.y)); };
    // under way: passing slowly, square and part turned, and coming down
    auto passing = [&](const std::string& name, bool world) {
        const vec2 from = ship.flight.position;
        const double high = ship.height;
        going = vec2(0.13, 0.21);
        for (const double heading : { 0.0, 0.3 })
            for (const bool outside : { true, false })
            {
                ship.flight.position = from;
                ship.flight.heading = heading;
                run(ship, 0, middle(ship), name + (heading == 0.0 ? ", passing" : ", passing turned"), outside, 1.f, false);
            }
        if (world)
            for (const bool outside : { true, false })
            {
                ship.flight.position = from;
                ship.height = 6.0;
                climbing = -5.0 / frames;
                run(ship, 0, middle(ship), name + ", coming down", outside, 1.f, false);
                climbing = 0.0;
            }
        ship.flight.position = from;
        ship.height = high;
        ship.flight.heading = 0.0;
        going = vec2(0.0, 0.0);
    };
    auto put = [&](vec2 at) { ship.flight.position = at; ship.flight.heading = 0.0; ship.flight.velocity = vec2(0.0, 0.0); };
    const vec2 near = home.flight.position;
    put(near + vec2(900.0, 0.0));
    both(ship, 0, middle(ship), "empty space");
    const vec2 rockAt = near + vec2(400.0, 300.0);
    w.addAsteroid(0, 11, 12, {}, &rockAt);
    put(rockAt + vec2(0.0, -45.0));
    both(ship, 0, middle(ship), "flying near a rock");
    passing("rock", false);
    for (int i = 0; i < 5; i++) sim.step();
    std::string why;
    auto park = [&]() {
        if (!w.parkHere(ship, &why)) std::cout << why << std::endl;
        for (int i = 0; i < 8000 && !ship.onGrid; i++) sim.step();
        std::cout << (ship.onGrid ? "parked" : "not parked") << std::endl;
    };
    park();
    both(ship, 0, middle(ship), "parked by a rock");
    // a whole field of them
    if (const regionKindInfo* k = findRegionKind("asteroid_field"))
    {
        const int region = w.addRegionOfKind(*k, 4242, vec2(20.0, 20.0));
        w.leaveGrid(ship);
        w.jumpTo(ship, region);
        w.bringDown(ship);
        for (int i = 0; i < w.count(); i++)
            if (w.at(i).region == region && w.at(i).ground)
            {
                put(w.at(i).flight.position + vec2(0.0, -45.0));
                break;
            }
        for (int i = 0; i < 5; i++) sim.step();
        both(ship, 0, middle(ship), "field, flying");
        passing("field", false);
        park();
        both(ship, 0, middle(ship), "field, parked");
    }
    for (const char* kind : { "dusty_moon", "temperate_world" })
        if (const regionKindInfo* k = findRegionKind(kind))
        {
            const int region = w.addRegionOfKind(*k, 4242, vec2(30.0, 60.0));
            if (ship.onGrid) w.leaveGrid(ship);
            w.jumpTo(ship, region);
            w.bringDown(ship);
            vessel* site = const_cast<vessel*>(w.surfaceOf(region));
            if (!site) return 3;
            lit.sun = &w.regionAt(region).sun;
            lit.air = w.airOf(region);
            w.regionAt(region).sun.setTimeOfDay(0.5, lit.gameSeconds);
            put(site->flight.position + vec2(12.0, 15.0));
            const std::string name = k->key == "dusty_moon" ? "moon" : "green";
            both(ship, 0, middle(ship), name + ", flying");
            passing(name, true);
            for (int i = 0; i < 5; i++) sim.step();
            park();
            both(ship, 0, middle(ship), name + ", landed");
            // in a building on the ground there: the site's own deck
            both(*site, -site->deckOffset, sf::Vector2f(128.f, 128.f), name + ", the site");
        }
    // a saved game, in the folder it is run from: from the body on screen, and from each ship, where they are
    if (argc > 3)
    {
        gameManager files;
        if (!worldFiles::load(w, files, tm)) return 5;
        std::cout << "loaded " << w.count() << " bodies" << std::endl;
        for (int i = 0; i < 20; i++) sim.step();
        for (int i = 0; i < w.count(); i++)
        {
            vessel& v = w.at(i);
            if (v.region < 0) continue;
            w.generateRegion(v.region);
            const vessel* land = w.surfaceOf(v.region);
            lit.sun = land ? &w.regionAt(v.region).sun : nullptr;
            lit.air = land ? w.airOf(v.region) : lighting::haze();
            both(v, std::clamp(v.layout.getCurrentLevel(), 0, v.layout.getLayerListSize() - 1), middle(v), "save, " + v.name + (v.onGrid ? "" : " flying"));
        }
    }
    return 0;
}
