// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// the liquid view with a water loop, a coolant loop, a mixed line and a half-empty line; the tile panel on a coolant
// tank (its liquid, Fill and Drain), then on the mixed line's tank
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
#include "tilePanel.h"
#include "lineArt.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "liquids.png";
    const unsigned W = 1600, H = 1000;
    sf::RenderWindow window(sf::VideoMode(W, H), "liquids render", sf::Style::None);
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
    st.appendNewIsoLevel(12, 8, 64, "floor");
    isometricLevel* l = st.getIsoLevel(0);
    auto put = [&](int x, int y, const char* key) { l->addObjectToTile(sf::Vector2f(float(x), float(y)), key); };
    auto ring = [&](int x0, const char* tank) {
        const sf::Vector2i cells[10] = { {1,1},{2,1},{3,1},{4,1},{4,2},{4,3},{3,3},{2,3},{1,3},{1,2} };
        for (const sf::Vector2i& c : cells)
        {
            if (c == sf::Vector2i(2, 1)) put(x0 + 1, 1, "pumpLR");
            else if (c == sf::Vector2i(1, 2)) put(x0, 2, tank);
            else if (c == sf::Vector2i(4, 2)) put(x0 + 3, 2, "exchanger");
            else put(x0 + c.x - 1, c.y, "pipe");
        }
    };
    ring(1, "tank");          // water
    ring(7, "coolantTank");   // coolant
    put(2, 6, "tank"); put(3, 6, "pipe"); put(4, 6, "pipe"); put(5, 6, "coolantTank");   // mixed
    put(8, 6, "tank"); for (int x = 9; x <= 11; x++) put(x, 6, "pipe");                     // drained: no liquid
    for (tileObject* o : l->levelTiles[l->coords2TileIndex(8, 6)].allObjects()) if (o->tileTextureKey == "tank") o->clearContents();
    lineArt::update(st, tm);

    electricalNetwork power(st);
    fluidNetwork liquid(st, nullptr);
    for (int i = 0; i < 50; i++) liquid.tick(0.1);

    sf::View view = window.getDefaultView();
    view.setCenter(l->tileCentreWorld(sf::Vector2f(6.f, 4.f)) + sf::Vector2f(120.f, 0.f));
    view.zoom(0.75f);
    window.setView(view);
    tilePanel selection;
    for (int pass = 0; pass < 2; pass++)
    {
        selection.select(0, pass == 0 ? sf::Vector2i(7, 2) : sf::Vector2i(2, 6));
        for (int frame = 0; frame < 4; frame++)
        {
            ImGui::SFML::Update(window, sf::seconds(1.f / 60.f));
            st.highlightAllTiles(sf::Color::White);
            float bottom = 8.f;
            if (pass == 0)
            {
                fluidView::drawOverlay(liquid, 0, l, window, 0.3, panel);
                bottom = fluidView::drawLegend(liquid, 8.f, 1.5f, panel);
            }
            selection.drawOutline(st, 0, window);
            selection.draw(st, power, nullptr, &liquid, bottom + 12.f, 1.5f, panel);
            window.clear(sf::Color::Black);
            st.drawLayer(window, 0);
            ImGui::SFML::Render(window);
            if (frame == 3)
            {
                sf::Texture capture;
                capture.create(W, H);
                capture.update(window);
                capture.copyToImage().saveToFile(out.substr(0, out.size() - 4) + (pass == 0 ? "_view.png" : "_mixed.png"));
            }
            window.display();
        }
    }
    ImGui::SFML::Shutdown();
    return 0;
}
