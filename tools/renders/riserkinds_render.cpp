// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// the three riser kinds on level 0: the build menu's kind choice, the tile panel on a pipe riser and on a duct,
// the liquid view's and heat view's level markers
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
#include "lineArt.h"
#include "buildMenu.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "risers.png";
    const unsigned W = 1600, H = 1000;
    sf::RenderWindow window(sf::VideoMode(W, H), "riser render", sf::Style::None);
    window.setVisible(false);
    if (!ImGui::SFML::Init(window, false)) return 2;
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().Fonts->AddFontFromFileTTF("arial.ttf", 14.f);
    ImFont* panel = ImGui::GetIO().Fonts->AddFontFromFileTTF("arial.ttf", 21.f);
    if (!ImGui::SFML::UpdateFontTexture()) return 3;

    textureManager tm;
    tm.addTexture("empty", "tiles/empty64white.png");
    tm.addTexture("floor", "tiles/floor64.png");
    for (const char* k : { "wallUL", "wallUR", "wallLL", "wallLR", "cable", "riser", "riserPipe", "riserDuct", "light", "generator", "generator60", "heater",
                           "pipe", "pumpUL", "pumpUR", "pumpLL", "pumpLR", "tank", "exchanger" })
        tm.addTexture(k, std::string("tiles/") + k + ".png");
    lineArt::makeVariants(tm, "cable", "tiles/cable.png", false);
    lineArt::makeVariants(tm, "riser", "tiles/riser.png", true);
    lineArt::makeVariants(tm, "pipe", "tiles/pipe.png", false);
    lineArt::makeVariants(tm, "riserPipe", "tiles/riserPipe.png", true);
    for (const char* device : { "pumpUL", "pumpUR", "pumpLL", "pumpLR", "exchanger" })
        lineArt::makeDeviceVariants(tm, device, std::string("tiles/") + device + ".png", "tiles/pipe.png");

    station st(&tm);
    st.appendNewIsoLevel(10, 7, 64, "floor");
    st.appendNewIsoLevel(10, 7, 64, "floor");
    st.setCurrentLevel(0);
    auto put = [&](int lv, int x, int y, const char* key, const std::string& settings = "") {
        if (!st.getIsoLevel(float(lv))->addObjectToTile(sf::Vector2f(float(x), float(y)), key, settings)) std::cout << "refused " << key << "\n";
    };
    // a liquid loop up one pipe riser and down the other
    put(0, 2, 2, "riserPipe"); put(0, 3, 2, "pipe"); put(0, 4, 2, "pipe"); put(0, 5, 2, "pumpLR"); put(0, 6, 2, "riserPipe");
    put(1, 2, 2, "riserPipe"); for (int x = 3; x <= 5; x++) put(1, x, 2, "pipe"); put(1, 6, 2, "riserPipe"); put(1, 4, 3, "tank");
    // a cable riser shaft
    put(0, 2, 5, "riser"); put(0, 3, 5, "cable"); put(0, 3, 5, "generator"); put(1, 2, 5, "riser");
    // an air duct pair, and a lone duct
    put(0, 8, 4, "riserDuct"); put(1, 8, 4, "riserDuct");
    put(0, 8, 6, "riserDuct");
    lineArt::update(st, tm);

    electricalNetwork power(st);
    fluidNetwork liquid(st, nullptr);
    thermalNetwork heat(st, &power);
    heat.addHeatSource(&liquid);
    liquid.setTemperatureSource(&heat);
    heat.update();
    for (int n = 0; n < int(heat.network().nodes().size()); n++) heat.setTemperature(n, heat.network().nodes()[n].level == 0 ? 35.0 : 5.0);
    simulationManager sim; sim.addSystem(&power); sim.addSystem(&liquid); sim.addSystem(&heat);
    for (int i = 0; i < 300; i++) sim.step();   // 30 s

    buildMenu menu; menu.select("riser"); menu.setKind(1); menu.nextShape();
    menu.setScale(1.5f, panel);

    sf::View view = window.getDefaultView();
    isometricLevel* l = st.getIsoLevel(0);
    view.setCenter(l->tileCentreWorld(sf::Vector2f(5.f, 4.f)));
    view.zoom(0.55f);
    window.setView(view);
    tilePanel selection;
    for (int pass = 0; pass < 3; pass++)
    {
        selection.select(0, pass == 0 ? sf::Vector2i(6, 2) : (pass == 1 ? sf::Vector2i(2, 2) : sf::Vector2i(8, 4)));
        for (int frame = 0; frame < 4; frame++)
        {
            ImGui::SFML::Update(window, sf::seconds(1.f / 60.f));
            st.highlightAllTiles(sf::Color::White);
            float bottom = 8.f;
            if (pass == 0)
                menu.draw(&tm);
            if (pass == 1)
            {
                fluidView::drawOverlay(liquid, 0, l, window, 0.3, panel);
                bottom = fluidView::drawLegend(liquid, 8.f, 1.5f, panel);
            }
            if (pass == 2)
            {
                thermalView::drawOverlay(heat, 0, l, window);
                bottom = thermalView::drawLegend(heat, 8.f, 1.5f, panel);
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
                const char* names[3] = { "_build.png", "_liquid.png", "_heat.png" };
                capture.copyToImage().saveToFile(out.substr(0, out.size() - 4) + names[pass]);
            }
            window.display();
        }
    }
    std::cout << "level 1 above the duct " << heat.temperatureAt(1, { 8, 4 }) << " C, beside it " << heat.temperatureAt(1, { 6, 4 }) << " C\n";
    ImGui::SFML::Shutdown();
    return 0;
}
