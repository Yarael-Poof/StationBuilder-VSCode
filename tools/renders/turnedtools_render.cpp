// the tools and views on a turned deck: a ship at the odd headings (and one even), with the build menu's ghosts, a blueprint's,
// a copy selection, a picked tile, the deck's guides, and the power, heat, liquid and items views
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <imgui-SFML.h>
#include <iostream>
#include "blueprintTool.h"
#include "buildMenu.h"
#include "content.h"
#include "decks.h"
#include "fluidView.h"
#include "lineArt.h"
#include "logisticsView.h"
#include "powerView.h"
#include "simulation.h"
#include "station.h"
#include "thermalView.h"
#include "tileCatalogue.h"
#include "world.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "turned";
    const unsigned W = 1000, H = 800;
    sf::RenderWindow window(sf::VideoMode(W, H), "turned tools render", sf::Style::None);
    window.setVisible(false);
    if (!ImGui::SFML::Init(window, false)) return 2;
    ImGui::GetIO().IniFilename = nullptr;
    ImFont* panel = ImGui::GetIO().Fonts->AddFontFromFileTTF("arial.ttf", 16.f);
    if (!ImGui::SFML::UpdateFontTexture()) return 3;
    textureManager tm;
    content::load("content");
    content::loadArt(tm);

    simulationManager sim;
    world w(tm, sim);
    vessel& home = w.add("Home", false);
    decks::startingStation(home.layout);
    vessel& ship = w.newShip();
    for (int i = 0; i < 40; i++) sim.step();
    isometricLevel& deck = *ship.layout.getIsoLevel(0.f);
    const auto middle = ship.flight.centreOnGrid();
    std::cout << "deck " << deck.getSizeW() << " x " << deck.getSizeH() << ", ship's middle " << middle.x << "," << middle.y << "\n";

    std::vector<std::string> problems;
    const std::vector<blueprint> library = blueprints::loadAll("blueprints", problems);
    const blueprint* iron = nullptr;
    for (const blueprint& b : library) if (b.name == "Ice to water") iron = &b;

    struct shot { const char* what; int heading; };
    const shot shots[] = { { "wall", 1 }, { "machine", 3 }, { "blueprint", 5 }, { "copy", 2 }, { "power", 1 }, { "heat", 3 }, { "liquid", 5 }, { "items", 7 } };
    sf::Image sheet;
    sheet.create(4 * W, 2 * H);
    int n = 0;
    for (const shot& s : shots)
    {
        const std::string what = s.what;
        ship.layout.turnTo(s.heading);
        lineArt::update(ship.layout, tm);
        buildMenu menu;
        menu.setScale(1.f, panel);
        blueprintTool tool("blueprints");
        const sf::Vector2i at(int(middle.x), int(middle.y));
        if (what == "blueprint" && iron) tool.startPlacing(*iron);
        if (what == "copy")
        {
            tool.startSelecting();
            tool.update(ship.layout, at - sf::Vector2i(2, 1), true, true, true, false);
            tool.update(ship.layout, at + sf::Vector2i(1, 1), true, false, false, false);
        }
        sf::View view(sf::FloatRect(0.f, 0.f, W / 1.5f, H / 1.5f));
        view.setCenter(deck.tileCentreWorld(sf::Vector2f(float(middle.x), float(middle.y))));
        window.setView(view);
        for (int frame = 0; frame < 3; frame++)
        {
            ImGui::SFML::Update(window, sf::seconds(1.f / 60.f));
            ship.layout.highlightAllTiles(sf::Color::White);
            tool.highlight(ship.layout, at, true);
            window.clear(sf::Color(12, 13, 17));
            ship.layout.drawLayer(window, 0);
            if (what == "wall" || what == "machine")
            {
                // (inside the room, and a pump on its pipe)
                menu.select(what == "wall" ? "wallUL" : "crusher");
                if (frame == 0) menu.rotate();
                menu.draw(&tm, s.heading);
                menu.drawGhost(window, &deck, at + sf::Vector2i(-2, 2), &tm);
                buildMenu pump;
                pump.select("pump");
                pump.drawGhost(window, &deck, at + sf::Vector2i(-3, -1), &tm);
                decks::drawGuides(window, ship.layout, true);
            }
            tool.drawGhost(window, ship.layout, tm, at + sf::Vector2i(-1, 1), true);
            if (what == "power") powerView::drawOverlay(ship.power, 0, &deck, window, 0.3);
            if (what == "heat") thermalView::drawOverlay(ship.heat, 0, &deck, window);
            if (what == "liquid") fluidView::drawOverlay(ship.liquid, 0, &deck, window, 0.3, panel);
            if (what == "items") logisticsView::drawOverlay(ship.items, 0, &deck, window, 0.3, panel, nullptr);
            ImGui::GetForegroundDrawList()->AddText(ImVec2(12.f, 10.f), IM_COL32(255, 255, 255, 255), (what + ", heading " + std::to_string(s.heading)).c_str());
            ImGui::SFML::Render(window);
            if (frame == 2)
            {
                sf::Texture grab;
                grab.create(W, H);
                grab.update(window);
                sheet.copy(grab.copyToImage(), (n % 4) * W, (n / 4) * H);
            }
            window.display();
        }
        n++;
    }
    sheet.saveToFile(out + "_tools.png");
    ImGui::SFML::Shutdown();
    return 0;
}
