// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// terrain step 1 on screen: a test patch beside the derelict station at home, drawn by the game's own deck drawing
// (unlit: drawDecksTogether; lit: the lighting renderer), from the station's deck 0, from the patch's deck 0 and 2, and
// the nav map. a few lamps set out on the patch's open ground, powered by a generator there. hidden, 1920 x 1080
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <imgui-SFML.h>
#include <iostream>
#include "content.h"
#include "decks.h"
#include "world.h"
#include "navView.h"
#include "lineArt.h"
#include "lighting.h"
#include "uiTheme.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "terrain";
    const unsigned W = 1920, H = 1080;
    sf::RenderWindow window(sf::VideoMode(W, H), "terrain render", sf::Style::None);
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
    navMap nav;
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

    // from the station's deck 0: the patch beside it
    const isometricLevel& st = *home.layout.getIsoLevel(0.f);
    const sf::Vector2f between = (st.tileCentreWorld(sf::Vector2f(24.f, 24.f)) +
        st.tileCentreWorld(sf::Vector2f(float(patch.gridOffset.x - home.gridOffset.x + 16), float(patch.gridOffset.y - home.gridOffset.y + 16)))) * 0.5f;
    for (int i = 0; i < 2; i++) drawDeckView(home, 0, between, 1.6f, false);
    save("station_unlit");
    for (int i = 0; i < 4; i++) drawDeckView(home, 0, between, 1.6f, true);
    save("station_lit");
    // from the patch itself, close up: deck 0, then deck 2 (the ground drawn from that deck's floor)
    const isometricLevel& pl = *patch.layout.getIsoLevel(0.f);
    const sf::Vector2f patchMiddle = pl.tileCentreWorld(sf::Vector2f(16.f, 16.f)) - sf::Vector2f(0.f, 80.f);
    for (int i = 0; i < 2; i++) drawDeckView(patch, 0, patchMiddle, 1.0f, false);
    save("patch_unlit");
    for (int i = 0; i < 4; i++) drawDeckView(patch, 0, patchMiddle, 1.0f, true);
    save("patch_lit");
    for (int i = 0; i < 2; i++) drawDeckView(patch, 2, patchMiddle, 1.0f, false);
    save("patch_deck2");
    // lamps on the patch's open ground (its deck 2, where the ground there is): a generator and cables to them
    {
        isometricLevel& d2 = *patch.layout.getIsoLevel(2.f);
        int placed = 0;
        for (int x = 6; x <= 26; x++)
            placed += d2.addObjectToTile(sf::Vector2f(float(x), 24.f), "floor");
        for (int x = 6; x <= 26; x++)
            placed += d2.addObjectToTile(sf::Vector2f(float(x), 24.f), "cable");
        placed += d2.addObjectToTile(sf::Vector2f(6.f, 24.f), "generator");
        for (int x : { 10, 16, 22, 26 })
            placed += d2.addObjectToTile(sf::Vector2f(float(x), 24.f), "light");
        std::cout << "placed " << placed << " on the patch's deck 2" << std::endl;
        for (int i = 0; i < 30; i++) sim.step();
        lineArt::update(patch.layout, tm);
        for (int i = 0; i < 4; i++) drawDeckView(patch, 2, patchMiddle, 1.0f, true);
        save("patch_lamps_lit");
        w.regionAt(0).sun.strength = 0.f;
        for (int i = 0; i < 4; i++) drawDeckView(patch, 2, patchMiddle, 1.0f, true);
        save("patch_lamps_night");
        w.regionAt(0).sun.strength = 1.f;
    }
    // the patch moved to the station's front left, sharing rows with it: drawn in among the station's rows
    {
        w.placeOnGrid(patch, home.gridOffset + sf::Vector2i(-30, 18), 0);
        const sf::Vector2f c = st.tileCentreWorld(sf::Vector2f(14.f, 36.f));
        for (int i = 0; i < 2; i++) drawDeckView(home, 0, c, 1.5f, false);
        save("front_left");
    }
    // the nav map
    w.setViewed(0);
    window.setView(window.getDefaultView());
    nav.picked = w.numberOf(patch);
    for (int i = 0; i < 3; i++)
    {
        ImGui::SFML::Update(window, sf::seconds(1.f / 60.f));
        window.clear(sf::Color::Black);
        nav.draw(w, 1.f, font);
        nav.drawPanel(w, 8.f, 1.f, font);
        ImGui::SFML::Render(window);
    }
    save("nav");
    ImGui::SFML::Shutdown();
    std::cout << "done\n";
    return 0;
}

