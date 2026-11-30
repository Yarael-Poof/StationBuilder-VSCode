// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// renders levels 0 and 1 of a two-level station with risers, in the power view, with the tile panel on a riser
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <imgui-SFML.h>
#include <iostream>
#include "station.h"
#include "tileCatalogue.h"
#include "electricalNetwork.h"
#include "powerView.h"
#include "tilePanel.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "riser.png";
    const unsigned W = 1600, H = 900;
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
    for (const char* k : { "wallUL", "wallUR", "wallLL", "wallLR", "cable", "riser", "light", "generator", "generator60", "heater" })
        tm.addTexture(k, std::string("tiles/") + k + ".png");

    station st(&tm);
    st.appendNewIsoLevel(14, 14, 64, "floor");
    st.appendNewIsoLevel(14, 14, 64, "floor");
    auto put = [&](int lv, int x, int y, const char* key) { st.getIsoLevel(float(lv))->addObjectToTile(sf::Vector2f(float(x), float(y)), key); };
    // level 0: generator at 3,4, a run to a riser at 9,4; and a lone riser at 5,9 with nothing above it
    for (int x = 3; x <= 9; x++) put(0, x, 4, "cable");
    put(0, 3, 4, "generator");
    put(0, 6, 4, "light");
    put(0, 9, 4, "riser");
    put(0, 5, 9, "cable"); put(0, 5, 9, "riser");
    // level 1: the riser at 9,4 and a run on to lights and a heater
    put(1, 9, 4, "riser");
    for (int y = 5; y <= 10; y++) put(1, 9, y, "cable");
    for (int y : { 6, 8 }) put(1, 9, y, "light");
    put(1, 9, 10, "heater");

    electricalNetwork power(st);
    for (int i = 0; i < 5; i++) power.tick(0.1);
    tilePanel selection;

    sf::View view = window.getDefaultView();
    view.setCenter(st.getIsoLevel(0)->tileCentreWorld(sf::Vector2f(7.f, 7.f)));
    view.zoom(0.75f);
    window.setView(view);

    for (int lv = 0; lv < 2; lv++)
    {
        isometricLevel* l = st.getIsoLevel(float(lv));
        selection.select(lv, sf::Vector2i(9, 4));
        const sf::Vector2i hover = window.mapCoordsToPixel(l->tileCentreWorld(sf::Vector2f(9.f, 4.f)));
        for (int frame = 0; frame < 4; frame++)
        {
            ImGui::GetIO().AddMousePosEvent(float(hover.x), float(hover.y));
            ImGui::SFML::Update(window, sf::seconds(1.f / 60.f));
            ImGui::GetIO().MousePos = ImVec2(float(hover.x), float(hover.y));
            st.highlightAllTiles(sf::Color::White);   // only the current level, as in the game
            powerView::applyDeviceShading(power, st, lv);
            powerView::drawOverlay(power, lv, l, window, 0.3);
            selection.drawOutline(st, lv, window);
            powerView::drawAlerts(power, lv, l, window, panel);
            selection.draw(st, power, nullptr, nullptr, 8.f, 1.5f, panel);
            if (lv == 1)
                powerView::drawInspector(power, lv, sf::Vector2i(9, 4), panel);
            window.clear(sf::Color::Black);
            st.drawLayer(window, float(lv));
            ImGui::SFML::Render(window);
            if (frame == 3)
            {
                sf::Texture capture;
                capture.create(W, H);
                capture.update(window);
                capture.copyToImage().saveToFile(out.substr(0, out.size() - 4) + "_level" + std::to_string(lv) + ".png");
            }
            window.display();
        }
    }
    ImGui::SFML::Shutdown();
    std::cout << "saved\n";
    return 0;
}
