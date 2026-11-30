// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// terrain step 3 on screen: the player walks on a test patch, up towards its high ground, drawn the way main.cpp draws
// the deck (its figure among the tiles, the deck it stands on, the cutaway). the start, after the climb, and the cut
// view from deck 0 and from the top deck. prints the deck and height it stands at, for checking the pictures against.
// hidden, 1920 x 1080
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <imgui-SFML.h>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <vector>
#include "content.h"
#include "decks.h"
#include "world.h"
#include "lineArt.h"
#include "lighting.h"
#include "player.h"
#include "terrain.h"
#include "terrainView.h"
#include "uiTheme.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "terrain_walk";
    const unsigned W = 1920, H = 1080;
    sf::RenderWindow window(sf::VideoMode(W, H), "terrain walk render", sf::Style::None);
    window.setVisible(false);
    if (!ImGui::SFML::Init(window, false)) return 2;
    ImGui::GetIO().IniFilename = nullptr;
    ImFontConfig crisp;
    crisp.OversampleH = 1; crisp.OversampleV = 1; crisp.PixelSnapH = true;
    ImFont* font = ImGui::GetIO().Fonts->AddFontFromFileTTF(uiTheme::fontFile, uiTheme::fontSize(1.f), &crisp, ImGui::GetIO().Fonts->GetGlyphRangesDefault());
    if (!font || !ImGui::SFML::UpdateFontTexture()) return 3;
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
    for (int i = 0; i < w.count(); i++)
        lineArt::update(w.at(i).layout, tm);
    for (int i = 0; i < 20; i++) sim.step();
    lighting::renderer lit;
    lit.sun = &w.regionAt(0).sun;
    playerArt art;
    if (!art.make()) return 4;

    // the player on the patch: its start, then a walk up towards the highest standable tile
    walking::ground land(*patch.layout.getIsoLevel(0.f));
    land.land = patch.ground.get();
    land.decks = patch.layout.getLayerListSize();
    player you;
    if (!you.placeOnLand(w.numberOf(patch), land)) return 5;
    const terrain& g = *patch.ground;
    sf::Vector2i high(1, 1);
    for (int y = 1; y <= g.depth(); y++)
        for (int x = 1; x <= g.width(); x++)
            if (g.standable(x, y) && g.surfaceAt(x, y) > g.surfaceAt(high.x, high.y))
                high = { x, y };
    const isometricLevel& pl = *patch.layout.getIsoLevel(0.f);
    auto report = [&](const std::string& _when) {
        std::cout << _when << ": tile " << you.tile().x << "," << you.tile().y << ", height " << g.surfaceAt(you.position.x, you.position.y)
            << " half steps, deck " << you.deck << ", standable " << g.standable(you.tile().x, you.tile().y) << std::endl;
    };
    report("start");
    // the highest tile it can reach from its start over standable tiles (breadth first, so a route that avoids the cliffs)
    const int gw = g.width(), gd = g.depth();
    std::vector<int> from(size_t(gw * gd), -1);
    std::vector<int> queue{ (you.tile().y - 1) * gw + (you.tile().x - 1) };
    from[size_t(queue[0])] = queue[0];
    for (size_t head = 0; head < queue.size(); head++)
    {
        const int x = queue[head] % gw + 1, y = queue[head] / gw + 1;
        const int dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };
        for (int k = 0; k < 4; k++)
        {
            const int nx = x + dx[k], ny = y + dy[k];
            if (nx < 1 || ny < 1 || nx > gw || ny > gd || !walking::walkable(land, { nx, ny }) || from[size_t((ny - 1) * gw + nx - 1)] >= 0)
                continue;
            from[size_t((ny - 1) * gw + nx - 1)] = queue[head];
            queue.push_back((ny - 1) * gw + nx - 1);
        }
    }
    std::cout << "standable tiles reachable from the start: " << queue.size() << " of " << gw * gd << " tiles" << std::endl;
    int target = queue[0];
    for (int i : queue)
        if (g.surfaceAt(i % gw + 1, i / gw + 1) > g.surfaceAt(target % gw + 1, target / gw + 1))
            target = i;
    std::vector<int> route;
    for (int i = target; i != queue[0]; i = from[size_t(i)])
        route.push_back(i);
    route.push_back(queue[0]);
    std::reverse(route.begin(), route.end());
    // walked along the route, a tile at a time (the screen way to the next tile, until it is there)
    for (int i : route)
    {
        const sf::Vector2i next(i % gw + 1, i / gw + 1);
        for (int step = 0; step < 240; step++)
        {
            const sf::Vector2f to = pl.tileCentreWorld(sf::Vector2f(next)) - pl.tileCentreWorld(you.position);
            const float length = std::sqrt(to.x * to.x + to.y * to.y);
            if (length < 1.f)
                break;
            you.walk(land, to / length, 1.f / 60.f);
        }
    }
    report("after the climb");
    std::cout << "the highest it reached: " << target % gw + 1 << "," << target / gw + 1 << " (" << g.surfaceAt(target % gw + 1, target / gw + 1) << " half steps), over "
        << route.size() << " tiles" << std::endl;
    std::cout << "the highest standable tile of the patch: " << high.x << "," << high.y << " (" << g.surfaceAt(high.x, high.y) << " half steps)" << std::endl;

    // the game's deck view as main.cpp draws it: the deck, the figure among its tiles, the terrain cut at the deck's top
    auto drawDeck = [&](int _deck, sf::Vector2f _centre, float _zoom, bool _lit) {
        window.setView(sf::View(_centre, sf::Vector2f(float(W), float(H)) * _zoom));
        window.clear(sf::Color::Black);
        patch.layout.setCurrentLevel(_deck);
        isometricLevel& level = *patch.layout.getIsoLevel(float(_deck));
        patch.groundMesh.update(g, level, _deck);
        // the figure, on the deck it is on (lifted to its surface, as main.cpp does)
        const bool onThisDeck = you.deck == _deck;
        sf::Sprite sprite;
        deckFigure figure;
        lighting::figure youLit;
        if (onThisDeck)
        {
            const double standing = g.surfaceAt(you.position.x, you.position.y);
            const sf::Vector2f lift(0.f, float(standing - double(_deck * terrainTuning::stepsPerDeck)) * terrainTuning::stepPx);
            sprite.setTexture(art.colours);
            sprite.setTextureRect(playerArt::frameRect(playerArt::frameFor(you.facing)));
            sprite.setOrigin(playerArt::baseX, playerArt::baseY);
            sprite.setPosition(level.tileCentreWorld(you.position) - lift);
            figure.drawable = &sprite;
            figure.over = walking::tilesUnder(level, you.position, player::radius);
            figure.after = figure.over.empty() ? you.tile() : figure.over.back();
            youLit.sprite = &sprite;
            youLit.normals = &art.normals;
            youLit.glow = you.torch ? &art.glowLit : &art.glowDark;
            youLit.tile = you.tile();
            youLit.after = figure.after;
            youLit.over = figure.over;
            youLit.torchFloor = level.tileCentreWorld(you.position + you.facing * player::radius) - lift;
            youLit.torchHeight = playerArt::lensHeight;
            youLit.torchWay = sf::Vector2f(you.facing.x - you.facing.y, (you.facing.x + you.facing.y) * 0.5f);
            youLit.torchReach = you.torch ? player::torchReach : 0.f;
            youLit.torchHalfAngle = player::torchHalfAngle;
        }
        lighting::deck d;
        d.level = &level;
        d.levelIndex = _deck;
        d.power = &patch.power;
        d.machines = &patch.machines;
        d.ground = &patch.groundMesh;
        d.builtOnly = true;
        if (onThisDeck)
            d.figures.push_back(&youLit);
        std::vector<lighting::deck> shown{ d };
        patch.layout.highlightAllTiles(sf::Color::White);
        lit.options.enabled = _lit;
        if (!lit.draw(window, shown, 1.f / 60.f, false, false))
        {
            std::vector<gridDeck> together{ { &level, sf::Vector2i(), sf::Transform(), true, onThisDeck ? &figure : nullptr, &patch.groundMesh } };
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
    const sf::Vector2f centre = pl.tileCentreWorld(you.position) - sf::Vector2f(0.f, 80.f);
    // the start, and after the climb, from the deck the player stands on
    for (int i = 0; i < 2; i++) drawDeck(you.deck, centre, 1.0f, false);
    save("on_deck");
    for (int i = 0; i < 4; i++) drawDeck(you.deck, centre, 1.0f, true);
    save("on_deck_lit");
    // the cutaway: from deck 0 (everything above it cut away), and from the top deck
    for (int i = 0; i < 2; i++) drawDeck(0, pl.tileCentreWorld(sf::Vector2f(16.f, 16.f)) - sf::Vector2f(0.f, 80.f), 1.0f, false);
    save("cut_deck0");
    const int top = int(patch.layout.getLayerListSize()) - 1;
    for (int i = 0; i < 2; i++) drawDeck(top, pl.tileCentreWorld(sf::Vector2f(16.f, 16.f)) - sf::Vector2f(0.f, 80.f), 1.0f, false);
    save("cut_top");
    ImGui::SFML::Shutdown();
    std::cout << "done" << std::endl;
    return 0;
}
