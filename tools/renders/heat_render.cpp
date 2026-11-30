// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// renders the heat view of a test station: a walled room with a heater, an open area, a partitioned room
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <imgui-SFML.h>
#include <iostream>
#include "station.h"
#include "tileCatalogue.h"
#include "electricalNetwork.h"
#include "thermalNetwork.h"
#include "thermalView.h"
#include "powerView.h"
#include "tilePanel.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "heat.png";
    const unsigned W = 1600, H = 900;
    sf::RenderWindow window(sf::VideoMode(W, H), "heat render", sf::Style::None);
    window.setVisible(false);
    if (!ImGui::SFML::Init(window, false)) return 2;
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().Fonts->AddFontFromFileTTF("arial.ttf", 14.f);
    ImFont* panel = ImGui::GetIO().Fonts->AddFontFromFileTTF("arial.ttf", 21.f);
    if (!ImGui::SFML::UpdateFontTexture()) return 3;

    textureManager tm;
    tm.addTexture("empty", "tiles/empty64white.png");
    tm.addTexture("floor", "tiles/floor64.png");
    for (const char* k : { "wallUL", "wallUR", "wallLL", "wallLR", "cable", "riser", "light", "generator", "generator60", "heater" })
        tm.addTexture(k, std::string("tiles/") + k + ".png");

    station st(&tm);
    st.appendNewIsoLevel(14, 14, 64);   // bare ground
    isometricLevel* l = st.getIsoLevel(0);
    auto put = [&](int x, int y, const char* key) { l->addObjectToTile(sf::Vector2f(float(x), float(y)), key); };
    // room A: x 2..5, y 2..4, walled all round, heater + generator inside, and an inner partition at x = 3|4
    for (int y = 2; y <= 4; y++) for (int x = 2; x <= 5; x++) put(x, y, "floor");
    for (int y = 2; y <= 4; y++) { put(2, y, "wallUL"); put(5, y, "wallLR"); put(3, y, "wallLR"); }
    for (int x = 2; x <= 5; x++) { put(x, 2, "wallUR"); put(x, 4, "wallLL"); }
    put(2, 3, "cable"); put(2, 3, "generator"); put(2, 3, "heater");
    // area B: x 8..12, y 2..6, open floor, no walls at all, a heater in the middle
    for (int y = 2; y <= 6; y++) for (int x = 8; x <= 12; x++) put(x, y, "floor");
    put(10, 4, "cable"); put(10, 4, "generator"); put(10, 4, "heater");
    // room C: x 3..7, y 8..11, walled, unheated
    for (int y = 8; y <= 11; y++) for (int x = 3; x <= 7; x++) put(x, y, "floor");
    for (int y = 8; y <= 11; y++) { put(3, y, "wallUL"); put(7, y, "wallLR"); }
    for (int x = 3; x <= 7; x++) { put(x, 8, "wallUR"); put(x, 11, "wallLL"); }

    electricalNetwork power(st);
    thermalNetwork heat(st, &power);
    simulationManager sim; sim.addSystem(&power); sim.addSystem(&heat);
    for (int i = 0; i < 3000; i++) sim.step();   // 5 minutes of game time

    sf::View view = window.getDefaultView();
    view.setCenter(l->tileCentreWorld(sf::Vector2f(7.f, 6.f)));
    view.zoom(0.75f);
    window.setView(view);
    tilePanel selection;
    selection.select(0, sf::Vector2i(4, 3));

    for (int pass = 0; pass < 2; pass++)
    {
        const sf::Vector2i hover = window.mapCoordsToPixel(l->tileCentreWorld(sf::Vector2f(8.f, 4.f)));
        for (int frame = 0; frame < 4; frame++)
        {
            ImGui::GetIO().AddMousePosEvent(float(hover.x), float(hover.y));
            ImGui::SFML::Update(window, sf::seconds(1.f / 60.f));
            ImGui::GetIO().MousePos = ImVec2(float(hover.x), float(hover.y));
            st.highlightAllTiles(sf::Color::White);
            powerView::applyDeviceShading(power, st, 0);
            if (pass == 0)
            {
                thermalView::drawOverlay(heat, 0, l, window);
                const float bottom = thermalView::drawLegend(heat, 8.f, 1.5f, panel);
                selection.draw(st, power, &heat, nullptr, bottom + 12.f, 1.5f, panel);
                selection.drawOutline(st, 0, window);
                thermalView::drawInspector(heat, 0, sf::Vector2i(8, 4), panel);
            }
            window.clear(sf::Color::Black);
            st.drawLayer(window, 0);
            ImGui::SFML::Render(window);
            if (frame == 3)
            {
                sf::Texture capture;
                capture.create(W, H);
                capture.update(window);
                capture.copyToImage().saveToFile(out.substr(0, out.size() - 4) + (pass == 0 ? "_view.png" : "_plain.png"));
            }
            window.display();
        }
    }
    std::cout << "A heater tile " << heat.temperatureAt(0, { 2, 3 }) << "  A far side " << heat.temperatureAt(0, { 5, 3 })
              << "  B centre " << heat.temperatureAt(0, { 10, 4 }) << "  B corner " << heat.temperatureAt(0, { 8, 2 })
              << "  C " << heat.temperatureAt(0, { 5, 9 }) << "\n";
    ImGui::SFML::Shutdown();
    return 0;
}
