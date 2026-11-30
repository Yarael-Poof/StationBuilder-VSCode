// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// the liquid view on a generator cooling loop, with the tile panel on the pump and the inspector on the hot exchanger
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <imgui-SFML.h>
#include <iostream>
#include "station.h"
#include "tileCatalogue.h"
#include "electricalNetwork.h"
#include "thermalNetwork.h"
#include "fluidNetwork.h"
#include "fluidView.h"
#include "thermalView.h"
#include "powerView.h"
#include "tilePanel.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "fluid.png";
    const unsigned W = 1600, H = 900;
    sf::RenderWindow window(sf::VideoMode(W, H), "fluid render", sf::Style::None);
    window.setVisible(false);
    if (!ImGui::SFML::Init(window, false)) return 2;
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().Fonts->AddFontFromFileTTF("arial.ttf", 14.f);
    ImFont* panel = ImGui::GetIO().Fonts->AddFontFromFileTTF("arial.ttf", 21.f);
    if (!ImGui::SFML::UpdateFontTexture()) return 3;

    textureManager tm;
    tm.addTexture("empty", "tiles/empty64white.png");
    tm.addTexture("floor", "tiles/floor64.png");
    for (const char* k : { "wallUL", "wallUR", "wallLL", "wallLR", "cable", "riser", "light", "generator", "generator60", "heater",
                           "pipe", "pumpUL", "pumpUR", "pumpLL", "pumpLR", "tank", "exchanger" })
        tm.addTexture(k, std::string("tiles/") + k + ".png");

    station st(&tm);
    st.appendNewIsoLevel(13, 9, 64);
    isometricLevel* l = st.getIsoLevel(0);
    auto put = [&](int x, int y, const char* key) { l->addObjectToTile(sf::Vector2f(float(x), float(y)), key); };
    auto room = [&](int x0, int y0, int x1, int y1) {
        for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) put(x, y, "floor");
        for (int y = y0; y <= y1; y++) { put(x0, y, "wallUL"); put(x1, y, "wallLR"); }
        for (int x = x0; x <= x1; x++) { put(x, y0, "wallUR"); put(x, y1, "wallLL"); }
    };
    room(2, 2, 3, 4);
    for (int x = 4; x <= 10; x++) for (int y = 2; y <= 4; y++) put(x, y, "floor");
    for (int x = 2; x <= 9; x++) { put(x, 2, "pipe"); put(x, 4, "pipe"); }
    put(2, 3, "pipe"); put(9, 3, "pipe");
    put(3, 2, "exchanger");
    put(9, 3, "exchanger");
    put(10, 2, "pipe"); put(10, 2, "tank");
    put(5, 2, "pumpLR");
    put(3, 3, "cable"); put(3, 3, "generator");
    for (int x = 4; x <= 6; x++) put(x, 3, "cable");
    put(5, 2, "cable");
    put(6, 4, "cable"); put(6, 5, "wallUL"); put(6, 5, "cable");
    put(6, 5, "heater"); put(6, 5, "heater");

    electricalNetwork power(st);
    fluidNetwork liquid(st, &power);
    thermalNetwork heat(st, &power);
    heat.addHeatSource(&liquid);
    power.setTemperatureSource(&heat);
    liquid.setTemperatureSource(&heat);
    simulationManager sim; sim.addSystem(&power); sim.addSystem(&liquid); sim.addSystem(&heat);
    for (int i = 0; i < 6000; i++) sim.step();   // 10 minutes

    sf::View view = window.getDefaultView();
    view.setCenter(l->tileCentreWorld(sf::Vector2f(6.5f, 3.5f)));
    view.zoom(0.7f);
    window.setView(view);
    tilePanel selection;
    selection.select(0, sf::Vector2i(5, 2));
    const sf::Vector2i hover = window.mapCoordsToPixel(l->tileCentreWorld(sf::Vector2f(3.f, 2.f)));

    for (int pass = 0; pass < 2; pass++)
    {
        for (int frame = 0; frame < 4; frame++)
        {
            ImGui::GetIO().AddMousePosEvent(float(hover.x), float(hover.y));
            ImGui::SFML::Update(window, sf::seconds(1.f / 60.f));
            ImGui::GetIO().MousePos = ImVec2(float(hover.x), float(hover.y));
            st.highlightAllTiles(sf::Color::White);
            powerView::applyDeviceShading(power, st, 0);
            float bottom = 8.f;
            if (pass == 0)
            {
                fluidView::drawOverlay(liquid, 0, l, window, 0.3, panel);
                bottom = fluidView::drawLegend(liquid, 8.f, 1.5f, panel);
                fluidView::drawInspector(liquid, 0, sf::Vector2i(3, 2), panel);
            }
            selection.drawOutline(st, 0, window);
            selection.draw(st, power, &heat, &liquid, bottom + 12.f, 1.5f, panel);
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
    std::cout << "generator room " << heat.temperatureAt(0, { 3, 3 }) << " C\n";
    ImGui::SFML::Shutdown();
    return 0;
}
