// ships parked the way they point: the starter ship landed on a moon at each of the eight headings, seen from the ground
// with the player by it and from inside it, lit and unlit; and parked turned beside an asteroid and the station
#include <SFML/Graphics.hpp>
#include <chrono>
#include <cmath>
#include <iostream>
#include "content.h"
#include "decks.h"
#include "exteriorView.h"
#include "lineArt.h"
#include "player.h"
#include "surroundings.h"
#include "tileCatalogue.h"
#include "turning.h"
#include "world.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "parking";
    sf::RenderWindow window(sf::VideoMode(1600, 900), "parking render", sf::Style::None);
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
    if (ship.onGrid) w.leaveGrid(ship);
    playerArt art;
    if (!art.make()) return 2;
    player& you = w.character;
    lighting::renderer lit;
    surroundings::painter round;

    // _here on screen, about a place on the region's grid
    auto shoot = [&](vessel& _here, vec2 _about, const std::string& _name, bool _whole, float _zoom, bool _isLit) {
        gridSpot spot;
        if (!w.spotOf(_here, spot)) return;
        _here.layout.turnTo(spot.turn);
        for (int i = 0; i < w.count(); i++) lineArt::update(w.at(i).layout, tm);
        const int deck = _here.ground ? -_here.deckOffset : 0;
        const isometricLevel& level = *_here.layout.getIsoLevel(float(deck));
        const sf::View view(level.tileCentreWorld(sf::Vector2f(spot.toOwn(_about))), sf::Vector2f(1600.f, 900.f) * _zoom);
        window.setView(view);
        double took = 0.0;
        const int frames = 6;
        for (int i = 0; i < frames; i++)
        {
            const auto from = std::chrono::steady_clock::now();
            window.setView(view);
            window.clear(sf::Color::Black);
            if (_here.region >= 0) w.clearGrounds(_here.region);
            const auto about = surroundings::around(w, _here, deck, _whole, _whole, _whole, view, 0.0);
            const auto stack = exteriorView::stackOf(_here, deck, about.together, _whole, _whole);
            auto shown = exteriorView::toDraw(_here, deck, stack, _whole, _whole);
            for (auto& d : shown) d.builtOnly = true;
            sf::Sprite sprite;
            lighting::figure figure;
            deckFigure plain;
            for (size_t k = 0; k < shown.size(); k++)
                if (you.placed && w.numberOf(*stack[k].body) == you.vessel && shown[k].levelIndex == you.deck)
                {
                    const isometricLevel& on = *shown[k].level;
                    const double standing = stack[k].body->ground ? you.height : double(you.deck * terrainTuning::stepsPerDeck);
                    const sf::Vector2f lift(0.f, float(standing - double(you.deck * terrainTuning::stepsPerDeck)) * terrainTuning::stepPx);
                    sprite.setTexture(art.colours);
                    sprite.setTextureRect(playerArt::frameRect(playerArt::frameFor(turning::turned(you.facing, on.getHeading()))));
                    sprite.setOrigin(playerArt::baseX, playerArt::baseY);
                    sprite.setPosition(on.tileCentreWorld(you.position) - lift);
                    figure.sprite = &sprite;
                    figure.normals = &art.normals;
                    figure.glow = &art.glowDark;
                    figure.tile = you.tile();
                    figure.over = walking::tilesUnder(on, you.position, player::radius);
                    figure.after = figure.over.empty() ? you.tile() : figure.over.back();
                    plain.drawable = &sprite;
                    plain.over = figure.over;
                    plain.after = figure.after;
                    plain.foot = on.tileCentreWorld(you.position);
                    plain.footKnown = true;
                    figure.stands = lift.y;
                    shown[k].figures.push_back(&figure);
                    break;
                }
            lit.outside = _whole && !lit.sun;
            lit.overBackdrop = true;
            if (!_isLit || !lit.draw(window, shown, 0.016f, false, false))
            {
                std::vector<gridDeck> together;
                for (const lighting::deck& d : shown)
                    together.push_back({ d.level, d.offset, d.moved, d.builtOnly, d.figures.empty() ? nullptr : &plain, d.ground, d.grid, d.lift });
                drawDecksTogether(window, together);
            }
            if (i >= 2) took += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
            if (i + 1 == frames)
            {
                sf::Texture grab;
                grab.create(1600, 900);
                grab.update(window);
                grab.copyToImage().saveToFile(out + "_" + _name + ".png");
            }
            window.display();
        }
        std::cout << _name << ": " << took / (frames - 2) << " ms a frame" << std::endl;
    };

    // by an asteroid and by the station, in space
    const vec2 near = home.flight.position, rockAt = near + vec2(90.0, 90.0);
    vessel& rock = w.addAsteroid(0, 11, 14, {}, &rockAt);
    auto parkClear = [&](vessel& _by, int _turn, vec2 _side) {
        gridSpot by;
        w.spotOf(_by, by);
        const vec2 from = by.toGrid(_by.flight.centreOnGrid());
        for (int far = 0; far < 60; far++)
        {
            const vec2 at = from + _side * double(far);
            const vec2 middle = world::spotAt(ship, { 0, 0 }, 0, _turn).toGrid(ship.flight.centreOnGrid());
            const sf::Vector2i offset(int(std::lround(at.x - middle.x)), int(std::lround(at.y - middle.y)));
            if (w.overlapping(ship, offset, 0, 0, false, _turn)) continue;
            w.placeOnGrid(ship, offset, 0, _turn);
            return;
        }
    };
    auto middleOf = [&](vessel& _v) { gridSpot s; w.spotOf(_v, s); return s.toGrid(_v.flight.centreOnGrid()); };
    you.placed = false;
    parkClear(rock, 1, vec2(-0.7, 0.7));
    shoot(ship, (middleOf(ship) + middleOf(rock)) * 0.5, "rock_from_ship", true, 1.4f, true);
    shoot(rock, (middleOf(ship) + middleOf(rock)) * 0.5, "rock_from_rock", true, 1.4f, true);
    shoot(ship, middleOf(ship), "rock_inside", false, 1.2f, true);
    parkClear(rock, 6, vec2(-0.7, -0.7));
    shoot(ship, (middleOf(ship) + middleOf(rock)) * 0.5, "behind_rock", true, 1.4f, true);
    parkClear(home, 7, vec2(0.7, 0.7));
    shoot(home, (middleOf(ship) + middleOf(home)) * 0.5, "station", true, 1.4f, true);

    const regionKindInfo* dusty = findRegionKind("dusty_moon");
    if (!dusty) return 4;
    w.leaveGrid(ship);
    const int moon = w.addRegionOfKind(*dusty, 4242, vec2(30.0, 0.0));
    w.jumpTo(ship, moon);
    w.bringDown(ship);
    vessel* site = nullptr;
    for (int i = 0; i < w.count(); i++)
        if (&w.at(i) == w.surfaceOf(moon)) site = &w.at(i);
    if (!site) return 5;
    lit.sun = &w.regionAt(moon).sun;
    lit.gameSeconds = 300.0;
    const vec2 over = ship.flight.position;
    for (int k = 0; k < 8; k++)
    {
        if (ship.onGrid) w.leaveGrid(ship);
        ship.flight.position = over;
        ship.flight.heading = k * turning::eighth;
        ship.flight.velocity = vec2(0.0, 0.0);
        ship.flight.holdHere();
        std::string why;
        if (!w.parkHere(ship, &why)) { std::cout << why << std::endl; return 6; }
        for (int i = 0; i < 6000 && !ship.onGrid; i++) sim.step();
        // the player on the ground close in front of it, or (odd ones) behind
        you.placed = true;
        you.vessel = w.numberOf(*site);
        you.deck = -site->deckOffset;
        you.height = double(you.deck * terrainTuning::stepsPerDeck);
        const vec2 middle = middleOf(ship), way = k % 4 == 3 ? vec2(-0.7071, -0.7071) : vec2(0.7071, 0.7071);
        for (double far = 2.0; far < 30.0; far += 0.25)
        {
            const vec2 at = middle + way * far;
            you.position = sf::Vector2f(at - vec2(site->gridOffset.x, site->gridOffset.y));
            bool clear = w.topAt(moon, at) <= 0.01;
            for (const vec2 by : { vec2(0.6, 0.0), vec2(-0.6, 0.0), vec2(0.0, 0.6), vec2(0.0, -0.6) }) clear = clear && w.topAt(moon, at + by) <= 0.01;
            if (clear) break;
        }
        shoot(*site, middle, "moon_" + std::to_string(k * 45), true, 1.2f, true);
        if (k == 3 || k == 6)
        {
            shoot(*site, middle, "moon_" + std::to_string(k * 45) + "_unlit", true, 1.2f, false);
            shoot(ship, middle, "moon_" + std::to_string(k * 45) + "_inside", false, 1.2f, true);
            shoot(ship, middle, "moon_" + std::to_string(k * 45) + "_from_ship", true, 1.2f, true);
        }
    }
    return 0;
}
