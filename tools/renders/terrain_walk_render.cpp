// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// terrain step 3 on screen: the player walks on a test patch, drawn the way main.cpp draws the deck (its figure among
// the tiles, the deck it stands on, the cutaway). up the ramp to the highest ground; in through the cave's mouth with its
// torch on (by day, and at night); the whole patch from its top deck; the cave's mouth close up (a ring on its floor).
// back at the start, cut and uncut (Ins); the deck buttons with the uncut toggle off and on, as main.cpp draws them.
// the routes are found and walked by tests/land_route.h. prints where it got to, for checking the pictures against.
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
#include "../../tests/land_route.h"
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

    // the player on the patch, at its start; the routes from there up the ramp to the highest ground, and in through the
    // cave's mouth to a floor under rock (tests/land_route.h: found over the floors, walked with player::walk)
    walking::ground land(*patch.layout.getIsoLevel(0.f));
    land.land = patch.ground.get();
    land.decks = patch.layout.getLayerListSize();
    player you;
    if (!you.placeOnLand(w.numberOf(patch), land)) return 5;
    const terrain& g = *patch.ground;
    const isometricLevel& pl = *patch.layout.getIsoLevel(0.f);
    auto report = [&](const std::string& _when) {
        std::cout << _when << ": tile " << you.tile().x << "," << you.tile().y << ", height " << you.height << " half steps, deck " << you.deck << std::endl;
    };
    report("start");
    const landRoute::place start{ you.tile(), you.height };
    sf::Vector2i high(1, 1);
    for (int y = 1; y <= g.depth(); y++)
        for (int x = 1; x <= g.width(); x++)
            if (g.standable(x, y) && g.surfaceAt(x, y) > g.surfaceAt(high.x, high.y))
                high = { x, y };
    const std::vector<landRoute::place> up = landRoute::find(land, start, [&](const landRoute::place& _p) { return _p.tile == high; });
    const std::vector<landRoute::place> in = landRoute::find(land, start, [&](const landRoute::place& _p) {
        for (int f : g.caveFloors(_p.tile.x, _p.tile.y))
            if (std::abs(f - _p.height) < 1e-6 && g.columnTop(_p.tile.x, _p.tile.y) >= f + terrainTuning::headroom + 4)
                return true;   // (a cave's floor well inside, with rock over it)
        return false;
    });
    std::cout << "routes: up the ramp " << up.size() << " tiles, into the cave " << in.size() << " tiles" << std::endl;

    // the game's deck view as main.cpp draws it: the deck, the figure among its tiles, the terrain cut at the deck's top
    auto drawDeck = [&](int _deck, sf::Vector2f _centre, float _zoom, bool _lit, bool _uncut = false) {
        window.setView(sf::View(_centre, sf::Vector2f(float(W), float(H)) * _zoom));
        window.clear(sf::Color::Black);
        patch.layout.setCurrentLevel(_deck);
        isometricLevel& level = *patch.layout.getIsoLevel(float(_deck));
        patch.groundMesh.update(g, level, _deck, _uncut);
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
            youLit.stands = lift.y;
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
    auto atYou = [&]() { return pl.tileCentreWorld(you.position) - sf::Vector2f(0.f, 80.f); };
    // up the ramp to the highest ground, seen from the deck it ends on
    if (!landRoute::walk(you, land, pl, up)) std::cout << "the ramp: didn't get there" << std::endl;
    report("up the ramp");
    for (int i = 0; i < 2; i++) drawDeck(you.deck, atYou(), 1.0f, false);
    save("ramp_top");
    for (int i = 0; i < 4; i++) drawDeck(you.deck, atYou(), 1.0f, true);
    save("ramp_top_lit");
    // from the start, in through the cave's mouth, its torch on: seen from the cave's deck (the hill over it cut away)
    you.placeOnLand(w.numberOf(patch), land);
    you.torch = true;
    if (!landRoute::walk(you, land, pl, in)) std::cout << "the cave: didn't get there" << std::endl;
    report("in the cave");
    for (int i = 0; i < 2; i++) drawDeck(you.deck, atYou(), 1.0f, false);
    save("in_cave");
    w.regionAt(0).sun.strength = 0.f;   // (the sun off, so the torch shows)
    for (int i = 0; i < 4; i++) drawDeck(you.deck, atYou(), 1.0f, true);
    save("in_cave_lit");
    // the cave view: the rest of the ground faded to black, half way and all the way (main.cpp fades it in as the player
    // walks in)
    {
        const std::vector<char> keep = g.caveAround(you.tile().x, you.tile().y, you.height);
        std::cout << "in a cave: " << g.inCave(you.tile().x, you.tile().y, you.height) << ", its tiles " << std::count(keep.begin(), keep.end(), 1) << std::endl;
        patch.groundMesh.setFade(keep, 0.5f);
        for (int i = 0; i < 4; i++) drawDeck(you.deck, atYou(), 1.0f, true);
        save("in_cave_fading_lit");
        patch.groundMesh.setFade(keep, 1.f);
        for (int i = 0; i < 4; i++) drawDeck(you.deck, atYou(), 1.0f, true);
        save("in_cave_faded_lit");
        for (int i = 0; i < 2; i++) drawDeck(you.deck, atYou(), 1.0f, false);
        save("in_cave_faded");
        patch.groundMesh.setFade({}, 0.f);
    }
    w.regionAt(0).sun.strength = 1.f;
    // the whole patch from its top deck: the ramp up the plateau's cliff, the cave's mouth in it
    const int top = int(patch.layout.getLayerListSize()) - 1;
    for (int i = 0; i < 2; i++) drawDeck(top, pl.tileCentreWorld(sf::Vector2f(14.f, 14.f)) - sf::Vector2f(0.f, 120.f), 1.0f, false);
    save("whole");
    // close up on the cave's mouth from the top deck: the first tile along the route into it with a cave's floor
    sf::Vector2i mouth = in.empty() ? sf::Vector2i(16, 16) : in.back().tile;
    double mouthHeight = 0.0;
    for (const landRoute::place& p : in)
        if (!g.caveFloors(p.tile.x, p.tile.y).empty())
        {
            mouth = p.tile;
            mouthHeight = p.height;
            break;
        }
    std::cout << "the cave's mouth at " << mouth.x << "," << mouth.y << " (" << mouthHeight << " half steps)" << std::endl;
    // (where it is drawn from the top deck: its height is below that deck's floor, so lower on the screen)
    const float below = float(top * terrainTuning::stepsPerDeck - mouthHeight) * terrainTuning::stepPx;
    const sf::Vector2f mouthAt = pl.tileCentreWorld(sf::Vector2f(mouth)) + sf::Vector2f(0.f, below - 60.f);
    for (int i = 0; i < 2; i++)
    {
        drawDeck(top, mouthAt, 0.5f, false);
        // (a ring where the mouth's floor is drawn, to find it)
        sf::CircleShape ring(6.f);
        ring.setOrigin(6.f, 6.f);
        ring.setFillColor(sf::Color::Transparent);
        ring.setOutlineColor(sf::Color(0, 220, 255));
        ring.setOutlineThickness(1.5f);
        ring.setPosition(pl.tileCentreWorld(sf::Vector2f(mouth)) + sf::Vector2f(0.f, below));
        window.draw(ring);
    }
    save("mouth");
    for (int i = 0; i < 4; i++) drawDeck(top, mouthAt, 0.5f, true);
    save("mouth_lit");
    // the view uncut (Ins): the player back at its start, its deck cut at the deck's top, then the same uncut
    you.placeOnLand(w.numberOf(patch), land);
    you.torch = false;
    report("back at the start");
    for (int i = 0; i < 2; i++) drawDeck(you.deck, atYou(), 1.0f, false, false);
    save("start_cut");
    for (int i = 0; i < 2; i++) drawDeck(you.deck, atYou(), 1.0f, false, true);
    save("start_uncut");
    // the buttons by the deck buttons as main.cpp draws them (gui::iconButton, gui::iconToggle): up, down, and the uncut
    // toggle, off on the left, on (lit) on the right
    {
        const sf::Texture up = [] { sf::Texture t; t.loadFromFile("up.png"); t.setSmooth(true); return t; }();
        const sf::Texture down = [] { sf::Texture t; t.loadFromFile("down.png"); t.setSmooth(true); return t; }();
        const sf::Texture uncutIcon = [] { sf::Texture t; t.loadFromFile("gui/uncut.png"); t.setSmooth(true); return t; }();
        const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_AlwaysAutoResize;
        const ImVec4 c = uiTheme::text();
        const sf::Color tint(sf::Uint8(c.x * 255.f), sf::Uint8(c.y * 255.f), sf::Uint8(c.z * 255.f));
        auto button = [&](const char* _id, const sf::Texture& _icon, ImVec2 _at, bool _on) {
            ImGui::SetNextWindowPos(_at);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
            ImGui::Begin(_id, nullptr, flags);
            if (_on)
                ImGui::PushStyleColor(ImGuiCol_Button, uiTheme::fillActive());
            ImGui::ImageButton(_id, _icon, sf::Vector2f(48.f, 48.f), sf::Color::Transparent, tint);
            if (_on)
                ImGui::PopStyleColor();
            ImGui::End();
            ImGui::PopStyleVar();
        };
        for (int i = 0; i < 3; i++)
        {
            ImGui::SFML::Update(window, sf::seconds(1.f / 60.f));
            window.setView(window.getDefaultView());
            window.clear(sf::Color(18, 14, 10));
            for (int k = 0; k < 2; k++)
            {
                const float x = 4.f + 240.f * float(k);
                button(k ? "up1" : "up0", up, ImVec2(x, 20), false);
                button(k ? "down1" : "down0", down, ImVec2(x, 90), false);
                button(k ? "uncut1" : "uncut0", uncutIcon, ImVec2(x + 52.f, 90), k == 1);
            }
            ImGui::SFML::Render(window);
        }
        save("buttons");
    }
    ImGui::SFML::Shutdown();
    std::cout << "done" << std::endl;
    return 0;
}
