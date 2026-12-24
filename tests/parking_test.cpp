// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// ships parking the way they point: each of the eight headings kept in space and landed on a moon, walked out of and back
// into, mined from beside an asteroid, and saved and loaded; and what is drawn behind and in front of a turned ship
#include <cmath>
#include <filesystem>
#include <iostream>
#include "content.h"
#include "decks.h"
#include "exteriorView.h"
#include "gameManager.h"
#include "mining_ship.h"
#include "simulation.h"
#include "small_ship.h"
#include "surroundings.h"
#include "tileCatalogue.h"
#include "turning.h"
#include "world.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << std::endl;
    if (!_ok) failures++;
}
static std::string f(double _x, int _d = 1) { char t[48]; snprintf(t, sizeof(t), "%.*f", _d, _x); return t; }
static double len(vec2 _v) { return std::sqrt(_v.x * _v.x + _v.y * _v.y); }
namespace fs = std::filesystem;
static textureManager tm;

// the way on the screen that goes along a ship's own grid, turned as it is parked
static sf::Vector2f screenWay(vec2 _own, int _turn)
{
    const vec2 g = turning::turnedPlace(_own, _turn);
    return sf::Vector2f(float((g.x - g.y) * 0.70710678), float((g.x + g.y) * 0.70710678));
}
static void put(vessel& _ship, vec2 _at, double _heading)
{
    _ship.flight.position = _at;
    _ship.flight.velocity = vec2(0.0, 0.0);
    _ship.flight.spin = 0.0;
    _ship.flight.heading = _heading;
    _ship.flight.holdHere();
}
static bool parks(world& _w, simulationManager& _sim, vessel& _ship, std::string& _why)
{
    if (!_w.parkHere(_ship, &_why))
        return false;
    for (int i = 0; i < 6000 && !_ship.onGrid; i++) _sim.step();
    return _ship.onGrid;
}

