// built by CMake (tools/renders/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files it writes
// landing sites on screen: a dusty moon made as a ship arrives, the ship landed on its flat ground (lit by the site's
// sun, and unlit), the whole site from above (uncut), and an ice moon. it times the making, the drawn mesh and a frame
// (a 256 x 256 site is big). hidden, 1920 x 1080
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <imgui-SFML.h>
#include <chrono>
#include <iostream>
#include "content.h"
#include "decks.h"
#include "world.h"
#include "lineArt.h"
#include "lighting.h"
#include "uiTheme.h"
#include "navView.h"

namespace
{
    double msSince(std::chrono::steady_clock::time_point _from)
    {
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - _from).count();
    }
}

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "site";
    const unsigned W = 1920, H = 1080;
    sf::RenderWindow window(sf::VideoMode(W, H), "site render", sf::Style::None);
    window.setVisible(false);
    if (!ImGui::SFML::Init(window, false)) return 2;
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().Fonts->AddFontFromFileTTF(uiTheme::fontFile, uiTheme::fontSize(1.f));
    if (!ImGui::SFML::UpdateFontTexture()) return 3;
    uiTheme::apply();

    textureManager tm;
    content::load("content");
    content::loadArt(tm);
    simulationManager sim;
    world w(tm, sim);
    vessel& home = w.add("Haxel_Port", false);
    decks::derelictStation(home.layout);
    vessel& ship = w.newShip();
    for (int i = 0; i < 5; i++) sim.step();

    lighting::renderer lit;
    // the game's deck view as main.cpp draws it: the viewed deck and the bodies beside it at that height, with terrain
    auto drawDeckView = [&](vessel& _viewed, int _deck, sf::Vector2f _centre, float _zoom, bool _lit, bool _uncut) {
        window.setView(sf::View(_centre, sf::Vector2f(float(W), float(H)) * _zoom));
        window.clear(sf::Color::Black);
        _viewed.layout.setCurrentLevel(_deck);
        lit.sun = _viewed.region >= 0 ? &w.regionAt(_viewed.region).sun : nullptr;
        lit.air = w.airOf(_viewed.region);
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

    const regionKindInfo* dusty = findRegionKind("dusty_moon");
    const regionKindInfo* icy = findRegionKind("ice_moon");
    if (!dusty || !icy) { std::cout << "the landing site kinds aren't in the content" << std::endl; return 4; }

    // where making a site's time goes
    {
        auto t = std::chrono::steady_clock::now();
        terrain alone;
        terrainMaker::site(alone, 4242, dusty->surface);
        std::cout << "  the terrain alone: " << msSince(t) << " ms" << std::endl;
        t = std::chrono::steady_clock::now();
        station decksAlone(&tm);
        for (int k = 0; k < 12; k++) decksAlone.appendNewIsoLevel(256.f, 256.f, 64.f, "");
        std::cout << "  12 bare decks of 256 x 256: " << msSince(t) << " ms" << std::endl;
        t = std::chrono::steady_clock::now();
        for (int k = 0; k < 12; k++) decks::addArea(*decksAlone.getIsoLevel(float(k)), sf::Vector2i(1, 1), sf::Vector2i(256, 256));
        std::cout << "  their areas: " << msSince(t) << " ms" << std::endl;
    }
    // a dusty moon, made as the ship arrives
    const int moon = w.addRegionOfKind(*dusty, 4242, vec2(30.0, 0.0));
    auto t0 = std::chrono::steady_clock::now();
    w.jumpTo(ship, moon);
    w.bringDown(ship);
    std::cout << "made the site in " << msSince(t0) << " ms" << std::endl;
    const vessel* siteBody = w.surfaceOf(moon);
    if (!siteBody) { std::cout << "no site" << std::endl; return 5; }
    vessel& site = *const_cast<vessel*>(siteBody);
    std::cout << "site: " << site.ground->width() << " x " << site.ground->depth() << ", " << site.layout.getLayerListSize() << " decks, at " << site.gridOffset.x << ","
        << site.gridOffset.y << " deck offset " << site.deckOffset << std::endl;
    // land: fly over the middle and land
    const vec2 over = w.gridCorner(moon) + vec2(site.gridOffset.x + site.ground->width() * 0.5, site.gridOffset.y + site.ground->depth() * 0.5) * shipTuning::tileMetres;
    ship.flight.position = over;
    ship.flight.velocity = vec2(0.0, 0.0);
    ship.flight.heading = 0.0;
    ship.flight.holdHere();
    for (int i = 0; i < 5; i++) sim.step();
    std::string why;
    if (!w.parkHere(ship, &why)) std::cout << "landing refused: " << why << std::endl;
    int steps = 0;
    while (!ship.onGrid && steps < 6000) { sim.step(); steps++; }
    std::cout << "landed: " << ship.onGrid << " after " << steps * 0.1 << " s, at " << ship.gridOffset.x << "," << ship.gridOffset.y << " deck " << ship.deckOffset << std::endl;
    for (int i = 0; i < w.count(); i++) lineArt::update(w.at(i).layout, tm);

    // from the ship's deck 0: the ship on the ground, the site round it
    w.setViewed(w.numberOf(ship));
    const sf::Vector2f shipMiddle = ship.layout.getIsoLevel(0.f)->tileCentreWorld(sf::Vector2f(12.f, 11.f));
    t0 = std::chrono::steady_clock::now();
    drawDeckView(ship, 0, shipMiddle, 1.6f, false, true);
    std::cout << "first frame (the site's mesh made) " << msSince(t0) << " ms" << std::endl;
    t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 5; i++) drawDeckView(ship, 0, shipMiddle, 1.6f, false, true);
    std::cout << "a frame, unlit: " << msSince(t0) / 5.0 << " ms" << std::endl;
    save("landed_unlit");
    // where a frame's time goes
    {
        t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < 5; i++) site.layout.highlightAllTiles(sf::Color::White);
        std::cout << "  the site's highlight reset: " << msSince(t0) / 5.0 << " ms" << std::endl;
        isometricLevel& sd = *site.layout.getIsoLevel(float(-site.deckOffset));
        site.groundMesh.update(*site.ground, sd, -site.deckOffset, true);
        std::vector<gridDeck> alone{ { &sd, sf::Vector2i(0, 0), sf::Transform(), true, nullptr, &site.groundMesh } };
        window.setView(sf::View(sd.tileCentreWorld(sf::Vector2f(128.f, 128.f)), sf::Vector2f(float(W), float(H)) * 1.6f));
        drawDecksTogether(window, alone);
        t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < 5; i++) drawDecksTogether(window, alone);
        std::cout << "  the site's deck and ground alone: " << msSince(t0) / 5.0 << " ms" << std::endl;
        size_t verts = 0;
        for (int y = 1; y <= site.ground->depth(); y++) verts += site.groundMesh.vertices(y, 1, site.ground->width());
        std::cout << "  the whole site's vertices: " << verts << std::endl;
        std::vector<gridDeck> deckOnly{ { &sd, sf::Vector2i(0, 0), sf::Transform(), true, nullptr, nullptr } };
        t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < 5; i++) drawDecksTogether(window, deckOnly);
        std::cout << "  the site's deck, no ground: " << msSince(t0) / 5.0 << " ms" << std::endl;
    }
    t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 5; i++) drawDeckView(ship, 0, shipMiddle, 1.6f, true, true);
    std::cout << "a frame, lit: " << msSince(t0) / 5.0 << " ms" << std::endl;
    save("landed_lit");
    // what the player feels on a site, from the site's own deck at the flat ground: steady frames, a deck change, Ins
    {
        w.setViewed(w.numberOf(site));
        const int flatDeck = -site.deckOffset;
        const isometricLevel& fl = *site.layout.getIsoLevel(float(flatDeck));
        const sf::Vector2f at = fl.tileCentreWorld(sf::Vector2f(120.f, 120.f));
        auto frames = [&](int _deck, bool _lit, bool _uncut, int _n) {
            const auto t = std::chrono::steady_clock::now();
            for (int i = 0; i < _n; i++) drawDeckView(site, _deck, at, 1.0f, _lit, _uncut);
            return msSince(t) / _n;
        };
        frames(flatDeck, true, false, 3);
        std::cout << "  steady frame, lit: " << frames(flatDeck, true, false, 10) << " ms; unlit: " << frames(flatDeck, false, false, 10) << " ms" << std::endl;
        std::cout << "  first frame after a deck up, lit: " << frames(flatDeck + 1, true, false, 1) << " ms; then " << frames(flatDeck + 1, true, false, 5) << " ms" << std::endl;
        std::cout << "  first frame back down, lit: " << frames(flatDeck, true, false, 1) << " ms" << std::endl;
        std::cout << "  first frame after Ins, lit: " << frames(flatDeck, true, true, 1) << " ms; then " << frames(flatDeck, true, true, 5) << " ms" << std::endl;
        std::cout << "  first frame after Ins again, lit: " << frames(flatDeck, true, false, 1) << " ms" << std::endl;
        std::cout << "  first frame after a deck up, unlit: " << frames(flatDeck + 2, false, false, 1) << " ms" << std::endl;
        {
            site.groundMesh.update(*site.ground, fl, flatDeck + 3, false);
            const auto t = std::chrono::steady_clock::now();
            size_t v = 0;
            for (int y = 100; y <= 160; y++) v += site.groundMesh.vertices(y, 1, 256);
            std::cout << "  building 61 rows of the mesh alone: " << msSince(t) << " ms (" << v << " vertices)" << std::endl;
        }
        // walking: the view moving a little each frame
        const auto t = std::chrono::steady_clock::now();
        for (int i = 0; i < 30; i++) drawDeckView(site, flatDeck, at + sf::Vector2f(i * 6.f, i * 3.f), 1.0f, true, false);
        std::cout << "  frames while the view moves, lit: " << msSince(t) / 30 << " ms" << std::endl;
        // building on the site: a floor placed, then the tick that takes it in (the networks and the rest), the line
        // art, and the next frame
        {
            frames(flatDeck, true, false, 2);
            isometricLevel& placeOn = *site.layout.getIsoLevel(float(flatDeck));
            auto t1 = std::chrono::steady_clock::now();
            const bool placed = placeOn.addObjectToTile(sf::Vector2f(120.f, 121.f), "floor", "");
            const double placeMs = msSince(t1);
            t1 = std::chrono::steady_clock::now();
            sim.step();
            const double tickMs = msSince(t1);
            t1 = std::chrono::steady_clock::now();
            lineArt::update(site.layout, tm);
            const double artMs = msSince(t1);
            const double frameMs = frames(flatDeck, true, false, 1);
            t1 = std::chrono::steady_clock::now();
            sim.step();
            const double nextTickMs = msSince(t1);
            std::cout << "  a floor placed on the site" << (placed ? "" : " (refused)") << ": " << placeMs << " ms; the tick after it " << tickMs
                << " ms; line art " << artMs << " ms; the frame after " << frameMs << " ms; a tick with nothing changed " << nextTickMs << " ms" << std::endl;
        }
    }
    // its day: dawn, noon, dusk and night from the ship
    {
        lighting::sunlight& sun = w.regionAt(moon).sun;
        for (const auto& [t, name] : { std::pair<double, const char*>{ 0.27, "dawn" }, { 0.5, "noon" }, { 0.72, "dusk" }, { 0.95, "night" } })
        {
            sun.setTimeOfDay(t, lit.gameSeconds);
            for (int i = 0; i < 3; i++) drawDeckView(ship, 0, shipMiddle, 1.6f, true, true);
            save(std::string("day_") + name);
            std::cout << "  " << name << ": " << sun.clockText(lit.gameSeconds) << std::endl;
        }
        sun.setTimeOfDay(0.5, lit.gameSeconds);
    }
    // the whole site from above, uncut, lit
    const isometricLevel& sl = *site.layout.getIsoLevel(0.f);
    const sf::Vector2f siteMiddle = sl.tileCentreWorld(sf::Vector2f(site.ground->width() * 0.5f, site.ground->depth() * 0.5f));
    for (int i = 0; i < 3; i++) drawDeckView(site, 0, siteMiddle, 9.0f, true, true);
    save("site_whole");
    for (int i = 0; i < 3; i++) drawDeckView(site, 0, siteMiddle - sf::Vector2f(900.f, 300.f), 2.5f, true, true);
    save("site_closer");
    // craters, rocks and a cliff at the size they are played at
    for (int i = 0; i < 3; i++) drawDeckView(site, 0, siteMiddle - sf::Vector2f(850.f, 900.f), 1.0f, true, true);
    save("site_craters");
    for (int i = 0; i < 3; i++) drawDeckView(site, 0, siteMiddle + sf::Vector2f(-1500.f, 700.f), 1.0f, true, true);
    save("site_cliff");

    // the region's nav map (the site's outline: one square a tile), and the sector map
    {
        navMap nav;
        w.setViewed(w.numberOf(site));
        window.setView(window.getDefaultView());
        nav.picked = w.numberOf(site);
        for (int i = 0; i < 3; i++)
        {
            ImGui::SFML::Update(window, sf::seconds(1.f / 60.f));
            window.clear(sf::Color::Black);
            nav.draw(w, 1.f, nullptr);
            nav.drawPanel(w, 8.f, 1.f, nullptr);
            ImGui::SFML::Render(window);
        }
        save("nav");
        std::cout << "  the nav map drew" << std::endl;
    }
    // an ice moon
    const int ice = w.addRegionOfKind(*icy, 777, vec2(-30.0, 0.0));
    t0 = std::chrono::steady_clock::now();
    w.jumpTo(ship, ice);
    w.bringDown(ship);
    std::cout << "made the ice site in " << msSince(t0) << " ms" << std::endl;
    if (const vessel* iceSite = w.surfaceOf(ice))
    {
        vessel& is = *const_cast<vessel*>(iceSite);
        const sf::Vector2f m = is.layout.getIsoLevel(0.f)->tileCentreWorld(sf::Vector2f(is.ground->width() * 0.5f, is.ground->depth() * 0.5f));
        for (int i = 0; i < 3; i++) drawDeckView(is, 0, m - sf::Vector2f(-600.f, 200.f), 2.5f, true, true);
        save("ice_closer");
        for (int i = 0; i < 3; i++) drawDeckView(is, 0, m - sf::Vector2f(300.f, -500.f), 1.0f, true, true);
        save("ice_cliff");
    }
    // a temperate world: the ship landed near its lake, then the whole site
    if (const regionKindInfo* mild = findRegionKind("temperate_world"))
    {
        const int region = w.addRegionOfKind(*mild, 91, vec2(0.0, 40.0));
        w.jumpTo(ship, region);
        w.bringDown(ship);
        vessel& site = *const_cast<vessel*>(w.surfaceOf(region));
        const int deck = -site.deckOffset;
        w.placeOnGrid(ship, site.gridOffset + sf::Vector2i(119, 119), 0);
        w.clearGrounds(region);
        for (int i = 0; i < w.count(); i++) lineArt::update(w.at(i).layout, tm);
        w.regionAt(region).sun.setTimeOfDay(0.5, lit.gameSeconds);
        const sf::Vector2f m = site.layout.getIsoLevel(float(deck))->tileCentreWorld(sf::Vector2f(128.5f, 128.5f));
        for (int i = 0; i < 4; i++) drawDeckView(site, deck, m, 1.6f, true, true);
        save("mild_landed");
        // along its river, a way off from the lake
        const std::vector<sf::Vector2f>& path = site.ground->rivers().front().path;
        sf::Vector2f up(0.f, 0.f);
        for (const sf::Vector2f& p : path)
            if (std::abs(std::hypot(p.x - 128.f, p.y - 128.f) - 75.f) < 3.f) up = p;
        const sf::Vector2f river = site.layout.getIsoLevel(float(deck))->tileCentreWorld(up);
        for (int i = 0; i < 4; i++) drawDeckView(site, deck, river, 1.2f, true, true);
        save("mild_river");
        drawDeckView(site, deck + 1, river, 1.2f, true, true);
        save("mild_river_up");
        for (int i = 0; i < 4; i++) drawDeckView(site, deck, m, 1.6f, true, true);
        t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < 5; i++) drawDeckView(site, deck, m, 1.6f, true, true);
        std::cout << "  temperate, steady frame, lit: " << msSince(t0) / 5 << " ms" << std::endl;
        drawDeckView(site, deck, m, 1.6f, false, true);
        save("mild_unlit");
        for (int i = 0; i < 3; i++) drawDeckView(site, deck, m, 9.0f, true, true);
        save("mild_whole");
        w.regionAt(region).sun.setTimeOfDay(0.70, lit.gameSeconds);
        for (int i = 0; i < 3; i++) drawDeckView(site, deck, m, 1.6f, true, true);
        save("mild_dusk");
    }
    // the sea along a coast, islands in the evening, and a wetland in the rain
    const char* others[] = { "temperate_coast", "temperate_isles", "temperate_wetland" };
    for (int k = 0; k < 3; k++)
    {
        const regionKindInfo* kind = findRegionKind(others[k]);
        if (!kind)
            continue;
        const std::string name = std::string("mild_") + (k == 0 ? "coast" : k == 1 ? "isles" : "wetland");
        const int region = w.addRegionOfKind(*kind, 91, vec2(10.0 + k * 10.0, 40.0));
        w.jumpTo(ship, region);
        w.bringDown(ship);
        const vessel* at = w.surfaceOf(region);
        if (!at)
            continue;
        vessel& site = *const_cast<vessel*>(at);
        const int deck = -site.deckOffset;
        w.placeOnGrid(ship, site.gridOffset + sf::Vector2i(123, 123), 0);
        w.clearGrounds(region);
        for (int i = 0; i < w.count(); i++) lineArt::update(w.at(i).layout, tm);
        w.regionAt(region).sun.setTimeOfDay(k == 1 ? 0.70 : 0.5, lit.gameSeconds);
        auto middleOf = [&](float _x, float _y) { return site.layout.getIsoLevel(float(deck))->tileCentreWorld(sf::Vector2f(_x, _y)); };
        const sf::Vector2f m = middleOf(128.5f, 128.5f);
        for (int i = 0; i < 4; i++) drawDeckView(site, deck, m, 1.6f, true, true);
        save(name + "_landed");
        sf::Vector2f shore(100.f, 128.f);
        if (site.ground->openSea().on && k == 0)
            shore = sf::Vector2f(128.f, 128.f) + site.ground->openSea().way * (site.ground->openSea().from + 14.f);
        for (int i = 0; i < 4; i++) drawDeckView(site, deck, middleOf(shore.x, shore.y), 1.0f, true, true);
        save(name + "_shore");
        for (int i = 0; i < 3; i++) drawDeckView(site, deck, m, 9.0f, true, true);
        save(name + "_whole");
    }
    ImGui::SFML::Shutdown();
    std::cout << "done" << std::endl;
    return 0;
}
