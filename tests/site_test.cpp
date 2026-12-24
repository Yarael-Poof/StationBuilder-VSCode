// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// landing sites (terrain step 5a): the kinds of region with a surface, read from the content files; a site made from its
// kind and seed (the same seed the same; flat ground at a whole deck round its middle; caves; its grounds); a region of
// that kind charted with its sun and made with its site when a ship arrives; a ship landing on the flat ground, and on
// flat ground at another deck; walking out of the ship onto the ground and back in; saving and loading it all
#include <iostream>
#include <filesystem>
#include <chrono>
#include <cmath>
#include "small_ship.h"
#include "gameManager.h"
#include "tileCatalogue.h"
#include "content.h"
#include "decks.h"
#include "simulation.h"
#include "world.h"
#include "terrain.h"
#include "terrainView.h"
#include "player.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << std::endl;
    if (!_ok) failures++;
}
static std::string f(double _x, int _d = 1) { char t[48]; snprintf(t, sizeof(t), "%.*f", _d, _x); return t; }
namespace fs = std::filesystem;
static const std::string game = SB_GAME_DIR;
static const std::string cases = SB_WORK_DIR "/site_cases";
static textureManager tm;

// one step of the player's walk the way main.cpp takes it: on the body it is on, with the bodies beside it (their decks
// at its deck, or their terrain), crossing onto one when it steps onto it
static void walkStep(world& _w, player& _you, sf::Vector2f _screenWay)
{
    vessel& here = _w.at(_you.vessel);
    walking::ground under(*here.layout.getIsoLevel(float(_you.deck)));
    under.land = here.ground.get();
    under.decks = here.layout.getLayerListSize();
    if (!here.ground)
        _you.height = double(_you.deck * terrainTuning::stepsPerDeck);
    under.height = _you.height;
    std::vector<besideVessel> nextTo, nextToLand;
    for (const besideVessel& b : _w.beside(here))
    {
        if (b.other->ground && !here.ground)
        {
            under.besideLand.push_back({ b.other->ground.get(), b.offset, -double(b.deckOffset * terrainTuning::stepsPerDeck) });
            nextToLand.push_back(b);
            continue;
        }
        const int theirDeck = _you.deck - b.deckOffset;
        if (theirDeck < 0 || theirDeck >= b.other->layout.getLayerListSize())
            continue;
        under.beside.push_back({ b.other->layout.getIsoLevel(float(theirDeck)), b.offset });
        nextTo.push_back(b);
    }
    _you.walk(under, _screenWay, 0.05f);
    const int onto = walking::deckUnder(under, _you.position);
    if (onto < 0)
        return;
    const bool ontoLand = onto >= int(nextTo.size());
    const besideVessel& b = ontoLand ? nextToLand[size_t(onto) - nextTo.size()] : nextTo[size_t(onto)];
    _you.position -= sf::Vector2f(b.offset);
    _you.deck -= b.deckOffset;
    _you.height -= double(b.deckOffset * terrainTuning::stepsPerDeck);
    if (ontoLand)
    {
        walking::ground there(*b.other->layout.getIsoLevel(0.f));
        there.land = b.other->ground.get();
        there.decks = b.other->layout.getLayerListSize();
        there.height = _you.height;
        _you.height = walking::heightAt(there, _you.position);
        _you.deck = _you.deckAt(there);
    }
    else
        _you.height = double(_you.deck * terrainTuning::stepsPerDeck);
    _you.vessel = _w.numberOf(*b.other);
}

