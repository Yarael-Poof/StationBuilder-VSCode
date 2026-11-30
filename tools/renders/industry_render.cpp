// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// machines that make things: a mining intake feeding a smelter feeding a crate by tube, and a recycler melting ice from
// a crate into a tank, each on its own generator. the logistics view with the smelter's panel, then the plain scene
// with the recycler's panel
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <imgui-SFML.h>
#include <iostream>
#include "station.h"
#include "tileCatalogue.h"
#include "content.h"
#include "electricalNetwork.h"
#include "fluidNetwork.h"
#include "thermalNetwork.h"
#include "logistics.h"
#include "logisticsView.h"
#include "processing.h"
#include "tilePanel.h"
#include "lineArt.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "industry.png";
    const unsigned W = 1600, H = 1000;
    sf::RenderWindow window(sf::VideoMode(W, H), "industry render", sf::Style::None);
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
    st.appendNewIsoLevel(13, 10, 64, "floor");
    isometricLevel* l = st.getIsoLevel(0);
    auto put = [&](int x, int y, const char* key) { if (!l->addObjectToTile(sf::Vector2f(float(x), float(y)), key)) std::cout << "refused " << key << "\n"; };
    auto objectAt = [&](int x, int y, const char* key) -> tileObject* {
        for (tileObject* o : l->levelTiles[l->coords2TileIndex(x, y)].allObjects()) if (o->tileTextureKey == key) return &o->machine();
        return nullptr;
    };
    put(2, 2, "miningIntake");                                          // 2,2 - 3,3: power in at 2,2 UL, items out at 3,3 LR
    put(1, 2, "cable"); put(1, 3, "cable"); put(1, 3, "generator");
    put(4, 3, "tube"); put(5, 3, "tube");
    put(6, 3, "smelter");                                               // 6,3 - 7,4: items in 6,3 UL, power 7,3 UR, out 7,4 LR
    put(7, 2, "cable"); put(8, 2, "cable"); put(8, 2, "generator");
    put(8, 4, "tube"); put(9, 4, "tube"); put(10, 4, "crate");
    put(3, 7, "recycler");                                              // 3,7 - 4,7: items in 3,7 UL, power 3,7 LL, liquid out 4,7 LR
    put(2, 7, "crate");
    put(3, 8, "cable"); put(3, 8, "generator");
    put(5, 7, "pipe"); put(6, 7, "tank");
    objectAt(6, 7, "tank")->clearContents();
    storage::put(*objectAt(2, 7, "crate"), *findMaterial("ice"), 300);
    recipes::choose(*objectAt(4, 7, "recycler"), 1);
    l->markChanged();
    lineArt::update(st, tm);

    electricalNetwork power(st);
    fluidNetwork liquid(st, &power);
    thermalNetwork heat(st, &power);
    logisticsNetwork items(st);
    processingSystem machines(st, &power, &liquid, &heat);
    heat.addHeatSource(&liquid);
    heat.addHeatSource(&machines);
    power.setTemperatureSource(&heat);
    liquid.setTemperatureSource(&heat);
    for (int i = 0; i < 270; i++) { power.tick(0.1); liquid.tick(0.1); heat.tick(0.1); items.tick(0.1); machines.tick(0.1); }
    for (const processorState& s : machines.machines())
        std::cout << s.machine->type->name << ": " << processingSystem::describe(s) << ", progress " << s.machine->progress << ", power " << s.powerFraction << "\n";

    sf::View view = window.getDefaultView();
    view.setCenter(l->tileCentreWorld(sf::Vector2f(6.f, 5.5f)) + sf::Vector2f(150.f, 0.f));
    view.zoom(0.62f);
    window.setView(view);
    tilePanel selection;
    for (int pass = 0; pass < 2; pass++)
    {
        selection.select(0, pass == 0 ? sf::Vector2i(7, 4) : sf::Vector2i(4, 7));
        for (int frame = 0; frame < 4; frame++)
        {
            ImGui::SFML::Update(window, sf::seconds(1.f / 60.f));
            st.highlightAllTiles(sf::Color::White);
            float bottom = 8.f;
            if (pass == 0)
            {
                logisticsView::drawOverlay(items, 0, l, window, 0.3, panel, &machines);
                bottom = logisticsView::drawLegend(items, 8.f, 1.5f, panel, &machines);
            }
            selection.drawOutline(st, 0, window);
            selection.draw(st, power, &heat, &liquid, bottom + 12.f, 1.5f, panel, &items, &machines);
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
