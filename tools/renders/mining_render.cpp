// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// ship mining step 1 on screen: the starter ship with a sub-surface laser parked beside an asteroid, seen from its deck:
// as it starts, and after a while of cutting; lit and unlit, cut at the deck and uncut. hidden, 1920 x 1080
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <imgui-SFML.h>
#include <iostream>
#include "content.h"
#include "decks.h"
#include "world.h"
#include "lineArt.h"
#include "mining.h"
#include "../../tests/mining_ship.h"
#include "../../tests/small_ship.h"
#include "lighting.h"
#include "terrain.h"
#include "terrainView.h"
#include "uiTheme.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "mining";
    const unsigned W = 1920, H = 1080;
    sf::RenderWindow window(sf::VideoMode(W, H), "mining render", sf::Style::None);
    window.setVisible(false);
    if (!ImGui::SFML::Init(window, false)) return 2;

    textureManager tm;
    content::load("content");
    content::loadArt(tm);
    miningView::loadArt(tm);
    simulationManager sim;
    world w(tm, sim);
    vessel& home = w.add("Haxel_Port", false);
    decks::derelictStation(home.layout);
    for (int i = 0; i < 5; i++) sim.step();

    const std::vector<std::pair<std::string, double>> mix = { { "rock", 70 }, { "ironRock", 22 }, { "iceRock", 8 } };
    const vec2 aim = w.gridCorner(0) + vec2(120.0, 20.0) * shipTuning::tileMetres;
    vessel& rock = w.addAsteroid(0, 7919u * 3u, 14, mix, &aim);
    vessel& ship = w.newShip(smallShip::layout);
    tileObject *laser = nullptr, *store = nullptr;
    if (!miningShip::fit(ship, laser, store, true) || !miningShip::parkBeside(w, ship, rock)) return 3;
    laser->setSetting("on", 1.0);
    ship.layout.getIsoLevel(0.f)->markChanged();
    for (int i = 0; i < w.count(); i++)
        lineArt::update(w.at(i).layout, tm);
    for (int i = 0; i < 20; i++) sim.step();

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
    const isometricLevel& deck = *ship.layout.getIsoLevel(0.f);
    const sf::Vector2i mid = rock.gridOffset - ship.gridOffset + sf::Vector2i(rock.ground->width() / 2, rock.ground->depth() / 2);
    const sf::Vector2f at = deck.tileCentreWorld(sf::Vector2f(float(mid.x + 14), float(mid.y + 13)) * 0.5f);
    auto shots = [&](const std::string& _name) {
        for (const bool uncut : { false, true })
            for (const bool isLit : { false, true })
            {
                for (int i = 0; i < 4; i++) drawDeckView(ship, 0, at, 0.75f, isLit, uncut);
                window.setView(sf::View(at, sf::Vector2f(float(W), float(H)) * 0.75f));
                miningView::draw(window, deck, 0, ship.mining, { 0, 0 }, 0, uncut, float(w.gameSeconds()));
                miningView::drawLoose(window, tm, w, ship, 0, uncut, 0.f, isLit);
                save(_name + (uncut ? "_uncut" : "_cut") + (isLit ? "_lit" : ""));
            }
        std::cout << miningStatusName(ship.mining.lasers()[0].status) << std::endl;
    };
    // the limpet on its way out, and on its way back with a piece, each time well clear of its bay
    const limpet& drone = ship.limpets.limpets().front();
    auto runTo = [&](limpetStatus _status, double _far) {
        for (int i = 0; i < 20000; i++)
        {
            sim.step();
            if (i % 100 == 0) storage::empty(*store);
            const double dx = drone.at.x - (drone.tile.x + ship.gridOffset.x), dy = drone.at.y - (drone.tile.y + ship.gridOffset.y);
            if (drone.status == _status && std::hypot(dx, dy) > _far) return;
        }
        std::cout << "(it never got there)" << std::endl;
    };
    shots("start");
    runTo(limpetStatus::going, 2.0);
    shots("going");
    runTo(limpetStatus::returning, 2.0);
    shots("returning");
    // half an hour on, deeper in
    for (int i = 0; i < 18000; i++)
    {
        sim.step();
        if (i % 100 == 0) storage::empty(*store);
    }
    runTo(limpetStatus::returning, 3.0);
    shots("later");
    ImGui::SFML::Shutdown();
    std::cout << "done" << std::endl;
    return 0;
}
