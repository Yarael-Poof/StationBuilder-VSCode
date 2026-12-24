// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// regions and the region grid: a new world has home, with the station on its grid; a region ticks while something of
// the player's is in it; the grid stays put as the station is built on; a test asteroid (rock: solid, no air, not
// walked on, nothing built on it) on the grid clear of the station; bodies beside each other on the grid; a ship parked
// by the autopilot, then leaving; the player walking across onto a body beside; saving and loading it all, and an
// older save (ships, no regions)
#include <iostream>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <cmath>
#include <set>
#include "small_ship.h"
#include "gameManager.h"
#include "tileCatalogue.h"
#include "content.h"
#include "contentWriter.h"
#include "decks.h"
#include "simulation.h"
#include "world.h"
#include "player.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}
static std::string f(double _x, int _d = 2) { char t[48]; snprintf(t, sizeof(t), "%.*f", _d, _x); return t; }
namespace fs = std::filesystem;
static const std::string game = SB_GAME_DIR;
static const std::string cases = SB_WORK_DIR "/region_cases";
static textureManager tm;

// the tiles an asteroid's rock is on (its terrain's columns)
static int rockTiles(vessel& _v)
{
    int n = 0;
    if (_v.ground)
        for (int y = 1; y <= _v.ground->depth(); y++)
            for (int x = 1; x <= _v.ground->width(); x++)
                n += _v.ground->hasGround(x, y);
    return n;
}
static bool besideHas(world& _w, vessel& _of, const vessel& _other, sf::Vector2i* _offset = nullptr)
{
    for (const besideVessel& b : _w.beside(_of))
        if (b.other == &_other)
        {
            if (_offset) *_offset = b.offset;
            return true;
        }
    return false;
}

