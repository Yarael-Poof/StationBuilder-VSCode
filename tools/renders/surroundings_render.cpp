// what is round a ship under way (surroundings.h): the station, an asteroid and another ship as it leaves, passes and
// comes in to dock, turned and square, outside and inside; a ship passing the station; and a landing on a moon
#include <SFML/Graphics.hpp>
#include <chrono>
#include <iostream>
#include "content.h"
#include "decks.h"
#include "exteriorView.h"
#include "lineArt.h"
#include "shipView.h"
#include "surroundings.h"
#include "tileCatalogue.h"
#include "world.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "surroundings";
    sf::RenderWindow window(sf::VideoMode(1600, 900), "surroundings render", sf::Style::None);
    window.setVisible(false);
    textureManager tm;
    content::load("content");
    content::loadArt(tm);
    simulationManager sim;
    world w(tm, sim);
    vessel& home = w.add("Haxel_Port", false);
    decks::startingStation(home.layout);
    w.placeOnGrid(home, { 0, 0 }, 0);
    vessel& ship = w.newShip();
    vessel& other = w.newShip();
    for (vessel* s : { &ship, &other })
        if (s->onGrid) w.leaveGrid(*s);
    const vec2 near = home.flight.position;
    const vec2 rockAt = near + vec2(10.0, 45.0);
    w.addAsteroid(0, 11, 12, {}, &rockAt);
    for (int i = 0; i < 30; i++) sim.step();
    for (int i = 0; i < w.count(); i++) lineArt::update(w.at(i).layout, tm);

    lighting::renderer lit;
    surroundings::painter round;
    shipView::starfield stars;
    auto shoot = [&](vessel& here, const std::string& name, bool outside, float zoom, int frames, vec2 step) {
        double took = 0.0;
        for (int i = 0; i < frames; i++)
        {
            here.flight.position += step;
            const auto from = std::chrono::steady_clock::now();
            here.layout.turnTo(shipView::turns(here) ? shipView::headingFor(here.flight.heading, here.layout.getHeading()) : 0);
            if (i == 0) lineArt::update(here.layout, tm);
            const auto m = here.flight.centreOnGrid();
            sf::View view(here.layout.getIsoLevel(0.f)->tileCentreWorld(sf::Vector2f(float(m.x), float(m.y))), sf::Vector2f(1600.f, 900.f) * zoom);
            window.setView(view);
            window.clear(sf::Color::Black);
            if (shipView::inSpace(w, here)) stars.draw(window);
            here.layout.highlightAllTiles(sf::Color::White);
            const auto about = surroundings::around(w, here, 0, outside, outside, outside, view, 0.0);
            auto shown = exteriorView::toDraw(here, 0, exteriorView::stackOf(here, 0, about.together, outside, outside), outside, outside);
            for (auto& d : shown) d.builtOnly = true;
            lit.outside = outside && !(lit.sun && lit.sun->moves());
            round.draw(window, about, false, lit, 0.016f, false);
            lit.casters = about.casters;
            lit.overGround = about.overGround;
            lit.floorOverGround = about.floorOverGround;
            lit.overBackdrop = true;
            lit.draw(window, shown, 0.016f, false, false);
            round.draw(window, about, true, lit, 0.016f, false);
            window.setActive(true);
            sf::Texture grab;
            if (i + 1 == frames)
            {
                grab.create(1600, 900);
                grab.update(window);
                grab.copyToImage().saveToFile(out + "_" + name + ".png");
            }
            else if (i >= 3)   // (the first ones make the pictures)
                took += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
            window.display();
        }
        std::cout << name << ": " << (frames > 4 ? took / (frames - 4) : 0.0) << " ms a frame" << std::endl;
    };
    const double eighth = 3.14159265358979 / 4.0;
    auto put = [&](vessel& s, vec2 at, double heading) { s.flight.position = near + at; s.flight.heading = heading; s.flight.velocity = vec2(0.0, 0.0); };
    put(other, vec2(50.0, -10.0), 3.0 * eighth);
    put(ship, vec2(34.0, 22.0), 0.0);
    shoot(ship, "square", true, 1.5f, 24, vec2(0.1, 0.0));
    shoot(ship, "square_inside", false, 1.5f, 2, vec2(0.0, 0.0));
    put(ship, vec2(36.0, 28.0), eighth);
    shoot(ship, "turned", true, 1.5f, 24, vec2(0.1, 0.1));
    shoot(ship, "turned_inside", false, 1.5f, 2, vec2(0.0, 0.0));
    put(ship, vec2(-17.0, -15.0), 0.0);
    shoot(ship, "behind", true, 1.5f, 2, vec2(0.0, 0.0));
    put(ship, vec2(30.0, 25.0), 5.0 * eighth);
    shoot(home, "from_station", true, 1.5f, 2, vec2(0.0, 0.0));

    const regionKindInfo* dusty = findRegionKind("dusty_moon");
    if (!dusty) return 4;
    const int moon = w.addRegionOfKind(*dusty, 4242, vec2(30.0, 0.0));
    w.jumpTo(ship, moon);
    w.bringDown(ship);
    const vessel* site = w.surfaceOf(moon);
    if (!site) return 5;
    lit.sun = &w.regionAt(moon).sun;
    lit.gameSeconds = 300.0;
    ship.flight.position = site->flight.position;
    ship.flight.heading = 0.0;
    ship.flight.holdHere();
    std::cout << "over the moon at " << ship.height << " decks" << std::endl;
    ship.flight.heading = eighth;
    shoot(ship, "moon_turned", true, 1.5f, 24, vec2(0.5, 0.0));
    ship.flight.heading = 0.0;
    shoot(ship, "moon_square", true, 1.5f, 24, vec2(0.5, 0.0));
    for (int i = 0; i < 5; i++) sim.step();
    std::string why;
    if (!w.parkHere(ship, &why)) std::cout << why << std::endl;
    for (int i = 0; i < 6000 && ship.height > 2.0; i++) sim.step();
    shoot(ship, "moon_descending", true, 1.5f, 2, vec2(0.0, 0.0));
    int steps = 0;
    while (!ship.onGrid && steps++ < 6000) sim.step();
    std::cout << "landed " << ship.onGrid << std::endl;
    shoot(ship, "moon_landed", true, 1.5f, 2, vec2(0.0, 0.0));
    shoot(ship, "moon_landed_inside", false, 1.5f, 2, vec2(0.0, 0.0));
    lit.gameSeconds += w.regionAt(moon).sun.dayMinutes * 30.0;
    shoot(ship, "moon_night", true, 1.5f, 2, vec2(0.0, 0.0));
    // in the air over a temperate world: its shadow through the day, in rain, turned, lower, and with the ground level with it
    if (const regionKindInfo* green = findRegionKind("temperate_world"))
    {
        const int region = w.addRegionOfKind(*green, 4242, vec2(30.0, 60.0));
        w.jumpTo(ship, region);
        w.bringDown(ship);
        if (const vessel* land = w.surfaceOf(region))
        {
            lit.sun = &w.regionAt(region).sun;
            lit.air = w.airOf(region);
            ship.flight.position = land->flight.position + vec2(12.0, 15.0);
            ship.flight.velocity = vec2(0.0, 0.0);
            ship.height = dockTuning::overGround;
            auto at = [&](const char* name, double heading, double day, float rain, double height) {
                ship.flight.heading = heading * eighth;
                ship.height = height;
                w.regionAt(region).sun.setTimeOfDay(day, lit.gameSeconds);
                lit.air.rain = rain;
                shoot(ship, std::string("shadow_") + name, true, 1.2f, 8, vec2(0.0, 0.0));
            };
            at("noon", 0.0, 0.5, 0.f, 6.0);
            at("turned", 3.0, 0.5, 0.f, 6.0);
            at("morning", 1.0, 0.33, 0.f, 6.0);
            at("evening", 1.0, 0.70, 0.f, 6.0);
            at("low", 0.0, 0.5, 0.f, 1.5);
            at("rain", 0.0, 0.5, 0.8f, 6.0);
            at("night", 0.0, 0.0, 0.f, 6.0);
        }
    }
    // landed in haze and rain: they lie over its roof too
    if (const regionKindInfo* wet = findRegionKind("temperate_wetland"))
    {
        const int region = w.addRegionOfKind(*wet, 91, vec2(30.0, 40.0));
        w.jumpTo(ship, region);
        w.bringDown(ship);
        if (const vessel* land = w.surfaceOf(region))
        {
            w.placeOnGrid(ship, land->gridOffset + sf::Vector2i(123, 123), 0);
            w.regionAt(region).sun.setTimeOfDay(0.5, lit.gameSeconds);
            lit.sun = &w.regionAt(region).sun;
            lit.air = w.airOf(region);
            lit.air.rain = 0.8f;
            shoot(ship, "wetland_landed", true, 1.5f, 3, vec2(0.0, 0.0));
        }
    }
    return 0;
}
