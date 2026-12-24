// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// gases in the liquid view: a compressor packing oxygen into a tank, hydrogen running between two tanks, and oxygen joined
// to water; the tile panel on the tank being filled, then on the compressor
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
    const std::string out = argc > 1 ? argv[1] : "gas.png";
    const unsigned W = 1600, H = 1000;
    sf::RenderWindow window(sf::VideoMode(W, H), "gas render", sf::Style::None);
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
    auto put = [&](int x, int y, const char* key, const char* settings = "") { l->addObjectToTile(sf::Vector2f(float(x), float(y)), key, settings); };
    auto hold = [&](int x, int y, const char* gas, double kPa) {
        for (tileObject* o : l->levelTiles[l->coords2TileIndex(x, y)].allObjects())
            if (o->tileTextureKey == "gasTank") o->setContents(gas, fluid::gasKg(*findMaterial(gas), o->type->fluid.capacity, kPa));
    };
    // a compressor packing oxygen from one tank into another
    put(2, 2, "gasTank"); put(3, 2, "pipe"); put(4, 2, "pipe"); put(5, 2, "compressor", "r=2"); put(6, 2, "pipe"); put(7, 2, "gasTank");
    hold(2, 2, "oxygen", 3000.0);
    // hydrogen running from a full tank to an empty one, through an exchanger
    put(2, 5, "gasTank"); put(3, 5, "pipe"); put(4, 5, "exchanger"); put(5, 5, "pipe"); put(6, 5, "gasTank");
    hold(2, 5, "hydrogen", 5000.0);
    // oxygen joined to water
    put(9, 5, "gasTank"); put(10, 5, "pipe"); put(11, 5, "tank");
    hold(9, 5, "oxygen", 1000.0);
    lineArt::update(st, tm);

    electricalNetwork power(st);
    fluidNetwork liquid(st, nullptr);
    for (int i = 0; i < 300; i++) liquid.tick(0.1);

    sf::View view = window.getDefaultView();
    view.setCenter(l->tileCentreWorld(sf::Vector2f(6.f, 4.f)) + sf::Vector2f(120.f, 0.f));
    view.zoom(0.75f);
    window.setView(view);
    tilePanel selection;
    for (int pass = 0; pass < 2; pass++)
    {
        selection.select(0, pass == 0 ? sf::Vector2i(7, 2) : sf::Vector2i(5, 2));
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
                capture.copyToImage().saveToFile(out.substr(0, out.size() - 4) + (pass == 0 ? "_view.png" : "_compressor.png"));
            }
            window.display();
        }
    }
    ImGui::SFML::Shutdown();
    return 0;
}
