// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// materials with icons: the hand slots, the inventory and a crate's tile panel, with some that only have a colour
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <imgui-SFML.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include "station.h"
#include "tileCatalogue.h"
#include "content.h"
#include "electricalNetwork.h"
#include "fluidNetwork.h"
#include "inventoryView.h"
#include "player.h"
#include "tilePanel.h"
#include "uiTheme.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "parts";
    const unsigned W = 1600, H = 1000;
    sf::RenderWindow window(sf::VideoMode(W, H), "parts render", sf::Style::None);
    window.setVisible(false);
    if (!ImGui::SFML::Init(window, false)) return 2;
    ImGui::GetIO().IniFilename = nullptr;
    uiTheme::apply();
    ImFont* panel = ImGui::GetIO().Fonts->AddFontFromFileTTF("fonts/VT323-Regular.ttf", 24.f);
    if (!ImGui::SFML::UpdateFontTexture()) return 3;

    //the game's content with a few parts, whose pictures are drawn here
    namespace fs = std::filesystem;
    const std::string folder = fs::path(SB_WORK_DIR "/parts_content").generic_string();
    fs::remove_all(folder);
    fs::copy("content", folder, fs::copy_options::recursive);
    auto save = [&](const std::string& _name, auto _colour) {
        sf::Image i;
        i.create(32, 32, sf::Color::Transparent);
        for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) i.setPixel(x, y, _colour(x, y));
        i.saveToFile(folder + "/" + _name + ".png");
    };
    save("board", [](int x, int y) {
        if (x < 3 || x > 28 || y < 6 || y > 25) return sf::Color::Transparent;
        if (x > 9 && x < 20 && y > 10 && y < 20) return y == 11 || x == 10 ? sf::Color(90, 90, 98) : sf::Color(38, 38, 44);
        if (x > 22 && x < 27 && y > 8 && y < 13) return sf::Color(210, 160, 60);
        return (x * 3 + y) % 7 == 0 || y == 23 ? sf::Color(200, 176, 90) : sf::Color(38, 122, 74); });
    save("wire", [](int x, int y) {
        const int d = (x - 16) * (x - 16) + (y - 16) * (y - 16);
        return d > 170 || d < 25 ? sf::Color::Transparent : (d / 14) % 2 ? sf::Color(214, 122, 60) : sf::Color(150, 78, 34); });
    std::ofstream(folder + "/parts.toml")
        << "[material.board]\nname = \"Circuit board\"\nphase = \"solid\"\ncolour = \"#267a4a\"\nicon = \"" << folder << "/board.png\"\ndensity = 900\nheat_capacity = 800\n\n"
        << "[material.wire]\nname = \"Copper wire\"\nphase = \"solid\"\ncolour = \"#d67a3c\"\nicon = \"" << folder << "/wire.png\"\ndensity = 3000\nheat_capacity = 385\n";
    textureManager tm;
    std::cout << content::load(folder).errors() << " errors\n";
    content::loadArt(tm);

    station st(&tm);
    st.appendNewIsoLevel(8, 6, 64, "floor");
    isometricLevel* l = st.getIsoLevel(0);
    l->addObjectToTile(sf::Vector2f(3, 2), "crate");
    tileObject* crate = nullptr;
    for (tileObject* o : l->levelTiles[l->coords2TileIndex(3, 2)].allObjects()) if (o->tileTextureKey == "crate") crate = o;
    storage::put(*crate, *findMaterial("board"), 120);
    storage::put(*crate, *findMaterial("wire"), 260);
    storage::put(*crate, *findMaterial("iron"), 400);

    electricalNetwork power(st);
    fluidNetwork liquid(st, nullptr);
    player you;
    you.carried.add("board", 24);
    you.carried.add("iron", 8);
    you.carried.add("wire", 14);
    you.carried.add("slag", 3);
    sf::View view = window.getDefaultView();
    view.setCenter(l->tileCentreWorld(sf::Vector2f(3.f, 2.f)));
    view.zoom(0.5f);
    window.setView(view);
    tilePanel selection;
    selection.select(0, sf::Vector2i(3, 2));
    bool open = true;
    for (int frame = 0; frame < 4; frame++)
    {
        ImGui::SFML::Update(window, sf::seconds(1.f / 60.f));
        st.highlightAllTiles(sf::Color::White);
        inventoryView::drawHotbar(you, 1.5f, panel);
        inventoryView::drawInventory(you, open, 1.5f, panel);
        selection.draw(st, power, nullptr, &liquid, 20.f, 1.5f, panel);
        window.clear(sf::Color::Black);
        st.drawLayer(window, 0);
        ImGui::SFML::Render(window);
        if (frame == 3)
        {
            sf::Texture capture;
            capture.create(W, H);
            capture.update(window);
            capture.copyToImage().saveToFile(out + ".png");
        }
        window.display();
    }
    ImGui::SFML::Shutdown();
    return 0;
}