int main()
{
    fs::current_path(game);
    content::loadArt(tm);

    // ---- the kinds ----
    const regionKindInfo* dusty = findRegionKind("dusty_moon");
    const regionKindInfo* icy = findRegionKind("ice_moon");
    check(dusty && icy && dusty->hasSurface && icy->hasSurface && dusty->surface.size == 256 && dusty->surface.top == "regolith" &&
        icy->surface.top == "frost" && icy->surface.rock == "iceRock" && !dusty->surface.seams.empty() && dusty->sunStrength > 0.0,
        "two kinds of landing site read: their surfaces (size, grounds, seams) and suns");
    if (!dusty || !icy)
        return 1;

    // ---- a site ----
    terrain a, b, c;
    auto t0 = std::chrono::steady_clock::now();
    const terrainMaker::siteMade made = terrainMaker::site(a, 4242, dusty->surface);
    const double makeMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    terrainMaker::site(b, 4242, dusty->surface);
    terrainMaker::site(c, 4243, dusty->surface);
    check(a.sameAs(b) && !a.sameAs(c) && a.width() == 256 && a.depth() == 256, "the same seed: the same site; another: another (256 x 256, made in " + f(makeMs, 0) + " ms)");
    {
        bool flat = true;
        const int mid = 128, r = dusty->surface.flatRadius - 1;
        for (int y = mid - r; y <= mid + r; y++)
            for (int x = mid - r; x <= mid + r; x++)
                if (std::hypot(x - 128.5, y - 128.5) < r - 1)
                    for (int h : a.cornersOf(x, y)) flat = flat && h == made.flatHeight;
        check(flat && made.flatHeight % terrainTuning::stepsPerDeck == 0 && made.flatHeight > 0, "flat ground round its middle, at a whole deck (half step " +
            std::to_string(made.flatHeight) + ")");
        int highest = 0, cliffs = 0, seams = 0, skin = 0, tiles = 0;
        const std::uint8_t top = a.groundNumber("regolith"), seam = a.groundNumber("ironRock");
        for (int y = 1; y <= 256; y++)
            for (int x = 1; x <= 256; x++)
            {
                const std::array<int, 4> k = a.cornersOf(x, y);
                highest = std::max(highest, *std::max_element(k.begin(), k.end()));
                cliffs += *std::max_element(k.begin(), k.end()) - *std::min_element(k.begin(), k.end()) > terrainTuning::maxRise;
                tiles++;
                skin += a.cell(x, y, a.columnTop(x, y) - 1) == top;
                for (int z = 0; z < a.baseOf(x, y) - 1; z++)
                    seams += a.cell(x, y, z) == seam;
            }
        check(highest > made.flatHeight + 6 && cliffs > 50, "hills and mesas: up to half step " + std::to_string(highest) + ", " + std::to_string(cliffs) + " tiles at a cliff");
        check(skin == tiles && seams > 1000, "regolith on every tile; iron rock seams in the rock (" + std::to_string(seams) + " cells)");
        check(made.caves >= 1, std::to_string(made.caves) + " caves into its cliffs");
    }

    // ---- a region of the kind ----
    simulationManager sim;
    world w(tm, sim);
    vessel& home = w.add("siteTest", false);
    decks::derelictStation(home.layout);
    vessel& ship = w.newShip(smallShip::layout);
    for (int i = 0; i < 5; i++) sim.step();
    const int moon = w.addRegionOfKind(*dusty, 4242, vec2(30.0, 0.0));
    check(!w.regionAt(moon).generated && std::abs(w.regionAt(moon).sun.strength - dusty->sunStrength) < 1e-6 && !w.surfaceOf(moon),
        "charted with its kind's sun; nothing made yet");
    w.jumpTo(ship, moon);
    w.bringDown(ship);
    const vessel* siteBody = w.surfaceOf(moon);
    check(siteBody && siteBody->kind == bodyKind::surface && siteBody->ground && siteBody->onGrid && !siteBody->owned &&
        const_cast<vessel*>(siteBody)->layout.getLayerListSize() == (siteBody->ground->height() + 1) / 2, "made as the ship arrived: its surface, on the grid, decks up through it");
    if (!siteBody)
        return 1;
    vessel& site = *const_cast<vessel*>(siteBody);
    const int flatHalf = site.ground->corner(128, 128);
    check(site.deckOffset == -flatHalf / terrainTuning::stepsPerDeck, "its flat ground at the grid's deck 0 (its deck offset " + std::to_string(site.deckOffset) + ")");

    // ---- what lies on its ground, cleared by what is built there ----
    {
        terrain& ground = *site.ground;
        const isometricLevel& lev = *site.layout.getIsoLevel(0.f);
        terrainMesh mesh;
        mesh.update(ground, lev, 0, true);
        // a tile with a stone on it: one that draws less once it is cleared, on flat ground at a whole deck
        terrain bare = ground;
        for (int y = 1; y <= 256; y++)
            for (int x = 1; x <= 256; x++)
                bare.clearDetail(x, y);
        terrainMesh bareMesh;
        bareMesh.update(bare, lev, 0, true);
        int stones = 0, inMiddle = 0;
        sf::Vector2i stone(0, 0);
        for (int y = 1; y <= 256; y++)
            for (int x = 1; x <= 256; x++)
            {
                if (mesh.vertices(y, x, x) == bareMesh.vertices(y, x, x))
                    continue;
                stones++;
                inMiddle += std::hypot(x - 128.0, y - 128.0) < 12.0;
                const std::array<int, 4> c = ground.cornersOf(x, y);
                if (stone.x == 0 && c[0] == c[1] && c[1] == c[2] && c[2] == c[3] && c[0] % terrainTuning::stepsPerDeck == 0)
                    stone = { x, y };
            }
        check(stones > 1000 && inMiddle == 0 && stone.x > 0, std::to_string(stones) + " tiles with stones or a small crater, none in the flat middle where ships land");
        const size_t clearedBefore = ground.clearedTiles().size();
        isometricLevel& on = *site.layout.getIsoLevel(float(ground.corner(stone.x, stone.y) / terrainTuning::stepsPerDeck));
        check(on.addObjectToTile(sf::Vector2f(float(stone.x), float(stone.y)), "floor", ""), "a floor built on one");
        w.clearGrounds(moon);
        mesh.update(ground, lev, 0, true);
        check(ground.detailCleared(stone.x, stone.y) && ground.clearedTiles().size() == clearedBefore + 1 &&
            mesh.vertices(stone.y, stone.x, stone.x) == bareMesh.vertices(stone.y, stone.x, stone.x), "its stone goes, and only its");
        on.removeTopObjectFromTile(sf::Vector2f(float(stone.x), float(stone.y)));
        w.clearGrounds(moon);
        check(ground.detailCleared(stone.x, stone.y), "and stays gone when the floor is taken up");
    }

    // ---- its day ----
    {
        lighting::sunlight sun = w.regionAt(moon).sun;
        const double now = w.gameSeconds();
        const double t = sun.timeOfDay(now);
        check(sun.moves() && std::abs(sun.dayMinutes - dusty->dayMinutes) < 1e-6 && t >= 0.3 && t <= 0.7,
            "its sun has a day (" + f(sun.dayMinutes, 0) + " game minutes), between morning and afternoon when first seen (" + sun.clockText(now) + ")");
        sun.setTimeOfDay(0.5, now);
        const lighting::sunlight noon = sun.at(now);
        check(std::abs(noon.elevation - sun.elevation) < 1e-3f && std::abs(noon.azimuth - sun.azimuth) < 1e-3f && std::abs(noon.strength - sun.strength) < 1e-3f &&
            sun.clockText(now) == "12:00 day", "noon: at its height, its noon way, full strength (" + sun.clockText(now) + ")");
        sun.setTimeOfDay(0.0, now);
        check(sun.at(now).strength == 0.f && sun.clockText(now).find("night") != std::string::npos, "midnight: no sun (" + sun.clockText(now) + ")");
        sun.setTimeOfDay(0.26, now);
        const lighting::sunlight dawn = sun.at(now);
        check(dawn.strength > 0.f && dawn.strength < sun.strength && std::abs(dawn.azimuth - (sun.azimuth - 86.4f)) < 0.5f && dawn.colour.z < sun.colour.z - 0.1f,
            "just after sunrise: low, weak and warm, a quarter turn before its noon way (" + sun.clockText(now) + ")");
        sun.setTimeOfDay(0.74, now);
        check(sun.at(now).azimuth > sun.azimuth + 80.f && sun.clockText(now).find("dusk") != std::string::npos, "just before sunset: on the other side (" + sun.clockText(now) + ")");
        // it moves with game time: a quarter of a day on, a quarter turn on
        sun.setTimeOfDay(0.5, now);
        check(std::abs(sun.timeOfDay(now + sun.dayMinutes * 60.0 * 0.25) - 0.75) < 1e-9, "a quarter of a day of game time later, a quarter of its day on");
    }

    // ---- landing ----
    const vec2 over = w.gridCorner(moon) + vec2(site.gridOffset.x + 128.0, site.gridOffset.y + 128.0) * shipTuning::tileMetres;
    ship.flight.position = over;
    ship.flight.velocity = vec2(0.0, 0.0);
    ship.flight.heading = 0.0;
    ship.flight.holdHere();
    for (int i = 0; i < 3; i++) sim.step();
    std::string why;
    check(w.parkHere(ship, &why) && ship.parking && ship.parkDeck == 0, "Land here over the flat ground: down at deck 0 (" + why + ")");
    int steps = 0;
    while (!ship.onGrid && steps < 6000) { sim.step(); steps++; }
    check(ship.onGrid && ship.deckOffset == 0 && !w.overlapping(ship, ship.gridOffset, ship.deckOffset, 0), "landed after " + f(steps * 0.1, 0) +
        " s at " + std::to_string(ship.gridOffset.x) + "," + std::to_string(ship.gridOffset.y));
    // flat ground somewhere else, at another deck: a mesa's top, or a terrace
    {
        sf::Vector2i at;
        int deck = 0;
        bool otherDeck = false;
        for (int ring = 20; ring <= 120 && !otherDeck; ring += 20)
        {
            const sf::Vector2i near = site.gridOffset + sf::Vector2i(128, 128) + sf::Vector2i(ring, -ring);
            if (w.landingPlace(ship, near, at, deck, 40) && deck != 0)
                otherDeck = true;
        }
        check(otherDeck, "flat ground at another deck found too (deck " + std::to_string(deck) + " at " + std::to_string(at.x) + "," + std::to_string(at.y) + ")");
        // under every foot of the ship there: flat at that deck's floor
        bool level = otherDeck;
        const isometricLevel& low = *ship.layout.getIsoLevel(0.f);
        for (int y = 1; y <= int(low.getSizeH()) && level; y++)
            for (int x = 1; x <= int(low.getSizeW()) && level; x++)
                if (low.levelTiles[size_t(low.coords2TileIndex(x, y))].hasAnything())
                {
                    const sf::Vector2i t = sf::Vector2i(x, y) + at - site.gridOffset;
                    for (int h : site.ground->cornersOf(t.x, t.y))
                        level = level && h == (deck - site.deckOffset) * terrainTuning::stepsPerDeck;
                }
        check(level, "every tile under the ship there flat at that deck's floor");
    }

    // a tick with the site in play (its decks are big: the simulations shouldn't be)
    {
        sim.step();
        auto t = std::chrono::steady_clock::now();
        for (int i = 0; i < 10; i++) sim.step();
        const double tickMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count() / 10.0;
        check(tickMs < 30.0, "a tick with the site in play: " + f(tickMs, 1) + " ms");
    }
    // ---- out of the ship onto the ground, and back ----
    player& you = w.character;
    you.placed = true;
    you.vessel = w.numberOf(ship);
    you.deck = 0;
    you.position = sf::Vector2f(10.f, 11.f);   // in its cabin, by the door to its collar
    you.height = 0.0;
    const sf::Vector2f towardsNose(-2.f, -1.f);   // (the grid's -x on the screen: up and left)
    for (int i = 0; i < 200 && you.vessel == w.numberOf(ship); i++)
        walkStep(w, you, towardsNose);
    check(you.vessel == w.numberOf(site) && std::abs(you.height - flatHalf) < 1e-6 && you.deck == flatHalf / terrainTuning::stepsPerDeck,
        "walked out through the door and the collar onto the ground: on the surface at its flat ground (half step " + f(you.height, 1) + ", deck " +
        std::to_string(you.deck) + ")");
    for (int i = 0; i < 20; i++)
        walkStep(w, you, towardsNose);
    const bool stillOnSite = you.vessel == w.numberOf(site);
    for (int i = 0; i < 300 && you.vessel == w.numberOf(site); i++)
        walkStep(w, you, -towardsNose);
    check(stillOnSite && you.vessel == w.numberOf(ship) && you.deck == 0, "a few steps on the ground, then back into the ship");

    // ---- saved and loaded ----
    fs::create_directories(cases);
    fs::current_path(cases);
    {
        gameManager files;
        const std::string siteName = site.name, shipName = ship.name;
        const sf::Vector2i shipAt = ship.gridOffset;
        terrain saved = *site.ground;
        const double todSaved = w.regionAt(moon).sun.timeOfDay(w.gameSeconds());
        t0 = std::chrono::steady_clock::now();
        worldFiles::save(w, files);
        const double saveMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        t0 = std::chrono::steady_clock::now();
        const bool loaded = worldFiles::load(w, files, tm);
        const double loadMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        vessel* siteBack = nullptr;
        vessel* shipBack = nullptr;
        for (int i = 0; i < w.count(); i++)
        {
            if (w.at(i).name == siteName) siteBack = &w.at(i);
            if (w.at(i).name == shipName) shipBack = &w.at(i);
        }
        check(loaded && siteBack && siteBack->ground && siteBack->ground->sameAs(saved) && siteBack->kind == bodyKind::surface,
            "saved (" + f(saveMs, 0) + " ms) and loaded (" + f(loadMs, 0) + " ms): the site's terrain as it was");
        check(shipBack && shipBack->onGrid && shipBack->gridOffset == shipAt && shipBack->deckOffset == 0, "the ship still landed where it was");
        check(w.regionAt(w.regionNamed(w.regionAt(moon).name)).sun.on(), "the region's sun kept");
        const lighting::sunlight& back = w.regionAt(w.regionNamed(w.regionAt(moon).name)).sun;
        check(back.moves() && std::abs(back.timeOfDay(w.gameSeconds()) - todSaved) < 1e-6, "its day kept: the same time of day (" + back.clockText(w.gameSeconds()) + ")");
    }
    fs::current_path(game);

    std::cout << (failures == 0 ? "ALL PASSED" : "SOME FAILED") << ", failures=" << failures << std::endl;
    return failures == 0 ? 0 : 1;
}
