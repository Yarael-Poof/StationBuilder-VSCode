// a ship under way with the stars going past (shipView.h): outside at rest, slow, fast and drifting sideways, inside, in
// transit, and unlit; with the flight strip. then turned to each of the eight headings, outside and inside, on one sheet each
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <imgui-SFML.h>
#include <iostream>
#include "content.h"
#include "decks.h"
#include "exteriorView.h"
#include "helm.h"
#include "player.h"
#include "tileCatalogue.h"
#include "lineArt.h"
#include "shipView.h"
#include "uiTheme.h"
#include "world.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "shipview";
    sf::RenderWindow window(sf::VideoMode(1600, 900), "ship view render", sf::Style::None);
    window.setVisible(false);
    if (!ImGui::SFML::Init(window, false)) return 2;
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().Fonts->AddFontFromFileTTF("arial.ttf", 14.f);
    ImFont* panel = ImGui::GetIO().Fonts->AddFontFromFileTTF(uiTheme::fontFile, uiTheme::fontSize(1.f));
    if (!ImGui::SFML::UpdateFontTexture()) return 3;
    uiTheme::apply();
    textureManager tm;
    content::load("content");
    content::loadArt(tm);
    simulationManager sim;
    world w(tm, sim);
    vessel& home = w.add("Haxel_Port", false);
    decks::startingStation(home.layout);
    w.addTestRegion(5);
    vessel& ship = w.newShip();
    for (int i = 0; i < 30; i++) sim.step();
    lineArt::update(ship.layout, tm);
    flightSystem& f = ship.flight;
    f.heading = 0.0;
    f.goTo(f.position + vec2(-700.0, 0.0));
    for (int i = 0; i < 10; i++) sim.step();
    f.heading = 0.0;

    lighting::renderer lit;
    shipView::starfield stars;
    const sf::Vector2<double> middle = f.centreOnGrid();
    sf::View view = window.getDefaultView();
    view.setCenter(ship.layout.getIsoLevel(0.f)->tileCentreWorld(sf::Vector2f(float(middle.x), float(middle.y))));
    struct shot { const char* name; vec2 velocity; bool outside, lit, transit; };
    for (const shot& s : { shot{ "rest", vec2(0.0, 0.0), true, true, false }, shot{ "slow", vec2(-4.0, 0.0), true, true, false },
        shot{ "fast", vec2(-40.0, 0.0), true, true, false }, shot{ "sideways", vec2(0.0, 20.0), true, true, false },
        shot{ "inside", vec2(-20.0, 0.0), false, true, false }, shot{ "unlit", vec2(-20.0, 0.0), true, false, false },
        shot{ "transit", vec2(0.0, 0.0), true, true, true } })
    {
        f.velocity = s.velocity;
        if (s.transit)
        {
            ship.region = -1;
            ship.travel.phase = 2;
            ship.travel.from = 0;
            ship.travel.to = 1;
            ship.travel.secondsLeft = 42.0;
            // (a quarter turn round, and drawn so)
            f.docked = true;
            f.heading = 3.14159265358979 / 2.0;
            const vec2 nose = f.directionToArea(f.forwards());
            f.velocity = nose * travelTuning::cruise;
            shipView::attitude at;
            at.update(ship, false, 0.f, true);
            ship.layout.turnTo(at.heading);
            lineArt::update(ship.layout, tm);
            view.setCenter(ship.layout.getIsoLevel(0.f)->tileCentreWorld(sf::Vector2f(float(middle.x), float(middle.y))));
        }
        window.setView(view);
        window.clear(sf::Color::Black);
        stars.update(shipView::motionOf(ship), 0.4f, view, window.getSize());
        stars.draw(window);
        ship.layout.highlightAllTiles(sf::Color::White);
        const auto shown = exteriorView::toDraw(ship, 0, exteriorView::stackOf(ship, 0, {}, s.outside, s.outside), s.outside, false);
        lit.options.enabled = s.lit;
        lit.overBackdrop = true;
        lit.outside = s.outside;
        if (!lit.draw(window, shown, 1.f / 60.f, false, false))
        {
            std::vector<gridDeck> together;
            for (const lighting::deck& d : shown)
                together.push_back({ d.level, d.offset, d.moved, d.builtOnly, nullptr, d.ground });
            drawDecksTogether(window, together);
        }
        for (int i = 0; i < 2; i++)   // (a window finds its size on its first frame)
        {
            ImGui::SFML::Update(window, sf::seconds(1.f / 60.f));
            shipView::drawStrip(w, ship, 1.f, panel);
            if (i == 0)
                ImGui::EndFrame();
        }
        ImGui::SFML::Render(window);
        sf::Texture grab;
        grab.create(window.getSize().x, window.getSize().y);
        grab.update(window);
        grab.copyToImage().saveToFile(out + "_" + s.name + ".png");
        window.display();
    }
    // the helm's panel (helm.h): offered by the console, held under way near the station, and held while parked
    {
        ship.region = 0;
        ship.travel.phase = 0;
        f.docked = false;
        f.heading = 0.0;
        ship.layout.turnTo(0);
        f.velocity = vec2(3.0, 0.0);
        f.position = home.flight.position + vec2(80.0, 0.0);
        player you;
        you.placed = true;
        you.vessel = w.numberOf(ship);
        const isometricLevel& deck = *ship.layout.getIsoLevel(0.f);
        for (const int i : deck.builtTiles())
            deck.levelTiles[size_t(i)].forEachObject([&](tileObject* _o) {
                if (_o->type && _o->type->helm)
                    you.position = sf::Vector2f(float(i % int(deck.getSizeW()) + 1), float(i / int(deck.getSizeW()) + 1));
            });
        helmControl helm;
        sf::Image sheet;
        sheet.create(1600, 3 * 90);
        for (int k = 0; k < 3; k++)
        {
            if (k == 1)
            {
                helm.take(w, you);
                manualControls keys;
                keys.thrust = 1.0;
                helm.update(w, you, manualControls());
                helm.update(w, you, keys);
            }
            if (k == 2)
            {
                f.holdHere();
                w.placeOnGrid(ship, { 60, 0 }, 0);
                manualControls keys;
                keys.thrust = 1.0;
                helm.update(w, you, keys);
            }
            window.clear(sf::Color(12, 13, 17));
            for (int i = 0; i < 2; i++)
            {
                ImGui::SFML::Update(window, sf::seconds(1.f / 60.f));
                helm.drawPanel(w, you, true, 1.f, panel);
                if (i == 0)
                    ImGui::EndFrame();
            }
            ImGui::SFML::Render(window);
            sf::Texture grab;
            grab.create(window.getSize().x, window.getSize().y);
            grab.update(window);
            sheet.copy(grab.copyToImage(), 0, k * 90, sf::IntRect(0, 810, 1600, 90));
            window.display();
        }
        sheet.saveToFile(out + "_helm.png");
        w.leaveGrid(ship);
    }
    // the eight headings: four across, two down (0 to 3, then 4 to 7)
    ship.region = 0;
    f.velocity = vec2(0.0, 0.0);
    lit.overBackdrop = false;
    for (int kind = 0; kind < 3; kind++)
    {
        const bool outside = kind == 0;
        lit.options.enabled = kind != 2;
        lit.outside = outside;
        sf::Image sheet;
        sheet.create(4 * 800, 2 * 700);
        for (int h = 0; h < 8; h++)
        {
            sf::Clock took;
            ship.layout.turnTo(h);
            lineArt::update(ship.layout, tm);
            isometricLevel& deck = *ship.layout.getIsoLevel(0.f);
            sf::View close(sf::FloatRect(0.f, 0.f, 1600.f / 0.52f, 900.f / 0.52f));
            close.setCenter(deck.tileCentreWorld(sf::Vector2f(float(middle.x), float(middle.y))) + sf::Vector2f(0.f, -10.f));
            window.setView(close);
            window.clear(sf::Color(12, 13, 17));
            auto shown = exteriorView::toDraw(ship, 0, exteriorView::stackOf(ship, 0, {}, outside, outside), outside, false);
            for (lighting::deck& d : shown)
                d.builtOnly = true;
            const float turnedIn = took.restart().asSeconds();
            if (!lit.draw(window, shown, 1.f / 60.f, false, false))
            {
                std::vector<gridDeck> together;
                for (const lighting::deck& d : shown)
                    together.push_back({ d.level, d.offset, d.moved, d.builtOnly, nullptr, d.ground });
                drawDecksTogether(window, together);
            }
            std::cout << "heading " << h << ": turned in " << turnedIn * 1000.f << " ms, drawn in " << took.getElapsedTime().asSeconds() * 1000.f << " ms\n";
            sf::Texture grab;
            grab.create(window.getSize().x, window.getSize().y);
            grab.update(window);
            sheet.copy(grab.copyToImage(), (h % 4) * 800, (h / 4) * 700, sf::IntRect(400, 100, 800, 700));
            window.display();
        }
        sheet.saveToFile(out + (kind == 0 ? "_turned_outside.png" : kind == 1 ? "_turned_inside.png" : "_turned_unlit.png"));
    }
    // a room of all sorts, each turned its own way, at headings 0 to 3
    {
        vessel& room = w.add("All_Sorts", false);
        room.layout.appendNewIsoLevel(12.f, 12.f);
        isometricLevel& deck = *room.layout.getIsoLevel(0.f);
        for (int y = 2; y <= 11; y++)
            for (int x = 2; x <= 11; x++)
            {
                const sf::Vector2f t{ float(x), float(y) };
                deck.addObjectToTile(t, "floor");
                if (x == 2) deck.addObjectToTile(t, y == 6 ? "doorUL" : "wallUL");
                if (y == 2) deck.addObjectToTile(t, "wallUR");
                if (y == 11) deck.addObjectToTile(t, "wallLL");
                if (x == 11) deck.addObjectToTile(t, "wallLR");
            }
        struct thing { const char* key; int x, y, r; };
        for (const thing& t : { thing{ "crusher", 3, 3, 0 }, thing{ "crusher", 5, 3, 1 }, thing{ "magsep", 8, 3, 2 }, thing{ "largeTank", 3, 7, 1 }, thing{ "largeGenerator", 9, 9, 0 },
            thing{ "pump", 6, 6, 0 }, thing{ "pump", 7, 7, 1 }, thing{ "crate", 11, 5, 0 }, thing{ "light", 6, 9, 0 }, thing{ "smelter", 4, 10, 0 }, thing{ "flightConsole", 10, 6, 0 } })
            if (!deck.addObjectToTile({ float(t.x), float(t.y) }, t.key, "r=" + std::to_string(t.r)))
                std::cout << "no room for " << t.key << "\n";
        for (const char* key : { "pipe", "cable", "tube" })
            for (int i = 5; i <= 8; i++)
            {
                const int row = key[0] == 'p' ? 6 : key[0] == 'c' ? 5 : 7;
                deck.addObjectToTile({ float(i), float(row) }, key);
                if (i == 7) deck.addObjectToTile({ 7.f, 8.f }, key);
            }
        lit.options.enabled = false;
        sf::Image sheet;
        sheet.create(1600, 1400);
        for (int h = 0; h < 4; h++)
        {
            room.layout.turnTo(h);
            lineArt::update(room.layout, tm);
            sf::View close(sf::FloatRect(0.f, 0.f, 1600.f / 1.4f, 900.f / 1.4f));
            close.setCenter(deck.tileCentreWorld({ 6.5f, 6.5f }) + sf::Vector2f(0.f, -10.f));
            window.setView(close);
            window.clear(sf::Color(12, 13, 17));
            std::vector<gridDeck> together(1);
            together[0].level = &deck;
            drawDecksTogether(window, together);
            sf::Texture grab;
            grab.create(window.getSize().x, window.getSize().y);
            grab.update(window);
            sheet.copy(grab.copyToImage(), (h % 2) * 800, (h / 2) * 700, sf::IntRect(400, 100, 800, 700));
            window.display();
        }
        sheet.saveToFile(out + "_all_sorts.png");
    }
    // landed, as seen by someone out on the ground beside it, and with its roofs off
    for (const char* key : { "dusty_moon", "temperate_world", "temperate_coast" })
    {
        const regionKindInfo* kind = findRegionKind(key);
        const int number = kind ? w.debugLand(*kind) : -1;
        if (number < 0)
        {
            std::cout << "couldn't land on " << key << "\n";
            continue;
        }
        vessel& down = w.at(number);
        down.layout.turnTo(0);
        for (int i = 0; i < 5; i++) sim.step();
        w.clearGrounds(down.region);
        vessel& site = *const_cast<vessel*>(w.surfaceOf(down.region));
        const auto centre = down.flight.centreOnGrid();
        const int deck = down.deckOffset - site.deckOffset;
        lighting::renderer day;
        day.sun = &w.regionAt(down.region).sun;
        day.air = w.airOf(down.region);
        for (const bool roofs : { true, false })
        {
            sf::View over(sf::FloatRect(0.f, 0.f, 1600.f, 900.f));
            over.setCenter(site.layout.getIsoLevel(float(deck))->tileCentreWorld(sf::Vector2f(float(centre.x), float(centre.y)) + sf::Vector2f(down.gridOffset - site.gridOffset)));
            window.setView(over);
            window.clear(sf::Color::Black);
            site.layout.setCurrentLevel(deck);
            site.layout.highlightAllTiles(sf::Color::White);
            for (int i = 0; i < 2; i++)
                if (!day.draw(window, exteriorView::toDraw(site, deck, exteriorView::stackOf(site, deck, w.beside(site), true, roofs), true, true), 1.f / 60.f, false, false))
                    std::cout << "no lighting\n";
            sf::Texture grab;
            grab.create(window.getSize().x, window.getSize().y);
            grab.update(window);
            grab.copyToImage().saveToFile(out + "_" + key + (roofs ? "" : "_open") + ".png");
            window.display();
        }
    }
    ImGui::SFML::Shutdown();
    return 0;
}
