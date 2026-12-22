// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// the exterior view (O) of a three-deck station with things mounted outside, a ship and an asteroid beside it, unlit and
// lit, and seen from the ship; then the deck view with its guides (the area
// edge, the hull of the deck below) and the Decks panel
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <imgui-SFML.h>
#include <iostream>
#include "station.h"
#include "tileCatalogue.h"
#include "content.h"
#include "decks.h"
#include "exteriorView.h"
#include "lineArt.h"
#include "world.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "exterior.png";
    const unsigned W = 1700, H = 1000;
    sf::RenderWindow window(sf::VideoMode(W, H), "exterior render", sf::Style::None);
    window.setVisible(false);
    if (!ImGui::SFML::Init(window, false)) return 2;
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().Fonts->AddFontFromFileTTF("arial.ttf", 14.f);
    ImFont* panel = ImGui::GetIO().Fonts->AddFontFromFileTTF("arial.ttf", 19.f);
    if (!ImGui::SFML::UpdateFontTexture()) return 3;
    textureManager tm;
    content::load("content");
    content::loadArt(tm);
    simulationManager sim;
    world w(tm, sim);
    vessel& home = w.add("Haxel_Port", false);
    station& st = home.layout;
    decks::startingStation(st);
    isometricLevel& lowest = *st.getIsoLevel(0);
    isometricLevel& middle = *st.getIsoLevel(1);
    auto put = [](isometricLevel& _l, int _x, int _y, const char* _key, const std::string& _settings = "") {
        if (!_l.addObjectToTile(sf::Vector2f(float(_x), float(_y)), _key, _settings)) std::cout << "refused " << _key << " at " << _x << "," << _y << "\n";
    };
    // a wing on the lowest deck, open on one side (no walls), so the exterior shows an open edge
    decks::addArea(lowest, sf::Vector2i(30, 21), sf::Vector2i(38, 26));
    for (int y = 22; y <= 25; y++) for (int x = 30; x <= 33; x++) put(lowest, x, y, "floor");
    // outside the room: radiators below it, a solar array to its left, a jetty to the wing's right
    put(lowest, 21, 28, "radiatorPanel");
    put(lowest, 26, 28, "radiatorPanel");
    put(lowest, 16, 22, "solarArray", "r=2");
    put(lowest, 35, 23, "dockingJetty");
    // the middle deck: a smaller walled room over the lowest one's
    for (int y = 21; y <= 26; y++) for (int x = 20; x <= 27; x++) put(middle, x, y, "floor");
    for (int x = 20; x <= 27; x++) { put(middle, x, 21, "wallUR"); put(middle, x, 26, "wallLL"); }
    for (int y = 21; y <= 26; y++) { put(middle, 20, y, "wallUL"); put(middle, 27, y, "wallLR"); }
    // a top deck: a round one, with a little tower and a solar array on the middle deck's roof
    const int top = st.insertNewIsoLevel(2, 48, 48);
    isometricLevel& upper = *st.getIsoLevel(float(top));
    decks::setArea(upper, decks::shapeTiles(decks::shape::ellipse, sf::Vector2i(12, 10), sf::Vector2i(24, 24)));
    for (int y = 22; y <= 24; y++) for (int x = 22; x <= 24; x++) put(upper, x, y, "floor");
    for (int x = 22; x <= 24; x++) { put(upper, x, 22, "wallUR"); put(upper, x, 24, "wallLL"); }
    for (int y = 22; y <= 24; y++) { put(upper, 22, y, "wallUL"); put(upper, 24, y, "wallLR"); }
    put(upper, 26, 24, "solarArray");
    vessel& ship = w.newShip();
    vessel& rock = w.addAsteroid(0, 11);
    for (int i = 0; i < 5; i++) sim.step();
    // the ship parked at the nearest clear place to the room's front, a deck up; the asteroid a deck down behind
    auto park = [&](vessel& _v, sf::Vector2i _near, int _deck) {
        w.leaveGrid(_v);
        for (int ring = 0; ring < 40; ring++)
            for (int dy = -ring; dy <= ring; dy++)
                for (int dx = -ring; dx <= ring; dx++)
                    if (std::max(std::abs(dx), std::abs(dy)) == ring && !w.overlapping(_v, _near + sf::Vector2i(dx, dy), _deck, 1))
                    {
                        w.placeOnGrid(_v, _near + sf::Vector2i(dx, dy), _deck);
                        return;
                    }
    };
    park(ship, sf::Vector2i(14, 22), 1);
    park(rock, sf::Vector2i(2, 14), -1);
    for (int i = 0; i < 30; i++) sim.step();
    for (int i = 0; i < w.count(); i++) lineArt::update(w.at(i).layout, tm);
    lighting::renderer lit;
    lit.sun = &w.regionAt(0).sun;
    lit.outside = true;
    auto outside = [&](vessel& _from, int _deck, bool _lit) {
        _from.layout.setCurrentLevel(_deck);
        _from.layout.highlightAllTiles(sf::Color::White);
        const std::vector<lighting::deck> shown = exteriorView::toDraw(_from, _deck, exteriorView::stackOf(_from, _deck, w.beside(_from), true, true), true, true);
        lit.options.enabled = _lit;
        if (lit.draw(window, shown, 1.f / 60.f, false, false))
            return;
        std::vector<gridDeck> together;
        for (const lighting::deck& d : shown)
            together.push_back({ d.level, d.offset, d.moved, d.builtOnly, nullptr, d.ground });
        drawDecksTogether(window, together);
    };

    sf::View view = window.getDefaultView();
    view.setCenter(st.getIsoLevel(0.f)->tileCentreWorld(sf::Vector2f(25.f, 24.f)) + sf::Vector2f(-60.f, -40.f));
    view.zoom(0.85f);
    window.setView(view);
    deckPanel decksPanel;
    for (int pass = 0; pass < 5; pass++)
    {
        if (pass == 1) { st.setCurrentLevel(1); decksPanel.toggle(); }
        if (pass == 2) { st.setCurrentLevel(0); }
        // (0 unlit, 3 lit; 4 lit, seen from the ship)
        window.setView(view);
        if (pass == 4)
        {
            sf::View from = view;
            from.setCenter(ship.layout.getIsoLevel(0.f)->tileCentreWorld(sf::Vector2f(12.f, 12.f)));
            window.setView(from);
        }
        for (int frame = 0; frame < 4; frame++)
        {
            ImGui::SFML::Update(window, sf::seconds(1.f / 60.f));
            st.highlightAllTiles(sf::Color::White);
            window.clear(sf::Color::Black);
            if (pass == 0 || pass >= 3)
            {
                outside(pass == 4 ? ship : home, 0, pass >= 3);
                const exteriorView::stackDeck hovered{ &home, 1 };
                exteriorView::drawLegend(pass == 4 ? ship.layout : st, &hovered, 10.f, 1.2f, panel);
            }
            else
            {
                st.drawLayer(window, st.getCurrentLevel());
                decks::drawGuides(window, st, false);
                decksPanel.draw(st, 1.2f, panel);
            }
            ImGui::SFML::Render(window);
            if (frame == 3)
            {
                sf::Texture capture;
                capture.create(W, H);
                capture.update(window);
                capture.copyToImage().saveToFile(out.substr(0, out.size() - 4) + "_" + std::to_string(pass) + ".png");
            }
            window.display();
        }
    }
    ImGui::SFML::Shutdown();
    return 0;
}
