// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// C4 in pictures: a sealed generator room that gets hot, an overloaded cable, a heater on its thermostat
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <imgui-SFML.h>
#include <iostream>
#include "station.h"
#include "tileCatalogue.h"
#include "electricalNetwork.h"
#include "thermalNetwork.h"
#include "thermalView.h"
#include "powerView.h"
#include "tilePanel.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "c4.png";
    const unsigned W = 1600, H = 900;
    sf::RenderWindow window(sf::VideoMode(W, H), "c4 render", sf::Style::None);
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
    st.appendNewIsoLevel(14, 14, 64);
    isometricLevel* l = st.getIsoLevel(0);
    auto put = [&](int x, int y, const char* key) { l->addObjectToTile(sf::Vector2f(float(x), float(y)), key); };
    auto room = [&](int x0, int y0, int x1, int y1) {
        for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) put(x, y, "floor");
        for (int y = y0; y <= y1; y++) { put(x0, y, "wallUL"); put(x1, y, "wallLR"); }
        for (int x = x0; x <= x1; x++) { put(x, y0, "wallUR"); put(x, y1, "wallLL"); }
    };
    // a sealed 2x2 generator room (2..3, 2..3), cabled out to a heated 3x3 room (6..8, 2..4) with its heaters on thermostats
    room(2, 2, 3, 3);
    room(6, 2, 8, 4);
    for (int x = 4; x <= 5; x++) put(x, 3, "floor");   // a corridor floor first, so the cable has something to lie on
    for (int x = 3; x <= 7; x++) put(x, 3, "cable");
    put(3, 3, "generator");
    put(7, 3, "heater"); put(7, 3, "heater");
    for (tileObject* o : l->levelTiles[l->coords2TileIndex(7, 3)].allObjects())
        if (o->tileTextureKey == "heater") l->changeObjectSetting(o, "t", 40);   // run hard: lots of load for the generator
    // an overloaded cable: 3 generators on one tile feeding 6 heaters on the next, on open floor (3..4, 9)
    for (int x = 2; x <= 5; x++) for (int y = 8; y <= 10; y++) put(x, y, "floor");
    put(3, 9, "cable"); put(4, 9, "cable");
    for (int i = 0; i < 3; i++) put(3, 9, "generator");
    for (int i = 0; i < 6; i++) put(4, 9, "heater");
    for (tileObject* o : l->levelTiles[l->coords2TileIndex(4, 9)].allObjects())
        if (o->tileTextureKey == "heater") l->changeObjectSetting(o, "t", 40);
    // a heater on a normal thermostat in a walled room (9..11, 8..10), its own generator outside on the corridor floor
    room(9, 8, 11, 10);
    for (int x = 7; x <= 8; x++) put(x, 9, "floor");
    for (int x = 7; x <= 10; x++) put(x, 9, "cable");
    put(7, 9, "generator");
    put(10, 9, "heater");
    for (tileObject* o : l->levelTiles[l->coords2TileIndex(10, 9)].allObjects())
        if (o->tileTextureKey == "heater") l->changeObjectSetting(o, "t", 23);

    electricalNetwork power(st);
    thermalNetwork heat(st, &power);
    power.setTemperatureSource(&heat);
    simulationManager sim; sim.addSystem(&power); sim.addSystem(&heat);
    for (int i = 0; i < 9000; i++) sim.step();   // 15 minutes

    sf::View view = window.getDefaultView();
    view.setCenter(l->tileCentreWorld(sf::Vector2f(7.f, 6.f)));
    view.zoom(0.75f);
    window.setView(view);
    tilePanel selection;

    struct shot { const char* suffix; sf::Vector2i select; bool heatView; };
    for (const shot& s : { shot{ "_generator.png", { 3, 3 }, false }, shot{ "_heater.png", { 10, 9 }, true } })
    {
        selection.select(0, s.select);
        for (int frame = 0; frame < 4; frame++)
        {
            ImGui::SFML::Update(window, sf::seconds(1.f / 60.f));
            st.highlightAllTiles(sf::Color::White);
            powerView::applyDeviceShading(power, st, 0);
            float bottom = 8.f;
            if (s.heatView)
            {
                thermalView::drawOverlay(heat, 0, l, window);
                bottom = thermalView::drawLegend(heat, 8.f, 1.5f, panel);
            }
            selection.drawOutline(st, 0, window);
            powerView::drawAlerts(power, 0, l, window, panel);
            selection.draw(st, power, &heat, nullptr, bottom + 12.f, 1.5f, panel);
            window.clear(sf::Color::Black);
            st.drawLayer(window, 0);
            ImGui::SFML::Render(window);
            if (frame == 3)
            {
                sf::Texture capture;
                capture.create(W, H);
                capture.update(window);
                capture.copyToImage().saveToFile(out.substr(0, out.size() - 4) + s.suffix);
            }
            window.display();
        }
    }
    std::cout << "generator room " << heat.temperatureAt(0, { 3, 3 }) << " C, heater room " << heat.temperatureAt(0, { 10, 9 }) << " C\n";
    for (int d = 0; d < int(power.devices().size()); d++)
    {
        const electricalDevice& dv = power.devices()[d];
        const networkNode& nd = power.network().nodes()[dv.node];
        std::cout << "  " << dv.type->key << " at " << nd.tile.x << "," << nd.tile.y << " island " << dv.island << " (" << islandStateName(power.islandSolution(dv.island).state)
                  << ") P=" << dv.power.real() << " on=" << dv.switchedOn;
        if (const generatorState* g = power.generatorStatus(d)) std::cout << " tripped=" << g->tripped << " eff=" << g->effectiveRating;
        std::cout << "\n";
    }
    const int gn = heat.network().nodeAt(0, sf::Vector2i(3, 3));
    std::cout << "  thermal (3,3): heatIn=" << heat.heatInput(gn) << " capacity=" << heat.heatCapacity(gn) << " spaceG=" << heat.spaceConductance(gn) << "\n";
    for (int s2 = 0; s2 < 4; s2++) std::cout << "    side " << s2 << " neighbour=" << heat.side(gn, s2).neighbour << " walls=" << heat.side(gn, s2).walls << " G=" << heat.side(gn, s2).conductance << "\n";
    ImGui::SFML::Shutdown();
    return 0;
}
