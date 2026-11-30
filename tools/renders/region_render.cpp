// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// the region grid on screen: the derelict station with a test asteroid and a parked ship beside it, drawn together (lit,
// and unlit); the nav map of the region; and the view from the asteroid. hidden window, 1920 x 1080
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <imgui-SFML.h>
#include <iostream>
#include "content.h"
#include "decks.h"
#include "world.h"
#include "navView.h"
#include "lineArt.h"
#include "lighting.h"
#include "exteriorView.h"
#include "uiTheme.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "region";
    const unsigned W = 1920, H = 1080;
    sf::RenderWindow window(sf::VideoMode(W, H), "region render", sf::Style::None);
    window.setVisible(false);
    if (!ImGui::SFML::Init(window, false)) return 2;
    ImGui::GetIO().IniFilename = nullptr;
    ImFontConfig crisp;
    crisp.OversampleH = 1; crisp.OversampleV = 1; crisp.PixelSnapH = true;
    ImFont* font = ImGui::GetIO().Fonts->AddFontFromFileTTF(uiTheme::fontFile, uiTheme::fontSize(1.f), &crisp, ImGui::GetIO().Fonts->GetGlyphRangesDefault());
    if (!font || !ImGui::SFML::UpdateFontTexture()) return 3;
    {
        ImGuiStyle& style = ImGui::GetStyle();
        style.WindowPadding = ImVec2(0, 0); style.WindowMinSize = ImVec2(1, 1); style.FramePadding = ImVec2(0, 0); style.ItemSpacing = ImVec2(0, 0);
    }
    uiTheme::apply();

    textureManager tm;
    content::load("content");
    content::loadArt(tm);
    simulationManager sim;
    world w(tm, sim);
    vessel& home = w.add("Haxel_Port", false);
    decks::derelictStation(home.layout);
    for (int i = 0; i < 5; i++) sim.step();
    vessel& rock = w.addAsteroid(0, 11);
    vessel& ship = w.newShip();
    for (int i = 0; i < 5; i++) sim.step();
    // the ship parked just in front of the station's room, the nearest place it fits
    sf::Vector2i place(13, 21);
    for (int ring = 0; ring < 30; ring++)
    {
        bool found = false;
        for (int dy = -ring; dy <= ring && !found; dy++)
            for (int dx = -ring; dx <= ring && !found; dx++)
                if (std::max(std::abs(dx), std::abs(dy)) == ring && !w.overlapping(ship, sf::Vector2i(13 + dx, 21 + dy), 0, 1))
                {
                    place = sf::Vector2i(13 + dx, 21 + dy);
                    found = true;
                }
        if (found) break;
    }
    w.placeOnGrid(ship, place, 0);
    std::cout << "asteroid at " << rock.gridOffset.x << "," << rock.gridOffset.y << ", ship parked at " << place.x << "," << place.y << "\n";
    for (int i = 0; i < w.count(); i++)
        lineArt::update(w.at(i).layout, tm);
    for (int i = 0; i < 30; i++) sim.step();

    lighting::renderer lit;
    navMap nav;
    auto drawDeckView = [&](vessel& _viewed, sf::Vector2f _centre, float _zoom, bool _lit) {
        window.setView(sf::View(_centre, sf::Vector2f(float(W), float(H)) * _zoom));
        window.clear(sf::Color::Black);
        const int deck = 0;
        std::vector<lighting::deck> shown;
        lighting::deck own;
        own.level = _viewed.layout.getIsoLevel(0.f);
        own.levelIndex = deck;
        own.power = &_viewed.power;
        own.machines = &_viewed.machines;
        shown.push_back(own);
        _viewed.layout.highlightAllTiles(sf::Color::White);
        for (const besideVessel& b : w.beside(_viewed))
        {
            const int theirDeck = deck - b.deckOffset;
            if (theirDeck < 0 || theirDeck >= b.other->layout.getLayerListSize())
                continue;
            isometricLevel* theirs = b.other->layout.getIsoLevel(float(theirDeck));
            lighting::deck d;
            d.level = theirs;
            d.levelIndex = theirDeck;
            d.offset = b.offset;
            d.moved.translate(own.level->tileCentreWorld(sf::Vector2f(float(1 + b.offset.x), float(1 + b.offset.y))) - theirs->tileCentreWorld(sf::Vector2f(1.f, 1.f)));
            d.builtOnly = true;
            d.power = &b.other->power;
            d.machines = &b.other->machines;
            b.other->layout.highlightAllTiles(sf::Color::White);
            shown.push_back(d);
        }
        lit.options.enabled = _lit;
        if (!lit.draw(window, shown, 1.f / 60.f, false, false))
        {
            std::vector<gridDeck> together;
            for (const lighting::deck& d : shown)
                together.push_back({ d.level, d.offset, d.moved, d.builtOnly, nullptr });
            drawDecksTogether(window, together);
        }
    };
    auto save = [&](const std::string& _name) {
        sf::Texture capture;
        capture.create(W, H);
        capture.update(window);
        capture.copyToImage().saveToFile(out + "_" + _name + ".png");
    };

    const sf::Vector2f middle = home.layout.getIsoLevel(0.f)->tileCentreWorld(sf::Vector2f(26.f, 26.f));
    // lit: a few frames so the lights settle
    for (int i = 0; i < 4; i++)
        drawDeckView(home, middle, 1.1f, true);
    save("lit");
    drawDeckView(home, middle, 1.1f, false);
    save("unlit");
    // from the asteroid: the station beside it
    w.setViewed(w.numberOf(rock));
    const sf::Vector2f rockMiddle = rock.layout.getIsoLevel(0.f)->tileCentreWorld(sf::Vector2f(9.f, 9.f));
    for (int i = 0; i < 4; i++)
        drawDeckView(rock, rockMiddle, 0.8f, true);
    save("from_asteroid");
    // from outside: the station, the asteroid and the parked ship
    {
        window.setView(sf::View(home.layout.getIsoLevel(0.f)->tileCentreWorld(sf::Vector2f(26.f, 22.f)), sf::Vector2f(float(W), float(H)) * 1.2f));
        window.clear(sf::Color::Black);
        std::vector<exteriorView::alongside> outside;
        for (const besideVessel& b : w.beside(home))
            outside.push_back({ &b.other->layout, b.offset, b.deckOffset });
        exteriorView::draw(window, home.layout, -1, outside);
        save("exterior");
    }
    // the nav map
    w.setViewed(0);
    window.setView(window.getDefaultView());
    nav.picked = w.numberOf(rock);
    for (int i = 0; i < 3; i++)
    {
        ImGui::SFML::Update(window, sf::seconds(1.f / 60.f));
        window.clear(sf::Color::Black);
        nav.draw(w, 1.f, font);
        nav.drawPanel(w, 8.f, 1.f, font);
        ImGui::SFML::Render(window);
    }
    save("nav");
    // the sector map: home, Rock field, a test region, and the ship in transit to Rock field
    w.startingRegions(12345);
    w.addTestRegion(99);
    std::string why;
    if (!w.travelTo(ship, 1, &why))
        std::cout << "travel refused: " << why << std::endl;
    for (int i = 0; i < 3000 && ship.travel.phase == 1; i++) sim.step();
    for (int i = 0; i < 1100; i++) sim.step();
    std::cout << "ship: phase " << ship.travel.phase << ", " << ship.travel.secondsLeft << " s left" << std::endl;
    nav.sector = true;
    nav.picked = w.numberOf(ship);
    for (int i = 0; i < 3; i++)
    {
        ImGui::SFML::Update(window, sf::seconds(1.f / 60.f));
        window.clear(sf::Color::Black);
        nav.draw(w, 1.f, font);
        nav.drawPanel(w, 8.f, 1.f, font);
        ImGui::SFML::Render(window);
    }
    save("sector");
    ImGui::SFML::Shutdown();
    std::cout << "done\n";
    return 0;
}
