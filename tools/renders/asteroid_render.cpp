// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// terrain step 4 on screen: asteroids as floating lumps of terrain (terrainMaker::asteroid), drawn by the game's own deck
// drawing. a rounded one, a very rough one and one with a cave, each alone from its top deck, uncut (unlit and lit); the
// cave one cut at its rim, so the cave shows; then the three beside the derelict station, from its deck 0 (uncut, and cut). hidden,
// 1920 x 1080
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <imgui-SFML.h>
#include <iostream>
#include "content.h"
#include "decks.h"
#include "world.h"
#include "lineArt.h"
#include "lighting.h"
#include "terrain.h"
#include "terrainView.h"
#include "uiTheme.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "asteroid";
    const unsigned W = 1920, H = 1080;
    sf::RenderWindow window(sf::VideoMode(W, H), "asteroid render", sf::Style::None);
    window.setVisible(false);
    if (!ImGui::SFML::Init(window, false)) return 2;

    textureManager tm;
    content::load("content");
    content::loadArt(tm);
    simulationManager sim;
    world w(tm, sim);
    vessel& home = w.add("Haxel_Port", false);
    decks::derelictStation(home.layout);
    for (int i = 0; i < 5; i++) sim.step();

    // seeds for the three kinds (the same seed and size make the same asteroid in the world)
    const std::vector<std::pair<std::string, double>> mix = { { "rock", 70 }, { "ironRock", 22 }, { "iceRock", 8 } };
    const int across = 14;
    std::uint32_t roundedSeed = 0, roughSeed = 0, caveSeed = 0;
    for (std::uint32_t s = 1; s < 4000 && (!roundedSeed || !roughSeed || !caveSeed); s++)
    {
        terrain t;
        const terrainMaker::asteroidShape sh = terrainMaker::asteroid(t, s * 7919u, across, mix);
        if (!roundedSeed && sh.roughness < 0.2 && !sh.cave) roundedSeed = s * 7919u;
        if (!roughSeed && sh.roughness > 0.85 && sh.knobs >= 3 && !sh.cave) roughSeed = s * 7919u;
        if (!caveSeed && sh.cave && sh.roughness < 0.6) caveSeed = s * 7919u;
    }
    // near the station's front, apart from each other
    const isometricLevel& st = *home.layout.getIsoLevel(0.f);
    auto areaAt = [&](sf::Vector2i _tile) { return w.gridCorner(0) + vec2(home.gridOffset.x + _tile.x, home.gridOffset.y + _tile.y) * shipTuning::tileMetres; };
    const vec2 aims[3] = { areaAt({ 44, 6 }), areaAt({ 46, 30 }), areaAt({ 22, 46 }) };
    vessel& rounded = w.addAsteroid(0, roundedSeed, across, mix, &aims[0]);
    vessel& rough = w.addAsteroid(0, roughSeed, across, mix, &aims[1]);
    vessel& caved = w.addAsteroid(0, caveSeed, across, mix, &aims[2]);
    for (int i = 0; i < w.count(); i++)
        lineArt::update(w.at(i).layout, tm);
    for (int i = 0; i < 10; i++) sim.step();
    std::cout << "rounded " << rounded.name << " at " << rounded.gridOffset.x << "," << rounded.gridOffset.y << "; rough " << rough.name << "; cave " << caved.name
        << std::endl;

    lighting::renderer lit;
    lit.sun = &w.regionAt(0).sun;
    if (!lit.sun->on()) lit.sun->strength = 1.f;
    // the game's deck view as main.cpp draws it: the viewed deck and the bodies beside it at that height, with terrain
    auto drawDeckView = [&](vessel& _viewed, int _deck, sf::Vector2f _centre, float _zoom, bool _lit, bool _uncut) {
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
            _viewed.groundMesh.update(*_viewed.ground, *own.level, _deck, _uncut);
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
                b.other->groundMesh.update(*b.other->ground, *theirs, theirDeck, _uncut);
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
    // each alone, from its top deck, uncut: where its middle is drawn (its rim below that deck's floor)
    auto alone = [&](vessel& _rock, const std::string& _name) {
        const terrain& g = *_rock.ground;
        const int top = _rock.layout.getLayerListSize() - 1;
        int rim = 0;
        for (int i = 0; i <= g.width(); i++) rim = std::max(rim, g.corner(i, 0));
        const isometricLevel& l = *_rock.layout.getIsoLevel(0.f);
        const float mid = (g.width() + 1) * 0.5f;
        const sf::Vector2f at = l.tileCentreWorld(sf::Vector2f(mid, mid)) + sf::Vector2f(0.f, float(top * terrainTuning::stepsPerDeck - rim) * terrainTuning::stepPx);
        for (int i = 0; i < 2; i++) drawDeckView(_rock, top, at, 0.45f, false, true);
        save(_name);
        for (int i = 0; i < 4; i++) drawDeckView(_rock, top, at, 0.45f, true, true);
        save(_name + "_lit");
        return at;
    };
    alone(rounded, "rounded");
    alone(rough, "rough");
    const sf::Vector2f caveAt = alone(caved, "cave");
    // the cave one cut through its cave (its floor is a half step under the rim: that deck, cut at its top)
    {
        const terrain& g = *caved.ground;
        int rim = 0;
        for (int i = 0; i <= g.width(); i++) rim = std::max(rim, g.corner(i, 0));
        const int caveDeck = (rim - 1) / terrainTuning::stepsPerDeck;
        const int top = caved.layout.getLayerListSize() - 1;
        const sf::Vector2f at = caveAt - sf::Vector2f(0.f, float(top - caveDeck) * terrainTuning::stepsPerDeck * terrainTuning::stepPx);
        for (int i = 0; i < 2; i++) drawDeckView(caved, caveDeck, at, 0.45f, false, false);
        save("cave_cut");
    }
    // the three beside the station, from its deck 0
    const sf::Vector2f between = st.tileCentreWorld(sf::Vector2f(30.f, 26.f));
    for (int i = 0; i < 2; i++) drawDeckView(home, 0, between, 1.7f, false, true);
    save("field");
    for (int i = 0; i < 4; i++) drawDeckView(home, 0, between, 1.7f, true, true);
    save("field_lit");
    // the same with the cutaway on (as the game starts): cut at the top of the station's deck 0
    for (int i = 0; i < 4; i++) drawDeckView(home, 0, between, 1.7f, true, false);
    save("field_cut");
    ImGui::SFML::Shutdown();
    std::cout << "done" << std::endl;
    return 0;
}
