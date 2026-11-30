// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// made regions on screen: a new game's sector map (charted, unexplored); an asteroid field made (its nav map, and the
// deck view over a few asteroids: rock, iron rock, ice rock); an old relay made, a ship docked at its jetty (lit and
// unlit, and its nav map); the wrecked freighter. hidden window, 1920 x 1080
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
    const std::string out = argc > 1 ? argv[1] : "regiongen";
    const unsigned W = 1920, H = 1080;
    sf::RenderWindow window(sf::VideoMode(W, H), "regiongen render", sf::Style::None);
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
    w.startingRegions(777);
    vessel& ship = w.newShip();
    for (int i = 0; i < 5; i++) sim.step();

    lighting::renderer lit;
    navMap nav;
    auto drawDeckView = [&](vessel& _viewed, sf::Vector2f _centre, float _zoom, bool _lit) {
        window.setView(sf::View(_centre, sf::Vector2f(float(W), float(H)) * _zoom));
        window.clear(sf::Color::Black);
        std::vector<lighting::deck> shown;
        lighting::deck own;
        own.level = _viewed.layout.getIsoLevel(0.f);
        own.levelIndex = 0;
        own.power = &_viewed.power;
        own.machines = &_viewed.machines;
        shown.push_back(own);
        _viewed.layout.highlightAllTiles(sf::Color::White);
        for (const besideVessel& b : w.beside(_viewed))
        {
            const int theirDeck = -b.deckOffset;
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
            b.other->layout.highlightAllTiles(sf::Color::White);
            shown.push_back(d);
        }
        lit.options.enabled = _lit;
        if (!lit.draw(window, shown, 1.f / 60.f, false, false))
        {
            std::vector<gridDeck> together;
            for (const lighting::deck& d : shown)
                together.push_back({ d.level, d.offset, d.moved, d.builtOnly, nullptr });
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
    auto gui = [&](int _picked, bool _sector) {
        w.setViewed(_picked);
        window.setView(window.getDefaultView());
        nav.sector = _sector;
        nav.picked = _picked;
        for (int i = 0; i < 3; i++)
        {
            ImGui::SFML::Update(window, sf::seconds(1.f / 60.f));
            window.clear(sf::Color::Black);
            nav.draw(w, 1.f, font);
            nav.drawPanel(w, 8.f, 1.f, font);
            ImGui::SFML::Render(window);
        }
    };

    // the sector map of a new game: five regions charted, none explored
    gui(w.numberOf(ship), true);
    save("sector");

    // an asteroid field, made as the ship arrives
    const int field = w.addRegionOfKind(*findRegionKind("asteroid_field"), 9001, vec2(25.0, 5.0));
    w.jumpTo(ship, field);
    for (int i = 0; i < w.count(); i++) lineArt::update(w.at(i).layout, tm);
    for (int i = 0; i < 10; i++) sim.step();
    // the asteroid nearest the region's middle, viewed with the ones beside it
    vessel* middleRock = nullptr;
    double best = 1e18;
    for (int i : w.bodiesIn(field))
        if (w.at(i).kind == bodyKind::asteroid)
        {
            const vec2 p = w.at(i).flight.position;
            const double d = p.x * p.x + p.y * p.y;
            if (d < best) { best = d; middleRock = &w.at(i); }
        }
    gui(middleRock ? w.numberOf(*middleRock) : w.numberOf(ship), false);
    save("field_nav");
    if (middleRock)
    {
        isometricLevel& l = *middleRock->layout.getIsoLevel(0.f);
        const sf::Vector2f c = l.tileCentreWorld(sf::Vector2f(l.getSizeW() * 0.5f, l.getSizeH() * 0.5f));
        for (int i = 0; i < 4; i++) drawDeckView(*middleRock, c, 0.9f, false);
        save("field_close");
        for (int i = 0; i < 2; i++) drawDeckView(*middleRock, c, 4.0f, false);
        save("field_wide");
    }

    // an old relay: the ship docks at its jetty
    const int relay = w.addRegionOfKind(*findRegionKind("derelict_station"), 31337, vec2(-30.0, 10.0));
    w.jumpTo(ship, relay);
    for (int i = 0; i < w.count(); i++) lineArt::update(w.at(i).layout, tm);
    vessel* wreck = nullptr;
    for (int i : w.bodiesIn(relay))
        if (w.at(i).kind == bodyKind::derelict && w.at(i).name.rfind("Old relay", 0) == 0) wreck = &w.at(i);
    if (wreck)
    {
        for (const world::dockChoice& c : w.dockChoices(ship))
            if (c.dock.owner == wreck && c.usable) { w.startDocking(ship, c.dock); break; }
        int steps = 0;
        while (steps < 20000 && !(w.linkOf(ship) && w.linkOf(ship)->docked)) { sim.step(); steps++; }
        std::cout << "docked: " << (w.linkOf(ship) && w.linkOf(ship)->docked) << " after " << steps * 0.1 << " s" << std::endl;
        for (int i = 0; i < 20; i++) sim.step();
        gui(w.numberOf(*wreck), false);
        save("relay_nav");
        isometricLevel& l = *wreck->layout.getIsoLevel(0.f);
        const sf::Vector2f c = l.tileCentreWorld(sf::Vector2f(l.getSizeW() * 0.55f + 2.f, l.getSizeH() * 0.5f));
        for (int i = 0; i < 4; i++) drawDeckView(*wreck, c, 1.0f, false);
        save("relay_unlit");
        for (int i = 0; i < 4; i++) drawDeckView(*wreck, c, 1.0f, true);
        save("relay_lit");
    }

    // the wrecked freighter, made on its own in another field
    const int other = w.addRegionOfKind(*findRegionKind("asteroid_field"), 5, vec2(40.0, -20.0));
    w.regionAt(other).generated = true;   // (empty: just the freighter)
    derelictRule rule = findRegionKind("asteroid_field")->derelicts[0];
    vessel* freighter = w.addDerelict(other, rule, 77);
    if (freighter)
    {
        lineArt::update(freighter->layout, tm);
        isometricLevel& l = *freighter->layout.getIsoLevel(0.f);
        const sf::Vector2f c = l.tileCentreWorld(sf::Vector2f(l.getSizeW() * 0.5f, l.getSizeH() * 0.5f));
        for (int i = 0; i < 3; i++) drawDeckView(*freighter, c, 0.9f, false);
        save("freighter");
    }
    // the sector map again: two explored, the rest not
    gui(w.numberOf(ship), true);
    save("sector_after");
    ImGui::SFML::Shutdown();
    std::cout << "done\n";
    return 0;
}
