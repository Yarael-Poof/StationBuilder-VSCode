// built by CMake (tools/renders/CMakeLists.txt): run from the game's folder (StationBuilder/)
// a planet as a ship sees it (planetView.h), drawn as main.cpp does: in sight from transit, from orbit, on the way down to
// its landing site, over the site's edge and landing, for each kind of world. it fails if the shaders don't work here. after
// the output prefix: "only <kind>" draws just that one; "smooth <kind>" draws the whole way down, small, and fails if the
// picture jumps; "film <kind>" saves every frame of one landing. and "night" after any of them
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <imgui-SFML.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <iostream>
#include "content.h"
#include "decks.h"
#include "exteriorView.h"
#include "lineArt.h"
#include "planetView.h"
#include "shipView.h"
#include "surroundings.h"
#include "uiTheme.h"
#include "world.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "planet";
    const std::string film = argc > 3 && std::string(argv[2]) == "film" ? argv[3] : "";
    const bool night = argc > 4 && std::string(argv[4]) == "night";
    const bool measure = argc > 3 && std::string(argv[2]) == "smooth";
    const sf::Vector2u size(measure ? 800 : 1600, measure ? 450 : 900);
    sf::RenderWindow window(sf::VideoMode(size.x, size.y), "planet render", sf::Style::None);
    window.setVisible(false);
    if (!ImGui::SFML::Init(window, false)) return 2;
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().Fonts->AddFontFromFileTTF(uiTheme::fontFile, uiTheme::fontSize(1.f));
    if (!ImGui::SFML::UpdateFontTexture()) return 3;
    uiTheme::apply();
    textureManager tm;
    content::load("content");
    content::loadArt(tm);
    simulationManager sim;
    world w(tm, sim);
    vessel& home = w.add("Haxel_Port", false);
    decks::startingStation(home.layout);
    w.placeOnGrid(home, { 0, 0 }, 0);
    vessel& ship = w.newShip();
    for (int i = 0; i < 20; i++) sim.step();
    lineArt::update(ship.layout, tm);

    lighting::renderer lit;
    surroundings::painter round;
    shipView::starfield stars;
    planetView::painter planets;
    int failures = 0;
    if (!planets.ready())
    {
        std::cout << "FAIL the shaders don't work" << std::endl;
        return 1;
    }
    const float zoom = measure ? 3.f : 1.5f;
    // one frame, as main.cpp draws it. _lag: game seconds behind the last tick
    auto draw = [&](double _lag, sf::Vector2f _off = {}) {
        ImGui::SFML::Update(window, sf::seconds(1.f / 60.f));
        ship.layout.turnTo(shipView::turns(ship) ? shipView::headingFor(ship.flight.heading, ship.layout.getHeading()) : 0);
        const auto m = ship.flight.centreOnGrid();
        const sf::View view(ship.layout.getIsoLevel(0.f)->tileCentreWorld(sf::Vector2f(float(m.x), float(m.y))) + _off, sf::Vector2f(size) * zoom);
        window.setView(view);
        lit.sun = ship.region >= 0 ? &w.regionAt(ship.region).sun : nullptr;
        lit.air = w.airOf(ship.region);
        lit.gameSeconds = w.gameSeconds();
        const planetView::look planet = planetView::lookOf(w, ship, _lag);
        lighting::sunlight nearingSun = planetView::sunOn(w, planet);
        if (ship.region < 0 && planet.on)
            lit.sun = &nearingSun;
        planetView::place at;
        if (planet.on)
        {
            planets.takePicture(window, w, ship, 0, planet, lit.options);
            at = planets.placeOf(w, ship, 0, planet, view, size, 0.0);
        }
        window.clear(sf::Color::Black);
        const bool starry = ship.aloft() || shipView::inSpace(w, ship);
        if (starry) stars.draw(window);
        if (planet.on)
        {
            planets.drawGlobe(window, w, planet, at);
            planets.drawMarker(w, planet, at, 1.f);
        }
        ship.layout.highlightAllTiles(sf::Color::White);
        const auto about = surroundings::around(w, ship, 0, true, true, true, planet.on ? at.ground : view, _lag);
        auto shown = exteriorView::toDraw(ship, 0, exteriorView::stackOf(ship, 0, about.together, true, true), true, true);
        for (auto& d : shown) d.builtOnly = true;
        const bool ownDay = ship.region >= 0 && w.regionAt(ship.region).sun.moves();
        lit.outside = !ownDay || ship.aloft();
        lit.outsideShare = ownDay ? planetView::spaceShare(planet) : 1.f;
        if (planet.on)
        {
            window.setView(at.ground);
            if (ship.aloft())
            {
                const float share = planetView::painter::airShare(planet, at);
                lit.air.all *= share;
                lit.air.low *= share;
                lit.air.rain *= share;
            }
        }
        round.draw(window, about, false, lit, 0.016f, false);
        if (planet.on)
        {
            window.setView(view);
            planets.drawLand(window, w, ship, planet, at);
        }
        lit.casters = about.casters;
        lit.overGround = about.overGround;
        lit.floorOverGround = about.floorOverGround;
        lit.overBackdrop = true;
        lit.draw(window, shown, 0.016f, false, false);
        if (planet.on)
            planets.drawHeat(window, w, planet, lit.covered());
        round.draw(window, about, true, lit, 0.016f, false);
        ImGui::SFML::Render(window);
    };
    auto grab = [&]() {
        window.setActive(true);
        sf::Texture picture;
        picture.create(size.x, size.y);
        picture.update(window);
        return picture.copyToImage();
    };
    auto save = [&](const std::string& _name) {
        grab().saveToFile(out + "_" + _name + ".png");
        std::cout << "saved " << _name << std::endl;
    };
    // how different two pictures are, of 255
    auto apart = [&](const sf::Image& _a, const sf::Image& _b) {
        double sum = 0.0;
        const sf::Uint8 *a = _a.getPixelsPtr(), *b = _b.getPixelsPtr();
        for (size_t i = 0; i < size_t(size.x) * size.y * 4; i += 4)
            sum += std::abs(a[i] - b[i]) + std::abs(a[i + 1] - b[i + 1]) + std::abs(a[i + 2] - b[i + 2]);
        return sum / (3.0 * size.x * size.y);
    };

    int row = 0;
    const std::string only = argc > 3 ? argv[3] : "";
    const std::vector<std::string> kinds = only.empty() ? std::vector<std::string>{ "temperate_world", "dusty_moon", "ice_moon", "temperate_coast", "temperate_isles", "temperate_wetland" }
        : std::vector<std::string>{ only };
    for (const std::string& kind : kinds)
    {
        const regionKindInfo* info = findRegionKind(kind);
        if (!info) { std::cout << "no kind " << kind << std::endl; continue; }
        const int region = w.addRegionOfKind(*info, 4242, vec2(30.0, 10.0 * row++));
        // coming in from transit
        ship.travel = travelPlan();
        ship.travel.from = 0;
        ship.travel.to = region;
        ship.travel.phase = 2;
        ship.travel.seconds = 60.0;
        ship.orbit = orbitPlan();
        ship.onGrid = false;
        ship.region = -1;
        const vec2 way(30.0, 10.0 * (row - 1));
        const vec2 nose = ship.flight.forwards();
        ship.flight.heading = std::atan2(way.y, way.x) - std::atan2(nose.y, nose.x);
        int number = 0;
        auto frame = [&](double _lag) {
            draw(_lag);
            char name[32];
            std::snprintf(name, sizeof(name), "%04d", number++);
            grab().saveToFile(out + "_" + name + ".jpg");
        };
        for (double left : { 9.0, 6.0, 3.0, 0.5 })
        {
            if (!film.empty() || measure) break;
            ship.travel.secondsLeft = left;
            draw(0.0);
            draw(0.0);
            char name[64];
            std::snprintf(name, sizeof(name), "transit%02.0f_", left);
            save(name + kind);
        }
        ship.travel.secondsLeft = film.empty() ? 0.15 : 9.0;
        for (int i = 0; i < 4000 && !ship.orbiting(); i++)
        {
            sim.step();
            if (!film.empty() && ship.region < 0)
                for (int k = 2; k >= 0; k--) frame(0.1 * k / 3.0);
        }
        const bool there = ship.orbiting();
        if (!there) { std::cout << "FAIL it didn't come into orbit" << std::endl; return 1; }
        if (w.regionAt(region).sun.moves())
            w.regionAt(region).sun.setTimeOfDay(night ? 0.8 : 0.42, w.gameSeconds());
        for (int i = 0; i < 2; i++) draw(0.0);
        if (film.empty()) save("orbit_" + kind);
        if (!film.empty()) for (int i = 0; i < 15; i++) { sim.step(); for (int k = 2; k >= 0; k--) frame(0.1 * k / 3.0); }
        std::string why;
        if (!w.parkHere(ship, &why)) { std::cout << "FAIL can't land: " << why << std::endl; return 1; }
        // down, ten ticks a second. measuring, two frames a tick: each pair is about as different as the pair before.
        // else only a few on the way (the site's picture is made first, a part a frame)
        const std::vector<double> stops = { 0.12, 0.25, 0.34, 0.45, 0.55, 0.66, 0.75, 0.82, 0.88, 0.94 };
        size_t stop = 0;
        sf::Image last;
        std::vector<double> steps, downs;
        double slowest = 0.0, total = 0.0;
        int frames = 0;
        // (measuring, a little further: over the site it is drawn as it is anywhere)
        for (int after = 0; ship.aloft() || (measure && after < 4); after += !ship.aloft())
        {
            sim.step();
            if (measure)
                ship.height = dockTuning::overGround;   // (kept from sinking on: that moves the ground a pixel a tick)
            const int each = film.empty() ? 2 : 3;
            if (film.empty() && !measure)
            {
                if (frames < 12 || (stop < stops.size() && ship.orbit.down >= stops[stop]))
                {
                    const auto from = std::chrono::steady_clock::now();
                    draw(0.0);
                    window.setActive(true);
                    grab();
                    slowest = std::max(slowest, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count());
                    frames++;
                }
            }
            else for (int k = each - 1; k >= 0; k--)
            {
                const double lag = 0.1 * k / each;
                if (!film.empty()) { frame(lag); continue; }
                const auto from = std::chrono::steady_clock::now();
                draw(lag);
                const sf::Image now = grab();
                const double took = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
                slowest = std::max(slowest, took);
                total += took;
                frames++;
                if (last.getSize().x)
                {
                    steps.push_back(apart(now, last));
                    downs.push_back(planetView::lookOf(w, ship, lag).down);
                }
                last = now;
            }
            if (film.empty() && !measure && ship.aloft() && stop < stops.size() && ship.orbit.down >= stops[stop])
            {
                char name[32];
                std::snprintf(name, sizeof(name), "down%02.0f_", stops[stop++] * 100.0);
                save(name + kind);
            }
        }
        if (measure)
        {
            double worst = 0.0, where = 0.0;
            for (size_t i = 2; i + 2 < steps.size(); i++)
            {
                const double usual = (steps[i - 2] + steps[i - 1] + steps[i + 1] + steps[i + 2]) / 4.0;
                // (clouds rush past as the ship goes through them: more is allowed where much moves anyway)
                if (const double jump = steps[i] - usual * 1.5; jump > worst) { worst = jump; where = downs[i]; }
            }
            const bool ok = worst < 3.0;
            failures += !ok;
            std::cout << kind << ": " << total / std::max(frames, 1) << " ms a frame on the way down, the slowest " << slowest << std::endl;
            std::cout << (ok ? "PASS " : "FAIL ") << kind << ": no jump on the way down (the worst " << worst << " of 255, at " << where << " of the way)" << std::endl;
            break;
        }
        if (film.empty())
        {
            std::cout << kind << ": " << "the slowest frame " << slowest << " ms" << std::endl;
            draw(0.0);
            save("over_" + kind);
            // over the site's edge
            const vec2 was = ship.flight.position;
            ship.parking = false;
            ship.flight.position = was + vec2(230.0, 40.0);
            ship.flight.holdHere();
            for (int i = 0; i < 12; i++) draw(0.0);
            save("edge_" + kind);
            ship.flight.position = was;
            ship.flight.holdHere();
            w.parkHere(ship);
        }
        bool dusted = false;
        for (int i = 0; i < 3000 && !ship.onGrid; i++)
        {
            sim.step();
            if (!film.empty())
                for (int k = 2; k >= 0; k--) frame(0.1 * k / 3.0);
            else if (!dusted && ship.parking && ship.height - ship.parkDeck < 0.7)
            {
                draw(0.0);
                save("dust_" + kind);
                dusted = true;
            }
        }
        std::cout << kind << (ship.onGrid ? ": landed" : ": not landed ") << ship.orbit.note << std::endl;
        for (int i = 0; i < 30 && !film.empty(); i++) frame(0.0);
        if (ship.onGrid)
        {
            draw(0.0);
            if (film.empty()) save("landed_" + kind);
            w.leaveGrid(ship);
        }
    }
    return failures ? 1 : 0;
}
