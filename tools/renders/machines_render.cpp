// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// machines in the world: large generators unturned and turned (mirrored), a large tank in a pumped loop, a plate
// exchanger, a placement ghost with its footprint and ports, a selected machine's outline and panel, and the liquid and
// power views' port markers
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <imgui-SFML.h>
#include <iostream>
#include "station.h"
#include "tileCatalogue.h"
#include "content.h"
#include "electricalNetwork.h"
#include "fluidNetwork.h"
#include "fluidView.h"
#include "powerView.h"
#include "tilePanel.h"
#include "lineArt.h"
#include "buildMenu.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "machines.png";
    const unsigned W = 1600, H = 1000;
    sf::RenderWindow window(sf::VideoMode(W, H), "machines render", sf::Style::None);
    window.setVisible(false);
    if (!ImGui::SFML::Init(window, false)) return 2;
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().Fonts->AddFontFromFileTTF("arial.ttf", 14.f);
    ImFont* panel = ImGui::GetIO().Fonts->AddFontFromFileTTF("arial.ttf", 21.f);
    if (!ImGui::SFML::UpdateFontTexture()) return 3;

    textureManager tm;
    content::load("content");
    content::loadArt(tm);

    station st(&tm);
    st.appendNewIsoLevel(12, 10, 64, "floor");
    isometricLevel* l = st.getIsoLevel(0);
    auto put = [&](int x, int y, const char* key, const char* settings = "") {
        if (!l->addObjectToTile(sf::Vector2f(float(x), float(y)), key, settings)) std::cout << "refused " << key << " at " << x << "," << y << "\n";
    };
    put(2, 2, "largeGenerator");                                    // 2,2 - 3,2, power out at LR of 3,2
    for (int x = 4; x <= 6; x++) put(x, 2, "cable");
    put(6, 2, "light");
    put(2, 5, "largeGenerator", "r=1");                             // 2,5 - 2,6, power out at LL of 2,6
    put(2, 7, "cable"); put(3, 7, "cable"); put(3, 7, "light");
    put(8, 2, "largeTank");                                         // 8,2 - 9,3, ports UL of 8,2 and LR of 9,3
    for (sf::Vector2i p : { sf::Vector2i(7, 2), sf::Vector2i(7, 3), sf::Vector2i(7, 4), sf::Vector2i(9, 4), sf::Vector2i(10, 4), sf::Vector2i(10, 3) })
        put(p.x, p.y, "pipe");
    put(8, 4, "pump", "r=2");                                       // in UL, out LR: pushes along the bottom row
    put(6, 6, "plateExchanger");                                    // 6,6 - 7,6
    put(5, 6, "pipe"); put(8, 6, "pipe"); put(5, 7, "tank");
    lineArt::update(st, tm);

    electricalNetwork power(st);
    fluidNetwork liquid(st, nullptr);
    for (int i = 0; i < 30; i++) { power.tick(0.1); liquid.tick(0.1); }

    buildMenu ghost; ghost.select("largeGenerator"); ghost.rotate();
    buildMenu blocked; blocked.select("largeTank");

    sf::View view = window.getDefaultView();
    view.setCenter(l->tileCentreWorld(sf::Vector2f(6.f, 5.f)) + sf::Vector2f(130.f, 0.f));
    view.zoom(0.6f);
    window.setView(view);
    tilePanel selection;
    selection.select(0, sf::Vector2i(9, 3));
    for (int pass = 0; pass < 3; pass++)
    {
        for (int frame = 0; frame < 4; frame++)
        {
            ImGui::SFML::Update(window, sf::seconds(1.f / 60.f));
            st.highlightAllTiles(sf::Color::White);
            powerView::applyDeviceShading(power, st, 0);
            float bottom = 8.f;
            if (pass == 1)
            {
                fluidView::drawOverlay(liquid, 0, l, window, 0.3, panel);
                bottom = fluidView::drawLegend(liquid, 8.f, 1.5f, panel);
            }
            if (pass == 2)
            {
                powerView::drawOverlay(power, 0, l, window, 0.3);
                bottom = powerView::drawLegend(power, 8.f, 1.5f, panel);
            }
            if (pass == 0)
                selection.drawOutline(st, 0, window);
            if (pass == 0)
                selection.draw(st, power, nullptr, &liquid, bottom + 12.f, 1.5f, panel);
            window.clear(sf::Color::Black);
            st.drawLayer(window, 0);
            if (pass == 0)
            {
                ghost.drawGhost(window, l, sf::Vector2i(10, 7), &tm);     // fits: 1 x 2 at 10,7 - 10,8
                blocked.drawGhost(window, l, sf::Vector2i(6, 1), &tm);    // over the cables: refused
            }
            ImGui::SFML::Render(window);
            if (frame == 3)
            {
                sf::Texture capture;
                capture.create(W, H);
                capture.update(window);
                const char* names[3] = { "_world.png", "_liquid.png", "_power.png" };
                capture.copyToImage().saveToFile(out.substr(0, out.size() - 4) + names[pass]);
            }
            window.display();
        }
    }
    ImGui::SFML::Shutdown();
    return 0;
}
