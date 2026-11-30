// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// line pieces drawn with only their linked arms, walls placed from the one rotating item, and the placement ghosts
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <imgui-SFML.h>
#include <iostream>
#include "station.h"
#include "tileCatalogue.h"
#include "lineArt.h"
#include "buildMenu.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "lines.png";
    const unsigned W = 1600, H = 1000;
    sf::RenderWindow window(sf::VideoMode(W, H), "line render", sf::Style::None);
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
    lineArt::makeVariants(tm, "cable", "tiles/cable.png", false);
    lineArt::makeVariants(tm, "riser", "tiles/riser.png", true);
    lineArt::makeVariants(tm, "pipe", "tiles/pipe.png", false);
    for (const char* device : { "pumpUL", "pumpUR", "pumpLL", "pumpLR", "exchanger" })
        lineArt::makeDeviceVariants(tm, device, std::string("tiles/") + device + ".png", "tiles/pipe.png");

    station st(&tm);
    st.appendNewIsoLevel(13, 10, 64);
    isometricLevel* l = st.getIsoLevel(0);
    auto put = [&](int x, int y, const std::string& key, const std::string& settings = "") {
        if (!l->addObjectToTile(sf::Vector2f(float(x), float(y)), key, settings)) std::cout << "refused " << key << " at " << x << "," << y << "\n";
    };
    for (int y = 1; y <= 8; y++) for (int x = 1; x <= 11; x++) put(x, y, "floor");
    // a room walled with the one Wall item, turned with R: 0 UL, 1 UR, 2 LR, 3 LL
    for (int y = 1; y <= 4; y++) { put(1, y, rotateKey("wallUL", 0)); put(5, y, rotateKey("wallUL", 2)); }
    for (int x = 1; x <= 5; x++) { put(x, 1, rotateKey("wallUL", 1)); put(x, 4, rotateKey("wallUL", 3)); }

    // Auto cables in the room: a run with a branch (end, straight, T, corner pieces)
    for (int x = 2; x <= 4; x++) put(x, 2, "cable");
    put(3, 3, "cable"); put(3, 4, "cable"); put(4, 4, "cable");
    put(2, 2, "generator"); put(4, 4, "light");

    // two straight runs side by side (not joined), then corners at the end that join them
    for (int x = 1; x <= 5; x++) { put(x, 6, "cable", "c=9"); put(x, 7, "cable", "c=9"); }
    put(6, 6, "cable", "c=5"); put(6, 7, "cable", "c=3");
    // an Auto cable beside a straight that runs past it: no arms towards it
    for (int x = 7; x <= 9; x++) put(x, 8, "cable", "c=9");
    put(8, 7, "cable");

    // a pipe loop with a pump in line (turned twice: pushes LR) and a cable crossing the pipe tiles
    for (int x = 7; x <= 10; x++) { if (x != 8) put(x, 2, "pipe"); if (x != 9) put(x, 4, "pipe"); }
    put(7, 3, "pipe"); put(10, 3, "pipe");
    put(8, 2, rotateKey("pumpUL", 2));   // alone on its tile, in line with the loop
    put(9, 4, "exchanger");               // the same, linked on two sides
    put(8, 1, "pipe");   // beside the pump: not in line, so no link
    put(11, 1, "pumpUR"); put(11, 6, "exchanger");   // with nothing next to them: no stubs
    for (int x = 6; x <= 10; x++) put(x, 3, "cable");
    put(11, 3, "riser");
    put(11, 3, "pipe");

    lineArt::update(st, tm);

    buildMenu straight;  straight.select("cable"); straight.nextShape(); straight.rotate();      // a straight along y
    buildMenu blocked;   blocked.select("cable");                                                // on a tile that has one
    buildMenu wall;      wall.select("wallUL"); wall.rotate(); wall.rotate();                    // wallLR
    buildMenu corner;    corner.select("pipe"); corner.nextShape(); corner.nextShape(); corner.rotate();
    buildMenu pumpGhost; pumpGhost.select("pumpUL"); pumpGhost.rotate();                       // pumpUR, on its in-line stubs
    straight.setScale(1.5f, panel);

    sf::View view = window.getDefaultView();
    view.setCenter(l->tileCentreWorld(sf::Vector2f(6.f, 4.5f)));
    view.zoom(0.62f);
    window.setView(view);
    for (int frame = 0; frame < 4; frame++)
    {
        ImGui::SFML::Update(window, sf::seconds(1.f / 60.f));
        straight.draw(&tm);
        st.highlightAllTiles(sf::Color::White);
        for (sf::Vector2f t : { sf::Vector2f(10, 6), sf::Vector2f(3, 6), sf::Vector2f(9, 6), sf::Vector2f(11, 5), sf::Vector2f(5, 2), sf::Vector2f(4, 6) })
            st.highlightTile(t, sf::Color::Red);   // as build mode tints the hovered tile
        window.clear(sf::Color::Black);
        st.drawLayer(window, 0);
        straight.drawGhost(window, l, sf::Vector2i(10, 6), &tm);
        blocked.drawGhost(window, l, sf::Vector2i(3, 6), &tm);
        wall.drawGhost(window, l, sf::Vector2i(9, 6), &tm);
        corner.drawGhost(window, l, sf::Vector2i(11, 5), &tm);
        wall.drawGhost(window, l, sf::Vector2i(5, 2), &tm);   // refused: (5,2) already has its LR wall
        pumpGhost.drawGhost(window, l, sf::Vector2i(4, 6), &tm);
        ImGui::SFML::Render(window);
        if (frame == 3)
        {
            sf::Texture capture;
            capture.create(W, H);
            capture.update(window);
            capture.copyToImage().saveToFile(out);
        }
        window.display();
    }
    ImGui::SFML::Shutdown();
    return 0;
}