int main()
{
    fs::current_path(game);
    content::loadArt(tm);

    // ---- rock ----
    {
        const tileTypeInfo* rock = findTileType("rock");
        check(rock && rock->solid && rock->layer == tileLayer::floor && !rock->frame, "rock: a solid floor");
        check(contentWriter::itemText(*rock).find("solid = true") != std::string::npos, "written back: solid = true");
        tileTypeInfo bad;
        auto problems = content::readItemText("[item.x]\nname = \"X\"\nart = \"tiles/crate.png\"\nsolid = true\n", "x", "test", bad);
        int errors = 0;
        for (const auto& m : problems) errors += m.error && m.text.find("solid") != std::string::npos;
        check(errors == 1, "solid on a fixture: an error");
    }

    simulationManager sim;
    world w(tm, sim);
    vessel& home = w.add("regionTest", false);
    decks::derelictStation(home.layout);
    // ---- regions ----
    check(w.regionCount() == 1 && w.regionAt(0).name == "Home" && home.region == 0 && home.onGrid && home.ticking && w.regionAt(0).active,
        "a new world: home, with the station on its grid, ticking");
    const int far = w.addRegion("Far", "test", 3);
    vessel& farRock = w.addAsteroid(far, 5);
    check(farRock.region == far && !farRock.owned && farRock.onGrid && !w.regionAt(far).active && !farRock.ticking,
        "an asteroid alone in another region: that region is frozen");
    w.character.placed = true;
    w.character.vessel = w.numberOf(farRock);
    w.updateActive();
    check(w.regionAt(far).active && farRock.ticking && home.ticking, "the player goes there: it ticks (home still does: the station is the player's)");
    w.character.vessel = 0;
    w.updateActive();
    check(!farRock.ticking, "and freezes again when it leaves");
    check(w.bodiesIn(0).size() == 1 && w.bodiesIn(far).size() == 1, "the bodies in each region");

    // ---- the grid stays put as the station is built on ----
    for (int i = 0; i < 3; i++) sim.step();
    const vec2 corner = w.gridCorner(0);
    const vec2 tileBefore = home.flight.toArea(home.flight.localOfTile({ 20, 20 }));
    const vec2 stationBefore = home.flight.position;
    isometricLevel& low = *home.layout.getIsoLevel(0.f);
    for (int y = 21; y <= 26; y++)
        low.addObjectToTile(sf::Vector2f(19.f, float(y)), "crate", "@iron=1500");
    for (int i = 0; i < 3; i++) sim.step();
    const vec2 tileAfter = home.flight.toArea(home.flight.localOfTile({ 20, 20 }));
    check(std::abs(tileAfter.x - tileBefore.x) < 1e-6 && std::abs(tileAfter.y - tileBefore.y) < 1e-6 &&
        std::abs(w.gridCorner(0).x - corner.x) < 1e-9 && (std::abs(home.flight.position.x - stationBefore.x) > 1e-3 || std::abs(home.flight.position.y - stationBefore.y) > 1e-3),
        "heavy crates on one side: its centre of mass moves (" + f(home.flight.position.x - stationBefore.x, 3) + " m), its grid doesn't");

    // ---- a test asteroid at home ----
    vessel& rock = w.addAsteroid(0, 11);
    check(rock.onGrid && rock.kind == bodyKind::asteroid && rockTiles(rock) > 30 && !w.overlapping(rock, rock.gridOffset, 0, 2, true),
        "an asteroid of " + std::to_string(rockTiles(rock)) + " rock tiles, on the grid at " + std::to_string(rock.gridOffset.x) + "," +
        std::to_string(rock.gridOffset.y) + ", clear of the station's whole deck area");
    {
        // its rock is terrain: a tile of it is no hull and isn't walked on (no EVA); its decks rise through its height
        isometricLevel& r = *rock.layout.getIsoLevel(0.f);
        sf::Vector2i aRock;
        for (int y = 1; y <= rock.ground->depth() && aRock == sf::Vector2i(); y++)
            for (int x = 1; x <= rock.ground->width(); x++)
                if (rock.ground->hasGround(x, y)) { aRock = { x, y }; break; }
        const tile& t = r.levelTiles[size_t(r.coords2TileIndex(aRock.x, aRock.y))];
        check(rock.ground && !t.hasFloor() && !t.hasFrame() && !walking::walkable(r, aRock) &&
            rock.layout.getLayerListSize() == (rock.ground->height() + 1) / 2 && w.takenAt(rock, rock.ground->bottomOf(aRock.x, aRock.y) / 2, aRock),
            "a rock tile: no hull, not walked on; its rock takes its tile on the decks it is in (" + std::to_string(rock.layout.getLayerListSize()) + " decks)");
        for (int i = 0; i < 3; i++) sim.step();
        check(rock.heat.network().nodes().empty() && rock.flight.status().mass > 1e5, "no air in it; it weighs " + f(rock.flight.status().mass / 1000.0, 0) + " t");
    }
    sf::Vector2i seen;
    check(besideHas(w, home, rock, &seen) && seen == rock.gridOffset - home.gridOffset && besideHas(w, rock, home), "the station and the asteroid are beside each other");
    check(!besideHas(w, home, farRock), "(not the one in the other region)");
    check(w.overlapping(rock, home.gridOffset + sf::Vector2i(14, 14), 0) == &home, "put over the station's room, it would overlap it");

    // ---- a ship parks ----
    vessel& ship = w.newShip(smallShip::layout);
    for (int i = 0; i < 10; i++) sim.step();
    std::string why;
    const double pointed = ship.flight.heading;
    const bool ordered = w.parkHere(ship, &why);
    check(ordered && ship.parking, "Park here: the autopilot takes it in (" + why + ")");
    int steps = 0;
    while (!ship.onGrid && steps < 9000) { sim.step(); steps++; }
    check(ship.onGrid && ship.flight.docked && ship.gridTurn == turning::nearest(pointed) && std::abs(ship.flight.heading - ship.gridTurn * turning::eighth) < 1e-9 && !w.overlapping(ship, ship.gridOffset, 0, 0, false, ship.gridTurn),
        "parked in " + f(steps * 0.1, 0) + " s: as it pointed, on the grid at " + std::to_string(ship.gridOffset.x) + "," + std::to_string(ship.gridOffset.y));
    check(besideHas(w, home, ship) && besideHas(w, ship, rock), "beside the station and the asteroid");
    std::string twice;
    check(!w.parkHere(ship, &twice) && !twice.empty(), "Park here again: refused (" + twice + ")");
    const sf::Vector2i parkedAt = ship.gridOffset;

    // ---- saved and loaded ----
    fs::create_directories(cases);
    fs::current_path(cases);
    gameManager files;
    worldFiles::save(w, files);
    const vec2 cornerSaved = w.gridCorner(0);
    const int rocksSaved = rockTiles(rock);
    const sf::Vector2i rockAt = rock.gridOffset;
    const std::string rockName = rock.name;   // (the bodies are made again by loading)
    const bool loaded = worldFiles::load(w, files, tm);
    vessel* rockBack = nullptr;
    vessel* farBack = nullptr;
    vessel* shipBack = nullptr;
    for (int i = 0; i < w.count(); i++)
    {
        if (w.at(i).name == rockName && w.at(i).region == 0) rockBack = &w.at(i);
    }
    for (int i = 0; i < w.count(); i++)
    {
        vessel& v = w.at(i);
        if (v.kind == bodyKind::asteroid && v.region == w.regionNamed("Far")) farBack = &v;
        if (v.kind == bodyKind::ship) shipBack = &v;
    }
    check(loaded && w.regionCount() == 2 && w.regionNamed("Far") == 1 && std::abs(w.gridCorner(0).x - cornerSaved.x) < 1e-6,
        "loaded: both regions, the grid where it was");
    check(rockBack && rockBack->onGrid && rockBack->gridOffset == rockAt && rockTiles(*rockBack) == rocksSaved && !rockBack->owned,
        "the asteroid at home: where it was, all its rock");
    check(farBack && !farBack->ticking, "the one in the other region, frozen");
    check(shipBack && shipBack->onGrid && shipBack->gridOffset == parkedAt && shipBack->flight.docked, "the ship still parked");
    w.leaveGrid(*shipBack);
    check(!shipBack->onGrid && !shipBack->flight.docked && !besideHas(w, w.home(), *shipBack), "Leave the grid: it floats free");

    // an older save: its ships (as [[ship]]), no regions
    {
        std::ifstream in(w.home().layout.getStationName() + ".world");
        std::stringstream text;
        text << in.rdbuf();
        const std::string all = text.str();
        const size_t start = all.find("[[body]]\nname = \"" + shipBack->name + "\"");
        size_t end = all.find("\n[", start + 5);
        std::string block = all.substr(start, end == std::string::npos ? std::string::npos : end - start);
        std::stringstream lines(block);
        std::string line, old = "[[ship]]\n";
        std::getline(lines, line);
        while (std::getline(lines, line))
            if (line.rfind("kind", 0) != 0 && line.rfind("region", 0) != 0 && line.rfind("owned", 0) != 0 && line.rfind("grid_offset", 0) != 0 &&
                line.rfind("deck_offset", 0) != 0)
                old += line + "\n";
        std::ofstream outFile(w.home().layout.getStationName() + ".world");
        outFile << "# an older save\n\n" << old;
    }
    const bool oldLoaded = worldFiles::load(w, files, tm);
    check(oldLoaded && w.regionCount() == 1 && w.count() == 2 && w.at(1).kind == bodyKind::ship && w.at(1).region == 0 && w.at(1).owned &&
        !w.at(1).onGrid && w.home().onGrid, "an older save: home only, its ship in it, the station on the grid");

    // ---- walking across onto a body beside ----
    fs::current_path(game);
    {
        simulationManager sim2;
        world w2(tm, sim2);
        vessel& st = w2.add("walkTest", false);
        st.layout.appendNewIsoLevel(10, 10, 64, "floor");
        vessel& deck = w2.add("Gangway", false);
        deck.kind = bodyKind::derelict;
        deck.owned = false;
        deck.layout.appendNewIsoLevel(6, 6, 64, "floor");
        check(w2.overlapping(deck, { 9, 0 }, 0) == &st && !w2.overlapping(deck, { 10, 0 }, 0), "beside the station (not over it)");
        w2.placeOnGrid(deck, { 10, 0 }, 0);
        sf::Vector2i offset;
        check(besideHas(w2, st, deck, &offset) && offset == sf::Vector2i(10, 0), "on the grid beside it");
        walking::ground under(*st.layout.getIsoLevel(0.f));
        under.beside.push_back({ deck.layout.getIsoLevel(0.f), offset });
        check(walking::walkable(under, { 11, 3 }) && !walking::walkable(*st.layout.getIsoLevel(0.f), { 11, 3 }) && !walking::walkable(under, { 17, 3 }),
            "its floor is walkable from the station's deck (to its far edge)");
        player p;
        p.placed = true;
        p.position = { 9.f, 3.f };
        const sf::Vector2f way(0.70710678f, 0.70710678f);   // the grid's +x
        for (int i = 0; i < 60; i++) p.walk(under, way, 1.f / 60.f);
        const int onto = walking::deckUnder(under, p.position);
        check(p.position.x > 10.5f && onto == 0, "walked across onto it (x " + f(p.position.x) + ")");
        for (int i = 0; i < 300; i++) p.walk(under, way, 1.f / 60.f);
        check(p.position.x < 16.5f && p.position.x > 16.f, "and to its far edge, no further (x " + f(p.position.x) + ")");
    }

    // ---- walking aboard a docked ship: along the jetty, through the collar and the door at it ----
    {
        simulationManager sim3;
        world w3(tm, sim3);
        vessel& st = w3.add("dockWalk", false);
        decks::startingStation(st.layout);
        isometricLevel& d0 = *st.layout.getIsoLevel(0.f);
        check(d0.addObjectToTile(sf::Vector2f(31.f, 24.f), "dockingJetty"), "a jetty on the station");
        vessel& ship = w3.newShip(smallShip::layout);
        for (int i = 0; i < 3; i++) sim3.step();
        const dockPoint dock = w3.docksOf(st)[0];
        check(w3.relink(ship, 0, sf::Vector2i(7, 11), st, dock.level, dock.tile, 0, 0), "the starter ship docked at it");
        check(ship.layout.getIsoLevel(0.f)->levelTiles[size_t(ship.layout.getIsoLevel(0.f)->coords2TileIndex(8, 11))].wallAt(0) &&
            ship.layout.getIsoLevel(0.f)->levelTiles[size_t(ship.layout.getIsoLevel(0.f)->coords2TileIndex(8, 11))].wallAt(0)->type->key == "doorUL",
            "the starter ship has a door at its collar");
        sf::Vector2i offset;
        check(besideHas(w3, st, ship, &offset), "it is beside the station on the grid");
        walking::ground under(d0);
        under.beside.push_back({ ship.layout.getIsoLevel(0.f), offset });
        // from the jetty's first tile (its hull end), along the walkable tiles, without crossing a wall
        sf::Vector2i start;
        for (const sf::Vector2i& t : d0.machineTiles(*dock.object)) if (start == sf::Vector2i() || t.x + t.y < start.x + start.y) start = t;
        std::set<std::pair<int, int>> seen{ { start.x, start.y } };
        std::vector<sf::Vector2i> todo{ start };
        while (!todo.empty())
        {
            const sf::Vector2i t = todo.back();
            todo.pop_back();
            for (int side = 0; side < 4; side++)
            {
                const sf::Vector2i n = t + footprint::step(side);
                if (seen.count({ n.x, n.y }) || !walking::walkable(under, n) || walking::wallBetween(under, t, side))
                    continue;
                seen.insert({ n.x, n.y });
                todo.push_back(n);
            }
        }
        const sf::Vector2i cabin = sf::Vector2i(10, 12) + offset;   // a cabin floor tile, on the station's grid
        check(walking::walkable(under, start) && seen.count({ cabin.x, cabin.y }) == 1,
            "from the jetty's hull end the player can walk into the ship's cabin (" + std::to_string(seen.size()) + " tiles reached)");
    }

    std::cout << (failures == 0 ? "ALL PASSED" : "SOME FAILED") << ", failures=" << failures << std::endl;
    return failures == 0 ? 0 : 1;
}
