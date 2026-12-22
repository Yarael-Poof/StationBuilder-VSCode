// built by CMake (tools/renders/CMakeLists.txt). the Black Works floors, walls, door, magnetic separator and crusher in
// a room, drawn by the game: lit, unlit, and with the machines in all four turns
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <imgui-SFML.h>
#include <iostream>
#include "content.h"
#include "world.h"
#include "lineArt.h"
#include "lighting.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "blackworks";
    const unsigned W = 1500, H = 900;
    sf::RenderWindow window(sf::VideoMode(W, H), "blackworks render", sf::Style::None);
    window.setVisible(false);
    if (!ImGui::SFML::Init(window, false)) return 2;
    textureManager tm;
    content::load("content");
    content::loadArt(tm);
    simulationManager sim;
    world w(tm, sim);
    vessel& v = w.add("Test", false);
    v.layout.appendNewIsoLevel(16, 14, 64, "empty");
    isometricLevel* l = v.layout.getIsoLevel(0.f);
    auto put = [&](int x, int y, const std::string& key, const std::string& set = "") {
        if (!l->addObjectToTile(sf::Vector2f(float(x), float(y)), key, set)) std::cout << "refused " << key << " " << x << "," << y << "\n"; };
    const int x0 = 2, y0 = 2, x1 = 13, y1 = 11;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
        {
            std::string f = "bwFloor";
            if (y == 6 || (x == 8 && y > 6)) f = "bwGrate";
            else if (y == 5) f = "bwHazardLL";
            else if (y == 7) f = "bwHazardUR";
            put(x, y, f);
        }
    for (int x = x0; x <= x1; x++) { put(x, y0, x == 11 ? "bwDoorUR" : x % 4 == 3 ? "bwPipesUR" : "bwWallUR"); put(x, y1, x == 5 ? "bwDoorLL" : x % 4 == 1 ? "bwPipesLL" : "bwWallLL"); }
    for (int y = y0; y <= y1; y++) { put(x0, y, y == 6 ? "bwDoorUL" : y % 4 == 0 ? "bwPipesUL" : "bwWallUL"); put(x1, y, y == 6 ? "bwDoorLR" : y % 4 == 2 ? "bwPipesLR" : "bwWallLR"); }
    // a cable along the lower rows for the lamps and machines
    for (int x = 2; x <= 13; x++) put(x, 6, "cable");
    for (int y = 7; y <= 11; y++) put(8, y, "cable");
    for (int y = 2; y <= 5; y++) { put(7, y, "cable"); put(13, y, "cable"); }
    put(2, 6, "generator"); put(13, 2, "generator");
    put(7, 3, "light"); put(13, 4, "light"); put(8, 8, "light"); put(8, 10, "light"); put(5, 6, "light"); put(9, 7, "light"); put(5, 5, "light"); put(9, 5, "light"); put(3, 6, "light"); put(11, 6, "light");
    put(3, 3, "magsep", "r=0"); put(9, 3, "magsep", "r=2");
    put(3, 8, "crusher", "r=0"); put(6, 8, "crusher", "r=1"); put(3, 10, "crusher", "r=2"); put(6, 10, "crusher", "r=3");
    put(10, 8, "magsep", "r=1"); put(10, 10, "magsep", "r=3");
    put(5, 2, "crate"); put(11, 5, "light"); put(2, 10, "light"); put(12, 11, "tank"); put(12, 3, "crate");
    l->markChanged();
    lineArt::update(v.layout, tm);
    for (int i = 0; i < 30; i++) sim.step();
    lighting::renderer lit;
    v.layout.setCurrentLevel(0);
    v.layout.highlightAllTiles(sf::Color::White);
    const sf::Vector2f mid = l->tileCentreWorld(sf::Vector2f(7.5f, 6.5f));
    auto shot = [&](const std::string& name, sf::Vector2f at, float zoom, bool on) {
        for (int i = 0; i < 4; i++)
        {
            window.setView(sf::View(at, sf::Vector2f(float(W), float(H)) * zoom));
            window.clear(sf::Color::Black);
            lighting::deck d;
            d.level = l; d.levelIndex = 0; d.power = &v.power; d.machines = &v.machines;
            lit.options.enabled = on;
            if (!lit.draw(window, { d }, 1.f / 60.f, false, false)) v.layout.drawLayer(window, 0);
        }
        sf::Texture c; c.create(W, H); c.update(window); c.copyToImage().saveToFile(out + "_" + name + ".png");
        std::cout << "saved " << name << std::endl;
    };
    shot("lit", mid, 0.6f, true);
    shot("unlit", mid, 0.6f, false);
    shot("close", l->tileCentreWorld(sf::Vector2f(4.5f, 4.5f)), 0.25f, true);
    ImGui::SFML::Shutdown();
    return 0;
}
