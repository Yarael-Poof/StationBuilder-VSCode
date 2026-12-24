// a ship drawn between two of the eight headings (lighting::renderer::turn): each angle in its own picture, from outside, from
// inside with someone on board, and over a world with its shadow; and what a frame costs while it turns
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include "content.h"
#include "decks.h"
#include "exteriorView.h"
#include "frameTiming.h"
#include "lineArt.h"
#include "powerView.h"
#include "shipView.h"
#include "surroundings.h"
#include "turning.h"
#include "world.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "turning";
    sf::RenderWindow window(sf::VideoMode(1920, 1080), "turning render", sf::Style::None);
    window.setVisible(false);
    window.setVerticalSyncEnabled(false);
    textureManager tm;
    content::load("content");
    content::loadArt(tm);
    simulationManager sim;
    world w(tm, sim);
    vessel& home = w.add("Test_Port", false);
    decks::startingStation(home.layout);
    w.placeOnGrid(home, { 0, 0 }, 0);
    vessel& ship = w.newShip();
    if (ship.onGrid) w.leaveGrid(ship);
    for (int i = 0; i < 30; i++) sim.step();
    ship.flight.position = home.flight.position + vec2(2000.0, 0.0);
    lighting::renderer lit;
    surroundings::painter round;
    const double degree = 3.14159265358979 / 180.0;
    sf::CircleShape someone(7.f);
    someone.setOrigin(7.f, 24.f);
    sf::Image dot;
    dot.create(14, 28, sf::Color(200, 120, 60));
    sf::Texture body;
    body.loadFromImage(dot);

    double last = 0.0;
    bool shading = false;
    auto frame = [&](double heading, bool outside, bool smooth, float zoom, bool person) {
        const auto from = std::chrono::steady_clock::now();
        const double wasAt = ship.flight.heading, wasSpin = ship.flight.spin;
        ship.flight.heading = heading;
        ship.flight.spin = 0.3;   // (so it doesn't settle)
        const int h = shipView::headingFor(heading, ship.layout.getHeading());
        if (ship.layout.turnTo(h) || ship.lineArtRevision != ship.layout.getRevision())
        {
            lineArt::update(ship.layout, tm);
            ship.lineArtRevision = ship.layout.getRevision();
        }
        lit.prepareTurns(ship.layout, tm);
        const auto m = ship.flight.centreOnGrid();
        isometricLevel& level = *ship.layout.getIsoLevel(0.f);
        const sf::Vector2f middle = level.tileCentreWorld(sf::Vector2f(float(m.x), float(m.y)));
        const sf::View view(middle, sf::Vector2f(1920.f, 1080.f) * zoom);
        window.setView(view);
        window.clear(sf::Color(9, 10, 13));
        ship.layout.highlightAllTiles(sf::Color::White);
        if (shading) powerView::applyDeviceShading(ship.power, ship.layout, 0);
        const float past = smooth ? float(shipView::pastHeading(ship, h, 0.0)) : 0.f;
        const auto about = surroundings::around(w, ship, 0, outside, outside, outside, view, 0.0, smooth, past);
        auto shown = exteriorView::toDraw(ship, 0, exteriorView::stackOf(ship, 0, about.together, outside, outside), outside, outside);
        for (auto& d : shown) d.builtOnly = true;
        sf::Sprite you(body);
        lighting::figure figure;
        if (person)
        {
            const sf::Vector2f at(float(m.x), float(m.y) - 2.f);
            you.setOrigin(7.f, 26.f);
            you.setPosition(level.tileCentreWorld(at));
            figure.sprite = &you;
            figure.tile = figure.after = sf::Vector2i(int(std::lround(at.x)), int(std::lround(at.y)));
            for (auto& d : shown)
                if (d.levelIndex == 0 && d.of == &ship.layout) d.figures.push_back(&figure);
        }
        lit.outside = outside && !(lit.sun && lit.sun->moves());
        round.draw(window, about, false, lit, 0.016f, false);
        lit.overBackdrop = true;
        lit.casters = about.casters;
        lit.overGround = about.overGround;
        lit.floorOverGround = about.floorOverGround;
        lit.turn = lighting::swing();
        if (past != 0.f && surroundings::keepTurning(lit, ship, 0, outside, outside, outside, past))
            lit.turn = { past, middle };
        lit.draw(window, shown, 0.016f, false, false);
        round.draw(window, about, true, lit, 0.016f, false);
        window.setActive(true);
        sf::Texture grab;
        grab.create(1920, 1080);
        grab.update(window);
        window.display();
        window.setActive(true);
        frameTiming::finish();   // (the graphics card is done with it too)
        last = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
        ship.flight.heading = wasAt;
        ship.flight.spin = wasSpin;
        return grab;
    };
    auto sheet = [&](const std::string& name, bool outside, float zoom, bool person, const std::vector<double>& degrees) {
        // each angle from a whole heading's (snapped) and smoothly, cut to the ship
        sf::Image all;
        all.create(640 * unsigned(degrees.size()), 960);
        for (size_t i = 0; i < degrees.size(); i++)
            for (int smooth = 0; smooth < 2; smooth++)
                all.copy(frame(degrees[i] * degree, outside, smooth == 1, zoom, person).copyToImage(), unsigned(i) * 640, unsigned(smooth) * 480, sf::IntRect(640, 300, 640, 480));
        all.saveToFile(out + "_" + name + ".png");
    };
    auto timed = [&](const char* name, bool outside, bool smooth, float zoom) {
        // half a turn at 50 degrees a second, 60 frames a second. (the first lap makes the pictures)
        for (int lap = 0; lap < 2; lap++)
        {
            std::vector<double> took;
            const int before = lit.picturesMade();
            for (double a = 0.0; a < 360.0; a += 50.0 / 60.0)
            {
                frame(a * degree, outside, smooth, zoom, false);
                took.push_back(last);
            }
            std::sort(took.begin(), took.end());
            std::cout << name << (smooth ? " smooth" : " stepped") << " lap " << lap + 1 << ": median " << took[took.size() / 2] << " ms, 99% " << took[took.size() * 99 / 100]
                << ", most " << took.back() << ", pictures made " << lit.picturesMade() - before << std::endl;
        }
    };
    sheet("outside", true, 0.8f, false, { 0.0, 10.0, 22.0, 35.0, 45.0 });
    sheet("inside", false, 0.8f, true, { 0.0, 10.0, 22.0, 35.0, 45.0 });
    for (bool smooth : { false, true })
    {
        timed("space, outside,", true, smooth, 1.f);
        timed("space, inside, close,", false, smooth, 0.4f);
    }
    // flown by hand, as the game has it: ten ticks a second, the gyroscope's and the thrusters' power shading what they drive
    {
        std::vector<double> took;
        const int before = lit.picturesMade();
        ship.flight.setManual(true);
        for (int i = 0; i < 600; i++)
        {
            manualControls keys;
            keys.turn = i % 200 < 120 ? 1.0 : 0.0;
            keys.thrust = i % 150 < 40 ? 1.0 : 0.0;
            keys.eighths = true;
            ship.flight.controls = keys;
            if (i % 6 == 0) sim.step();
            shading = true;
            frame(ship.flight.heading - ship.flight.spin * 0.1 * (1.0 - (i % 6) / 6.0), true, true, 1.f, false);
            took.push_back(last);
        }
        shading = false;
        std::sort(took.begin(), took.end());
        std::cout << "flown by hand: median " << took[took.size() / 2] << " ms, 99% " << took[took.size() * 99 / 100] << ", most " << took.back() <<
            ", pictures made " << lit.picturesMade() - before << std::endl;
        ship.flight.stopHere();
    }
    if (const regionKindInfo* green = findRegionKind("temperate_world"))
    {
        const int region = w.addRegionOfKind(*green, 4242, vec2(30.0, 60.0));
        w.jumpTo(ship, region);
        w.bringDown(ship);
        const vessel* land = w.surfaceOf(region);
        if (!land) return 3;
        lit.sun = &w.regionAt(region).sun;
        lit.air = w.airOf(region);
        ship.flight.position = land->flight.position + vec2(12.0, 15.0);
        ship.flight.velocity = vec2(0.0, 0.0);
        ship.height = dockTuning::overGround;
        lit.gameSeconds = 300.0;
        w.regionAt(region).sun.setTimeOfDay(0.5, lit.gameSeconds);
        sheet("world", true, 1.f, false, { 0.0, 15.0, 22.0, 30.0, 45.0 });
        for (bool smooth : { false, true })
            timed("over a world,", true, smooth, 1.f);
    }
    return 0;
}
