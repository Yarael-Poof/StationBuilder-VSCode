// the haze on a slope as the player walks up it: the same land with the screen on one deck, then on the next one up (as it
// goes at the top of a ramp), and by day, dusk and in rain. nothing in the two pictures should move: prints how far they
// differ. hidden, 1600 x 900
#include <SFML/Graphics.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include "content.h"
#include "decks.h"
#include "exteriorView.h"
#include "lighting.h"
#include "terrainView.h"
#include "world.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "haze";
    const unsigned W = 1600, H = 900;
    sf::RenderWindow window(sf::VideoMode(W, H), "haze render", sf::Style::None);
    window.setVisible(false);
    textureManager tm;
    content::load("content");
    content::loadArt(tm);
    simulationManager sim;
    world w(tm, sim);
    decks::derelictStation(w.add("Haxel_Port", false).layout);
    int bad = 0, looked = 0;
    for (const char* kind : { "temperate_world", "temperate_coast", "temperate_wetland" })
    {
        if (!findRegionKind(kind))
            continue;
        const int region = w.addRegionOfKind(*findRegionKind(kind), 91, vec2(0.0, 40.0));
        vessel& ship = w.newShip();
        w.jumpTo(ship, region);
        w.bringDown(ship);
        vessel& site = *const_cast<vessel*>(w.surfaceOf(region));
        const terrain& land = *site.ground;
        // a slope up over a deck's height, near water: the lowest such
        sf::Vector2i ramp(0, 0);
        int lowest = 1 << 20;
        for (int y = 40; y <= 200; y++)
            for (int x = 40; x <= 200; x++)
            {
                if (!land.hasGround(x, y))
                    continue;
                const std::array<int, 4> c = land.cornersOf(x, y);
                const int low = *std::min_element(c.begin(), c.end()), high = *std::max_element(c.begin(), c.end());
                if (high - low >= 1 && high % terrainTuning::stepsPerDeck == 0 && low >= land.waterLevel() + 1.0 && low < lowest)
                {
                    lowest = low;
                    ramp = { x, y };
                }
            }
        if (lowest == 1 << 20)
            continue;
        const int under = lowest / terrainTuning::stepsPerDeck;
        std::printf("%s: water at %.1f, the ramp at %d, %d from %d half steps\n", kind, land.waterLevel(), ramp.x, ramp.y, lowest);
        // a ship landed by it, if there is room: what is built is in the haze too
        w.placeOnGrid(ship, site.gridOffset + ramp + sf::Vector2i(-14, -4), under + 1 + site.deckOffset);
        for (const auto& [when, day, rain] : { std::make_tuple("noon", 0.5, 0.f), std::make_tuple("dusk", 0.74, 0.f), std::make_tuple("rain", 0.5, 0.8f), std::make_tuple("clear", 0.5, 0.f) })
        {
            sf::Image shots[3];
            // (the ground from its own deck, from the next, and from the ship beside it)
            for (int from = 0; from < 3; from++)
            {
                vessel& here = from == 2 ? ship : site;
                const int deck = from == 2 ? 0 : under + from;
                lighting::renderer lit;
                w.regionAt(region).sun.setTimeOfDay(day, 0.0);
                lit.sun = &w.regionAt(region).sun;
                lit.air = std::string(when) == "clear" ? lighting::haze() : w.airOf(region);   // (none: what differs without any)
                lit.air.rain = rain;
                here.layout.setCurrentLevel(deck);
                auto shown = exteriorView::toDraw(here, deck, exteriorView::stackOf(here, deck, w.beside(here), true, true), true, true);
                const sf::Vector2i at = from == 2 ? ramp + site.gridOffset - ship.gridOffset : ramp;
                const float up = float(deck + here.deckOffset - site.deckOffset - under) * exteriorView::deckHeight;
                // (off the half pixels, where which of two shows is chance)
                const sf::Vector2f middle = here.layout.getIsoLevel(float(deck))->tileCentreWorld(sf::Vector2f(at)) + sf::Vector2f(0.25f, up + 0.25f);
                window.setView(sf::View(middle, sf::Vector2f(float(W), float(H))));
                window.clear();
                lit.draw(window, shown, 0.f, true, false);
                window.setActive(true);
                sf::Texture grab;
                grab.create(W, H);
                grab.update(window);
                shots[from] = grab.copyToImage();
                shots[from].saveToFile(out + "_" + kind + "_" + when + "_" + (from == 0 ? "below" : from == 1 ? "above" : "ship") + ".png");
            }
            for (int from = 1; from < 3; from++)
            {
                double sum = 0.0;
                int most = 0, over = 0;
                for (unsigned y = 0; y < H; y++)
                    for (unsigned x = 0; x < W; x++)
                    {
                        const sf::Color a = shots[0].getPixel(x, y), b = shots[from].getPixel(x, y);
                        const int d = std::max({ std::abs(a.r - b.r), std::abs(a.g - b.g), std::abs(a.b - b.b) });
                        sum += d;
                        most = std::max(most, d);
                        over += d > 3;
                    }
                const double share = 100.0 * over / (W * H);
                std::printf("  %s, %s: differs by %.2f of 255 on average, %d at most, over 3 on %.2f%% of it\n", when, from == 1 ? "a deck up" : "from the ship", sum / (W * H), most, share);
                looked++;
                bad += share > 1.0;
            }
        }
    }
    std::printf("%d of %d views have haze that moves\n", bad, looked);
    return bad > 0 || looked == 0;
}
