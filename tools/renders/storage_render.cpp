// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// storage: the tile panel on a crate (ore and ice) with the build menu on the crate, then on the cargo container
// selected through its part (outline, item ports)
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <imgui-SFML.h>
#include <iostream>
#include "station.h"
#include "tileCatalogue.h"
#include "content.h"
#include "electricalNetwork.h"
#include "fluidNetwork.h"
#include "tilePanel.h"
#include "buildMenu.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "storage.png";
    const unsigned W = 1600, H = 1000;
    sf::RenderWindow window(sf::VideoMode(W, H), "storage render", sf::Style::None);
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
    st.appendNewIsoLevel(8, 6, 64, "floor");
    isometricLevel* l = st.getIsoLevel(0);
    l->addObjectToTile(sf::Vector2f(2, 2), "crate");
    l->addObjectToTile(sf::Vector2f(3, 2), "crate");
    l->addObjectToTile(sf::Vector2f(5, 3), "cargoContainer");     // 5,3 - 6,3
    auto objectOn = [&](int x, int y, const char* key) -> tileObject* {
        for (tileObject* o : l->levelTiles[l->coords2TileIndex(x, y)].allObjects()) if (o->tileTextureKey == key) return o;
        return nullptr;
    };
    storage::put(*objectOn(2, 2, "crate"), *findMaterial("iron_ore"), 1200);
    storage::put(*objectOn(2, 2, "crate"), *findMaterial("ice"), 300);
    storage::put(*objectOn(5, 3, "cargoContainer"), *findMaterial("iron"), 9000);
    storage::put(*objectOn(5, 3, "cargoContainer"), *findMaterial("slag"), 2500);
    storage::put(*objectOn(5, 3, "cargoContainer"), *findMaterial("waste"), 600);

    electricalNetwork power(st);
    fluidNetwork liquid(st, nullptr);
    buildMenu menu; menu.select("crate"); menu.setScale(1.5f, panel);

    sf::View view = window.getDefaultView();
    view.setCenter(l->tileCentreWorld(sf::Vector2f(4.f, 3.f)) + sf::Vector2f(150.f, 40.f));
    view.zoom(0.5f);
    window.setView(view);
    tilePanel selection;
    for (int pass = 0; pass < 2; pass++)
    {
        selection.select(0, pass == 0 ? sf::Vector2i(2, 2) : sf::Vector2i(5, 3));
        for (int frame = 0; frame < 4; frame++)
        {
            ImGui::SFML::Update(window, sf::seconds(1.f / 60.f));
            st.highlightAllTiles(sf::Color::White);
            if (pass == 0)
                menu.draw(&tm);
            selection.drawOutline(st, 0, window);
            selection.draw(st, power, nullptr, &liquid, 20.f, 1.5f, panel);
            window.clear(sf::Color::Black);
            st.drawLayer(window, 0);
            ImGui::SFML::Render(window);
            if (frame == 3)
            {
                sf::Texture capture;
                capture.create(W, H);
                capture.update(window);
                capture.copyToImage().saveToFile(out.substr(0, out.size() - 4) + (pass == 0 ? "_crate.png" : "_container.png"));
            }
            window.display();
        }
    }
    ImGui::SFML::Shutdown();
    return 0;
}
