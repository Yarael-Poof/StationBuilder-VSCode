// how long woodland takes to draw, and what of it does: one temperate site drawn lit at a few zooms, standing still and
// with the view moving as the player walks, as it is and with parts of it left out. prints a table of ms a frame (to where
// the graphics card has finished), the mean and the slowest. hidden, 1920 x 1080
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <imgui-SFML.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>
#include "content.h"
#include "decks.h"
#include "world.h"
#include "lighting.h"
#include "terrainView.h"
#include "frameTiming.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "";
    const int frames = argc > 2 ? std::atoi(argv[2]) : 60;
    const unsigned W = 1920, H = 1080;
    sf::RenderWindow window(sf::VideoMode(W, H), "woodland", sf::Style::None);
    window.setVisible(false);
    window.setVerticalSyncEnabled(false);
    if (!ImGui::SFML::Init(window)) return 2;
    std::cout << "graphics: " << frameTiming::card() << std::endl;
    textureManager tm;
    content::load("content");
    content::loadArt(tm);
    simulationManager sim;
    world w(tm, sim);
    vessel& home = w.add("Haxel_Port", false);
    decks::derelictStation(home.layout);
    for (int i = 0; i < 3; i++) sim.step();

    lighting::renderer lit;
    auto measure = [&](const char* _name, const char* _kind, bool _grown, bool _air) {
        // (the content as loaded, but for this)
        groundInfo& meadow = *const_cast<groundInfo*>(findGround("meadow"));
        const double strewn = meadow.strewn, woods = meadow.woods;
        if (!_grown) meadow.strewn = meadow.woods = 0.0;
        const int region = w.addRegionOfKind(*findRegionKind(_kind), 91, vec2(0.0, 40.0));
        vessel& ship = w.newShip();
        w.jumpTo(ship, region);
        w.bringDown(ship);
        vessel& site = *const_cast<vessel*>(w.surfaceOf(region));
        const int deck = -site.deckOffset;
        isometricLevel& level = *site.layout.getIsoLevel(float(deck));
        site.layout.setCurrentLevel(deck);
        w.regionAt(region).sun.setTimeOfDay(0.5, 0.0);
        lit.sun = &w.regionAt(region).sun;
        lit.air = _air ? w.airOf(region) : lighting::haze();
        site.groundMesh.update(*site.ground, level, deck, true);
        // where it is thickest: the 32 tiles square with the most to draw
        sf::Vector2i thick(60, 60);
        size_t most = 0;
        for (int y = 40; y <= 200; y += 16)
            for (int x = 33; x <= 193; x += 32)
            {
                size_t n = 0;
                for (int j = 0; j < 32; j++) n += site.groundMesh.vertices(y - 16 + j, x, x + 31);
                if (n > most) { most = n; thick = { x + 16, y }; }
            }
        // the rest of a frame that goes with the size of the land
        {
            auto timed = [&](const char* _what, auto&& _do) {
                const auto t = std::chrono::steady_clock::now();
                for (int i = 0; i < 20; i++) _do();
                std::printf("%-34s %-28s %7.2f ms\n", _name, _what, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count() / 20.0);
            };
            timed("a tick of the simulation", [&] { sim.step(); });
            timed("un-highlighting every tile", [&] { site.layout.highlightAllTiles(sf::Color::White, true); });
            timed("bodies beside", [&] { w.beside(site); });
            timed("tile under the mouse", [&] { pickOnTerrain(level, *site.ground, level.tileCentreWorld(sf::Vector2f(thick)), deck, false); });
        }
        lighting::deck d;
        d.level = &level;
        d.levelIndex = deck;
        d.power = &site.power;
        d.machines = &site.machines;
        d.ground = &site.groundMesh;
        d.builtOnly = true;
        const sf::Vector2f middle = level.tileCentreWorld(sf::Vector2f(thick));
        for (const float zoom : { 1.f, 2.f, 4.f })
            for (const bool moving : { false, true })
            {
                double total = 0.0, slowest = 0.0;
                for (int i = -4; i < frames; i++)
                {
                    const sf::Vector2f at = middle + (moving ? sf::Vector2f(12.f * float(i), 6.f * float(i)) * zoom : sf::Vector2f());
                    window.setView(sf::View(at, sf::Vector2f(float(W), float(H)) * zoom));
                    window.clear();
                    const auto t = std::chrono::steady_clock::now();
                    lit.draw(window, { d }, 1.f / 60.f, false, false);
                    window.setActive(true);
                    frameTiming::finish();
                    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
                    if (i < 0) continue;
                    total += ms;
                    slowest = std::max(slowest, ms);
                }
                std::printf("%-34s zoom out %.0fx  %-8s mean %7.1f  slowest %7.1f ms\n", _name, zoom, moving ? "walking" : "still", total / frames, slowest);
                if (moving)
                {
                    // where the slowest frame's goes, on ground not walked on yet
                    // (then walked again: the ground is made by then)
                    for (const char* ground : { "new", "made" })
                    {
                    std::vector<std::pair<std::string, double>> worst;
                    double worstMs = 0.0;
                    for (int i = 0; i < 40; i++)
                    {
                        window.setView(sf::View(middle - sf::Vector2f(24.f * float(i), 12.f * float(i)) * zoom, sf::Vector2f(float(W), float(H)) * zoom));
                        frameTiming::taken();
                        frameTiming::on = true;
                        lit.draw(window, { d }, 1.f / 60.f, false, false);
                        frameTiming::on = false;
                        const auto parts = frameTiming::taken();
                        double sum = 0.0;
                        for (const auto& [part, ms] : parts) sum += ms;
                        if (i > 0 && sum > worstMs) { worstMs = sum; worst = parts; }
                    }
                    for (const auto& [part, ms] : worst)
                        std::printf("        slowest, %s ground: %-34s %7.2f ms\n", ground, part.c_str(), ms);
                    }
                }
                else
                {
                    // where a standing frame's time goes (waiting for the card after each part, so together a little more)
                    frameTiming::taken();
                    frameTiming::on = true;
                    for (int i = 0; i < 20; i++) lit.draw(window, { d }, 1.f / 60.f, false, false);
                    frameTiming::on = false;
                    for (const auto& [part, ms] : frameTiming::taken())
                        std::printf("        %-34s %7.2f ms\n", part.c_str(), ms / 20.0);
                }
                std::fflush(stdout);
                if (!out.empty() && !moving)
                {
                    sf::Texture shot;
                    shot.create(W, H);
                    shot.update(window);
                    shot.copyToImage().saveToFile(out + "_" + _kind + (_grown ? "" : "_bare") + "_" + std::to_string(int(zoom)) + ".png");
                }
            }
        meadow.strewn = strewn;
        meadow.woods = woods;
    };
    measure("woodland", "temperate_world", true, false);
    measure("woodland with haze", "temperate_world", true, true);
    measure("the same land, nothing growing", "temperate_world", false, false);
    measure("a coast", "temperate_coast", true, true);
    measure("a wetland in the rain", "temperate_wetland", true, true);
    measure("a dusty moon", "dusty_moon", true, false);
    ImGui::SFML::Shutdown();
    return 0;
}
