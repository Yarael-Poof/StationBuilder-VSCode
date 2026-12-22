// built by CMake (tools/renders/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from)
// levelling (terrain step 5c) on screen: a test patch, then the same patch with two areas levelled (a hillside cut into
// terraces with ramps between them, and a hollow filled), drawn by the game's own deck drawing, unlit and lit, from its
// deck 0 and from deck 2. the rock goes to and from containers off screen. hidden, 1920 x 1080
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <imgui-SFML.h>
#include <iostream>
#include <memory>
#include "content.h"
#include "decks.h"
#include "world.h"
#include "lineArt.h"
#include "lighting.h"
#include "uiTheme.h"
#include "levelling.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "levelling";
    const unsigned W = 1920, H = 1080;
    sf::RenderWindow window(sf::VideoMode(W, H), "levelling render", sf::Style::None);
    window.setVisible(false);
    if (!ImGui::SFML::Init(window, false)) return 2;
    ImGui::GetIO().IniFilename = nullptr;
    ImFontConfig crisp;
    crisp.OversampleH = 1; crisp.OversampleV = 1; crisp.PixelSnapH = true;
    ImFont* font = ImGui::GetIO().Fonts->AddFontFromFileTTF(uiTheme::fontFile, uiTheme::fontSize(1.f), &crisp, ImGui::GetIO().Fonts->GetGlyphRangesDefault());
    if (!font || !ImGui::SFML::UpdateFontTexture()) return 3;
    {
        ImGuiStyle& style = ImGui::GetStyle();
        style.WindowPadding = ImVec2(0, 0); style.WindowMinSize = ImVec2(1, 1); style.FramePadding = ImVec2(0, 0); style.ItemSpacing = ImVec2(0, 0);
    }
    uiTheme::apply();

    textureManager tm;
    content::load("content");
    content::loadArt(tm);
    simulationManager sim;
    world w(tm, sim);
    vessel& home = w.add("Haxel_Port", false);
    decks::derelictStation(home.layout);
    for (int i = 0; i < 5; i++) sim.step();
    vessel& patch = w.addTerrainPatch(0, 5, 32);
    std::cout << "patch at " << patch.gridOffset.x << "," << patch.gridOffset.y << std::endl;
    for (int i = 0; i < w.count(); i++)
        lineArt::update(w.at(i).layout, tm);
    for (int i = 0; i < 20; i++) sim.step();

    lighting::renderer lit;
    lit.sun = &w.regionAt(0).sun;
    // the game's deck view as main.cpp draws it: the viewed deck and the bodies beside it at that height, with terrain
    auto drawDeckView = [&](vessel& _viewed, int _deck, sf::Vector2f _centre, float _zoom, bool _lit) {
        window.setView(sf::View(_centre, sf::Vector2f(float(W), float(H)) * _zoom));
        window.clear(sf::Color::Black);
        _viewed.layout.setCurrentLevel(_deck);
        std::vector<lighting::deck> shown;
        lighting::deck own;
        own.level = _viewed.layout.getIsoLevel(float(_deck));
        own.levelIndex = _deck;
        own.power = &_viewed.power;
        own.machines = &_viewed.machines;
        if (_viewed.ground)
        {
            _viewed.groundMesh.update(*_viewed.ground, *own.level, _deck);
            own.ground = &_viewed.groundMesh;
            own.builtOnly = true;
        }
        shown.push_back(own);
        _viewed.layout.highlightAllTiles(sf::Color::White);
        for (const besideVessel& b : w.beside(_viewed))
        {
            const int theirDeck = _deck - b.deckOffset;
            if (theirDeck < 0 || theirDeck >= b.other->layout.getLayerListSize())
                continue;
            isometricLevel* theirs = b.other->layout.getIsoLevel(float(theirDeck));
            lighting::deck d;
            d.level = theirs;
            d.levelIndex = theirDeck;
            d.offset = b.offset;
            d.moved.translate(own.level->tileCentreWorld(sf::Vector2f(float(1 + b.offset.x), float(1 + b.offset.y))) - theirs->tileCentreWorld(sf::Vector2f(1.f, 1.f)));
            d.builtOnly = true;
            d.power = &b.other->power;
            d.machines = &b.other->machines;
            if (b.other->ground)
            {
                b.other->groundMesh.update(*b.other->ground, *theirs, theirDeck);
                d.ground = &b.other->groundMesh;
            }
            b.other->layout.highlightAllTiles(sf::Color::White);
            shown.push_back(d);
        }
        lit.options.enabled = _lit;
        if (!lit.draw(window, shown, 1.f / 60.f, false, false))
        {
            std::vector<gridDeck> together;
            for (const lighting::deck& d : shown)
                together.push_back({ d.level, d.offset, d.moved, d.builtOnly, nullptr, d.ground });
            drawDecksTogether(window, together);
        }
    };
    auto save = [&](const std::string& _name) {
        sf::Texture capture;
        capture.create(W, H);
        capture.update(window);
        capture.copyToImage().saveToFile(out + "_" + _name + ".png");
        std::cout << "saved " << _name << std::endl;
    };

    // the patch made into a hillside, rising to the right: a half step every two tiles or so, regolith over rock
    {
        terrain& g = *patch.ground;
        const int top = g.height() - 2;
        for (int j = 0; j <= g.depth(); j++)
            for (int i = 0; i <= g.width(); i++)
                g.setCorner(i, j, 2 + (i * (top - 2) + j * 3) / (g.width() + 3));
        const std::uint8_t rockN = g.groundNumber("rock"), dust = g.groundNumber("regolith");
        for (int y = 1; y <= g.depth(); y++)
            for (int x = 1; x <= g.width(); x++)
            {
                for (int z = 0; z < g.height(); z++) g.setCell(x, y, z, 0);
                g.setBottom(x, y, 0);
                g.fillColumn(x, y, rockN);
                g.setCell(x, y, g.columnTop(x, y) - 1, dust);
            }
        g.changed();
        std::cout << "hillside: half steps 2 to " << top << std::endl;
    }
    const isometricLevel& pl = *patch.layout.getIsoLevel(0.f);
    const sf::Vector2f patchMiddle = pl.tileCentreWorld(sf::Vector2f(16.f, 16.f)) - sf::Vector2f(0.f, 80.f);
    // seen from its top deck (a lower deck cuts the ground away at that deck's top)
    const int topDeck = patch.layout.getLayerListSize() - 1;
    const sf::Vector2f lift(0.f, 40.f * float(topDeck));   //(a deck higher draws 40 px lower: the camera follows)
    auto shots = [&](const std::string& _name) {
        for (int i = 0; i < 2; i++) drawDeckView(patch, topDeck, patchMiddle + lift, 1.0f, false);
        save(_name + "_unlit");
        for (int i = 0; i < 4; i++) drawDeckView(patch, topDeck, patchMiddle + lift, 1.0f, true);
        save(_name + "_lit");
        for (int i = 0; i < 2; i++) drawDeckView(patch, 4, patchMiddle + sf::Vector2f(0.f, 160.f), 1.0f, false);
        save(_name + "_deck4");
        // close up on each area, lit
        const sf::Vector2f areaA = pl.tileCentreWorld(sf::Vector2f(10.5f, 10.5f)) - sf::Vector2f(0.f, 60.f);
        const sf::Vector2f areaB = pl.tileCentreWorld(sf::Vector2f(22.5f, 21.f)) - sf::Vector2f(0.f, 60.f);
        for (int i = 0; i < 4; i++) drawDeckView(patch, topDeck, areaA + lift, 0.45f, true);
        save(_name + "_closeA");
        for (int i = 0; i < 4; i++) drawDeckView(patch, topDeck, areaB + lift, 0.45f, true);
        save(_name + "_closeB");
    };
    shots("before");

    // containers off screen, full of each ground's yield, for the rock to go to and come from
    std::vector<std::unique_ptr<tileObject>> stores;
    for (const char* material : { "regolith", "rock", "stonyiron_chunk", "ice" })
        for (int i = 0; i < 40; i++)
        {
            stores.push_back(std::make_unique<tileObject>(&tm, "cargoContainer"));
            if (i < 20)
                storage::put(*stores.back(), *findMaterial(material), 20000.0);
        }
    patch.levelling.setMoreStores([&](std::vector<tileObject*>& _list) { for (auto& s : stores) _list.push_back(s.get()); });
    const int a = patch.levelling.markArea({ 6, 6 }, { 15, 15 });
    const int b = patch.levelling.markArea({ 18, 18 }, { 27, 24 });
    std::cout << "marked " << a << " + " << b << " tiles; " << patch.levelling.takeProblem() << std::endl;
    int steps = 0;
    while (!patch.levelling.jobs().empty() && steps < 400000) { sim.step(); steps++; }
    std::cout << "levelled in " << steps * simulationManager::tickLength << " s of game time; left: " << patch.levelling.jobs().size() << " " <<
        patch.levelling.takeProblem() << std::endl;
    if (!patch.levelling.jobs().empty())
    {
        const levelJob& j = patch.levelling.jobs().front();
        std::cout << "first left: " << j.tile.x << "," << j.tile.y << " waits for " << (j.waitingForRoom ? "room for " : "") << j.waitingFor << " (" <<
            j.progress() << "); moves:";
        for (const levelPlan::move& m : j.plan.moves)
            std::cout << " " << (m.cut ? "cut " : "fill ") << m.kg << " " << m.material;
        std::cout << std::endl;
    }
    int level = 0;
    for (int y = 1; y <= patch.ground->depth(); y++)
        for (int x = 1; x <= patch.ground->width(); x++)
            level += patch.levelling.level({ x, y });
    std::cout << level << " tiles flat at a deck" << std::endl;
    shots("after");
    ImGui::SFML::Shutdown();
    return 0;
}
