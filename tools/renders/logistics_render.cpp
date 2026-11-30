// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// the logistics view: a container sending ore down a tube past a buffer crate to another container, a crate supplying a
// container's in port, and a container whose output is blocked by a crate's filter; then the tile panel on a crate
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <imgui-SFML.h>
#include <iostream>
#include "station.h"
#include "tileCatalogue.h"
#include "content.h"
#include "electricalNetwork.h"
#include "fluidNetwork.h"
#include "logistics.h"
#include "logisticsView.h"
#include "tilePanel.h"
#include "lineArt.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "logistics.png";
    const unsigned W = 1600, H = 1000;
    sf::RenderWindow window(sf::VideoMode(W, H), "logistics render", sf::Style::None);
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
    st.appendNewIsoLevel(12, 9, 64, "floor");
    isometricLevel* l = st.getIsoLevel(0);
    auto put = [&](int x, int y, const char* key) { if (!l->addObjectToTile(sf::Vector2f(float(x), float(y)), key)) std::cout << "refused " << key << "\n"; };
    auto machineAt = [&](int x, int y) -> tileObject* {
        for (tileObject* o : l->levelTiles[l->coords2TileIndex(x, y)].allObjects()) if (o->type && o->type->storage.isStore()) return &o->machine();
        return nullptr;
    };
    put(2, 2, "cargoContainer");                                        // A: out at 3,2 LR
    for (int x = 4; x <= 8; x++) put(x, 2, "tube");
    put(9, 2, "cargoContainer");                                        // B: in at 9,2 UL
    put(6, 3, "crate");                                                 // a buffer off 6,2
    put(2, 5, "crate"); put(3, 5, "tube"); put(4, 5, "tube"); put(5, 5, "cargoContainer");   // a crate supplying C's in port
    put(2, 7, "cargoContainer"); put(4, 7, "tube"); put(5, 7, "crate");                      // D's slag: the crate takes only ice
    storage::put(*machineAt(3, 2), *findMaterial("iron_ore"), 500);
    storage::put(*machineAt(2, 5), *findMaterial("ice"), 200);
    storage::put(*machineAt(3, 7), *findMaterial("slag"), 300);
    machineAt(5, 7)->setAccepts("ice");
    lineArt::update(st, tm);

    electricalNetwork power(st);
    fluidNetwork liquid(st, nullptr);
    logisticsNetwork items(st);
    for (int i = 0; i < 30; i++) items.tick(0.1);

    sf::View view = window.getDefaultView();
    view.setCenter(l->tileCentreWorld(sf::Vector2f(6.f, 5.f)) + sf::Vector2f(140.f, 0.f));
    view.zoom(0.6f);
    window.setView(view);
    tilePanel selection;
    selection.select(0, sf::Vector2i(5, 7));
    for (int pass = 0; pass < 2; pass++)
    {
        for (int frame = 0; frame < 4; frame++)
        {
            ImGui::SFML::Update(window, sf::seconds(1.f / 60.f));
            st.highlightAllTiles(sf::Color::White);
            float bottom = 8.f;
            if (pass == 0)
            {
                logisticsView::drawOverlay(items, 0, l, window, 0.3, panel);
                bottom = logisticsView::drawLegend(items, 8.f, 1.5f, panel);
            }
            selection.drawOutline(st, 0, window);
            selection.draw(st, power, nullptr, &liquid, bottom + 12.f, 1.5f, panel, &items);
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
    ImGui::SFML::Shutdown();
    return 0;
}