int main()
{
    fs::current_path(SB_GAME_DIR);
    content::loadArt(tm);

    // ---- where a turned ship's tiles are ----
    {
        gridSpot s;
        s.offset = { 5, -3 };
        s.pivot = { 13, 11 };
        bool back = true, whole = true, middle = true;
        for (s.turn = 0; s.turn < 8; s.turn++)
        {
            const vec2 at = s.toGrid(vec2(4.0, 17.0)), own = s.toOwn(at);
            back = back && len(own - vec2(4.0, 17.0)) < 1e-9;
            if (s.turn % 2 == 0)
                whole = whole && std::abs(at.x - std::round(at.x)) + std::abs(at.y - std::round(at.y)) < 1e-9;
            middle = middle && len(s.toGrid(vec2(13.0, 11.0)) - vec2(18.0, 8.0)) < 1e-9;
        }
        s.turn = 2;
        check(back && whole && middle && len(s.toGrid(vec2(14.0, 11.0)) - vec2(18.0, 9.0)) < 1e-9,
            "a place on a turned ship and back; whole tiles stay whole on quarter turns; it turns clockwise about its middle");
    }

    // ---- in space ----
    simulationManager sim;
    world w(tm, sim);
    vessel& home = w.add("parkingTestStation", false);
    decks::startingStation(home.layout);
    w.placeOnGrid(home, { 0, 0 }, 0);
    vessel& ship = w.newShip(smallShip::layout);
    if (ship.onGrid) w.leaveGrid(ship);
    for (int i = 0; i < 10; i++) sim.step();
    std::string why;
    const vec2 out = home.flight.position + vec2(300.0, 40.0);
    for (int k = 0; k < 8; k++)
    {
        const double off = k % 2 ? 0.25 : -0.25;
        put(ship, out, k * turning::eighth + off);
        const bool parked = parks(w, sim, ship, why);
        const double moved = len(ship.flight.position - out);
        for (int i = 0; i < 20; i++) sim.step();
        const bool still = std::abs(std::remainder(ship.flight.heading - k * turning::eighth, 6.283185307)) < 1e-9 && len(ship.flight.velocity) == 0.0;
        check(parked && ship.gridTurn == k && still && moved < 2.5, "in space, pointing " + f(k * 45.0 + off * 57.3, 0) + " degrees: parked at " + std::to_string(k * 45) +
            ", " + f(moved) + " m from where it was " + why);
        w.leaveGrid(ship);
        for (int i = 0; i < 20; i++) sim.step();
        check(std::abs(std::remainder(ship.flight.heading - k * turning::eighth, 6.283185307)) < 0.03, "  and it leaves pointing the same way");
    }
    put(ship, home.flight.position, turning::eighth);
    check(!w.parkHere(ship, &why) && why.find(home.name) != std::string::npos, "over the station, turned: refused (" + why + ")");

    // ---- landed ----
    const regionKindInfo* dusty = findRegionKind("dusty_moon");
    if (!dusty) return 1;
    const int moon = w.addRegionOfKind(*dusty, 4242, vec2(30.0, 0.0));
    w.jumpTo(ship, moon);
    w.bringDown(ship);
    const vessel* site = w.surfaceOf(moon);
    if (!site) return 1;
    const vec2 over = ship.flight.position;
    for (int k = 0; k < 8; k++)
    {
        if (ship.onGrid) w.leaveGrid(ship);
        put(ship, over, k * turning::eighth);
        const bool landed = parks(w, sim, ship, why);
        ship.layout.turnTo(k);   // (as the screen has it)
        const std::string named = std::to_string(k * 45) + " degrees";
        check(landed && ship.gridTurn == k && !w.overlapping(ship, ship.gridOffset, ship.deckOffset, 0, false, k), "landed at " + named + " " + why);
        if (!landed) continue;
        // every tile of the ground any of it is over: flat at its floor
        gridSpot spot;
        w.spotOf(ship, spot);
        const isometricLevel& low = *ship.layout.getIsoLevel(0.f);
        const int floor = (ship.deckOffset - site->deckOffset) * terrainTuning::stepsPerDeck;
        bool flat = true;
        for (const int i : low.builtTiles())
            for (const double dx : { -0.45, 0.0, 0.45 })
                for (const double dy : { -0.45, 0.0, 0.45 })
                {
                    const vec2 at = spot.toGrid(vec2(i % int(low.getSizeW()) + 1 + dx, i / int(low.getSizeW()) + 1 + dy));
                    for (int h : site->ground->cornersOf(int(std::lround(at.x)) - site->gridOffset.x, int(std::lround(at.y)) - site->gridOffset.y))
                        flat = flat && h == floor;
                }
        check(flat, "  all of it on flat ground");

        // out through the door and the collar, onto the ground, and back the same way
        player& you = w.character;
        you.placed = true;
        you.vessel = w.numberOf(ship);
        you.deck = 0;
        you.position = sf::Vector2f(10.f, 11.f);
        auto placeOf = [&]() {
            gridSpot s;
            w.spotOf(w.at(you.vessel), s);
            return s.toGrid(vec2(you.position));
        };
        double leap = 0.0;
        auto walk = [&](vec2 _own, int _steps, int _until) {
            for (int i = 0; i < _steps && you.vessel != _until; i++)
            {
                const vec2 was = placeOf();
                w.walkPlayer(screenWay(_own, k), 0.05f);
                leap = std::max(leap, len(placeOf() - was));
            }
        };
        walk(vec2(-1.0, 0.0), 200, w.numberOf(*site));
        const bool outside = you.vessel == w.numberOf(*site) && std::abs(you.height - floor) < 1e-6;
        const vec2 faced = vec2(you.facing), should = turning::turnedPlace(vec2(-1.0, 0.0), k);
        walk(vec2(-1.0, 0.0), 20, -1);
        const vec2 far = placeOf();
        // (its hull stops it from the ground: along beside the ship, then into its side)
        walk(vec2(1.0, 0.0), 200, w.numberOf(ship));
        const bool inside = you.vessel == w.numberOf(ship) && you.deck == 0;
        walk(vec2(1.0, 0.0), 40, -1);
        check(outside && len(faced - should) < 1e-3 && inside && leap < 0.2 && len(far - placeOf()) > 2.0,
            "  out of its door onto the ground and back in, " + f(leap, 2) + " tiles at most a step");
    }
    {
        // the hull keeps the player out: from the ground along a turned ship's side, straight at it
        player& you = w.character;
        gridSpot spot;
        w.spotOf(ship, spot);
        const isometricLevel& low = *ship.layout.getIsoLevel(0.f);
        int broke = 0, tried = 0;
        for (int y = 6; y <= 18; y++)
        {
            you.vessel = w.numberOf(*site);
            const vec2 at = spot.toGrid(vec2(26.0, y)) - vec2(site->gridOffset.x, site->gridOffset.y);
            you.position = sf::Vector2f(at);
            you.height = double((ship.deckOffset - site->deckOffset) * terrainTuning::stepsPerDeck);
            you.deck = ship.deckOffset - site->deckOffset;
            tried++;
            for (int i = 0; i < 300 && you.vessel != w.numberOf(ship); i++)
                w.walkPlayer(screenWay(vec2(-1.0, 0.0), ship.gridTurn), 0.05f);
            if (you.vessel == w.numberOf(ship) && low.hasFloor(you.tile()))
                broke++;
        }
        check(broke == 0, "its hull keeps the player out from the side with no door (" + std::to_string(tried) + " tries)");
    }

    // ---- saved and loaded, turned ----
    {
        const int turn = ship.gridTurn;
        const sf::Vector2i offset = ship.gridOffset;
        const vec2 at = ship.flight.position;
        const std::string name = ship.name, folder = std::string(SB_WORK_DIR) + "/parking_cases";
        fs::create_directories(folder);
        fs::current_path(folder);
        gameManager files;
        worldFiles::save(w, files);
        const bool loaded = worldFiles::load(w, files, tm);
        fs::current_path(SB_GAME_DIR);
        vessel* again = nullptr;
        for (int i = 0; i < w.count(); i++)
            if (w.at(i).name == name) again = &w.at(i);
        check(loaded && again && again->onGrid && turn != 0 && again->gridTurn == turn && again->gridOffset == offset && len(again->flight.position - at) < 0.1, "saved and loaded: still turned, where it was (" +
            std::to_string(turn) + ", " + (again ? std::to_string(again->gridTurn) + ", " + f(len(again->flight.position - at), 3) + " m" : "gone") + ")");
    }

    // ---- mining from a turned ship ----
    for (const int k : { 1, 2, 5 })
    {
        simulationManager sim2;
        world w2(tm, sim2);
        w2.add("parkingMiningStation", false);
        vessel& miner = w2.newShip(smallShip::layout);
        tileObject *laser = nullptr, *store = nullptr;
        if (!miningShip::fit(miner, laser, store, true)) { check(false, "a mining ship"); continue; }
        laser->setSetting("on", 1.0);
        if (tileObject* bay = miningShip::bayOf(miner)) bay->setSetting("on", 1.0);
        miner.layout.getIsoLevel(0.f)->markChanged();
        const vec2 aim = w2.home().flight.position + vec2(400.0, 0.0);
        vessel& rock = w2.addAsteroid(0, 21, 14, {}, &aim);
        // the clear place turned so nearest the rock, by its laser
        const terrain& g = *rock.ground;
        double nearest = 1e9;
        sf::Vector2i best;
        for (int dy = -26; dy <= 26; dy++)
            for (int dx = -26; dx <= 26; dx++)
            {
                const sf::Vector2i at = rock.gridOffset + sf::Vector2i(dx, dy);
                const vec2 lens = world::spotAt(miner, at, 0, k).toGrid(vec2(15.0, 14.0)) - vec2(rock.gridOffset.x, rock.gridOffset.y);
                double d = 1e9;
                for (int y = 1; y <= g.depth(); y++)
                    for (int x = 1; x <= g.width(); x++)
                        if (g.hasGround(x, y))
                            d = std::min(d, len(vec2(x, y) - lens));
                if (d < nearest && !w2.overlapping(miner, at, 0, 0, false, k))
                {
                    nearest = d;
                    best = at;
                }
            }
        w2.placeOnGrid(miner, best, 0, k);
        double most = 0.0;
        for (int i = 0; i < 9000 && storage::usedKg(*store) < 1000.0; i++)
        {
            sim2.step();
            most = std::max(most, miner.mining.laserOf(*laser)->progress());
        }
        gridSpot spot;
        w2.spotOf(miner, spot);
        const miningLaser& l = *miner.mining.laserOf(*laser);
        const vec2 hit = spot.toGrid(l.targetAt) - vec2(rock.gridOffset.x, rock.gridOffset.y);
        check(most > 0.0 && storage::usedKg(*store) >= 1000.0 && len(hit - vec2(l.target.x, l.target.y)) < 1e-6 && len(l.targetAt - vec2(15.0, 14.0)) <= laser->type->mining.reach + 1e-6,
            "parked at " + std::to_string(k * 45) + " degrees by an asteroid: its laser cuts and its limpet brings it aboard (" + f(storage::usedKg(*store), 0) + " kg; " + miningStatusName(l.status) + ", " + f(nearest) + " tiles)");
    }

    // ---- what is drawn behind it, and in front ----
    {
        simulationManager sim3;
        world w3(tm, sim3);
        station &under = w3.add("parkingGround", false).layout, &over3 = w3.add("parkingDeck", false).layout;
        under.appendNewIsoLevel(60.f, 60.f, 64.f);
        over3.appendNewIsoLevel(20.f, 20.f, 64.f);
        isometricLevel &ground = *under.getIsoLevel(0.f), &deck = *over3.getIsoLevel(0.f);
        decks::addArea(deck, { 1, 1 }, { 20, 20 });
        for (int y = 9; y <= 12; y++)
            for (int x = 3; x <= 18; x++)
                deck.addObjectToTile(sf::Vector2f(float(x), float(y)), "frame");
        check(deck.builtTiles().size() == 64, "a deck 16 tiles long and 4 wide");
        for (const int turn : { 1, 2, 3, 6, 7 })
        {
            deck.turnTo(turn);
            gridSpot spot;
            spot.offset = { 20, 20 };
            spot.turn = turn;
            spot.pivot = { 10, 10 };
            sf::Transform none, moved;
            moved.translate(ground.tileCentreWorld(sf::Vector2f(spot.toGrid(vec2(1.0, 1.0)))) - deck.tileCentreWorld(sf::Vector2f(1.f, 1.f)));
            const paintParts order({ { &ground, { 0, 0 }, &none, 0, 0.f }, { &deck, { 0, 0 }, &moved, 1, 0.f } });
            bool sides = order.list().size() == 3, rows = true, over = true;
            for (int y = 1; y <= 60; y++)
                for (int x = 1; x <= 60; x++)
                {
                    const int slice = order.sliceOf(x, y);
                    // (a tile nearer the screen than one in front of the ship is in front of it too)
                    rows = rows && order.sliceOf(x + 1, y) >= slice && order.sliceOf(x, y + 1) >= slice;
                    // clear of the ship: by the nearest of its tiles in the same column of the screen
                    bool under = false;
                    int by = 0;
                    for (int ty = 9; ty <= 12; ty++)
                        for (int tx = 3; tx <= 18; tx++)
                        {
                            const vec2 d = vec2(x, y) - spot.toGrid(vec2(tx, ty));
                            under = under || len(d) < 1.3;
                            if (std::abs(d.x - d.y) < 0.7)
                                by = d.x + d.y > 0.0 ? 1 : -1;
                        }
                    if (!under && by != 0)
                        over = over && slice == (by > 0 ? 1 : 0);
                }
            check(sides && rows && over, "turned " + std::to_string(turn * 45) + " degrees: the ground behind it is drawn before it, what is in front after");
        }
    }

    std::cout << (failures ? "FAILURES: " + std::to_string(failures) : "ALL PASSED, failures=0") << std::endl;
    return failures ? 1 : 0;
}
