// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// decks: areas of any shape on a shared grid, the starting station, saving them, adding decks; things mounted outside
// (beside the hull, on a roof); radiators (T^4), solar arrays, the docking jetty; picking a deck from outside
#include <iostream>
#include <fstream>
#include <filesystem>
#include <cmath>
#include "gameManager.h"
#include "tileCatalogue.h"
#include "content.h"
#include "decks.h"
#include "exteriorView.h"
#include "logistics.h"
#include "electricalNetwork.h"
#include "fluidNetwork.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}
static bool near(double _a, double _b, double _tol) { return std::abs(_a - _b) <= _tol * std::max(1.0, std::abs(_b)); }
static std::string f(double _x, int _d = 1) { char t[48]; snprintf(t, sizeof(t), "%.*f", _d, _x); return t; }
namespace fs = std::filesystem;
static const std::string cases = SB_WORK_DIR "/deck_cases";
static textureManager tm;
const double dt = 0.1;

static bool put(isometricLevel& _l, int _x, int _y, const char* _key, const std::string& _settings = "")
{
    return _l.addObjectToTile(sf::Vector2f(float(_x), float(_y)), _key, _settings);
}
static tileObject* find(isometricLevel& _l, int _x, int _y, const std::string& _key)
{
    for (tileObject* o : _l.levelTiles[_l.coords2TileIndex(_x, _y)].allObjects()) if (o->tileTextureKey == _key) return &o->machine();
    return nullptr;
}
static int count(isometricLevel& _l, const std::string& _layerKeyPrefix)
{
    int n = 0;
    for (tile& t : _l.levelTiles)
        for (tileObject* o : t.allObjects())
            n += o->tileTextureKey.rfind(_layerKeyPrefix, 0) == 0;
    return n;
}

int main()
{
    for (const char* key : { "empty", "floor", "wallUL", "wallUR", "wallLL", "wallLR", "cable", "riser", "light", "pipe", "pump", "tank", "tube", "crate",
        "cargoContainer", "radiatorPanel", "largeRadiator", "solarArray", "dockingJetty" })
        tm.addTexture(key, "no_such_file.png");

    // ---- shapes ----
    const sf::Vector2i mid(24, 24);
    check(decks::shapeTiles(decks::shape::rectangle, sf::Vector2i(6, 4), mid).size() == 24, "a 6 x 4 rectangle: 24 tiles");
    const size_t octagon = decks::shapeTiles(decks::shape::octagon, sf::Vector2i(18, 14), mid).size();
    const size_t cross = decks::shapeTiles(decks::shape::cross, sf::Vector2i(12, 12), mid).size();
    const size_t round = decks::shapeTiles(decks::shape::ellipse, sf::Vector2i(12, 12), mid).size();
    check(octagon < 18 * 14 && octagon > 18 * 14 * 3 / 4 && cross < 144 && cross > 72 && round < 144 && round > 100,
        "an octagon, a cross and a round one are smaller than their box (" + std::to_string(octagon) + ", " + std::to_string(cross) + ", " + std::to_string(round) + ")");

    // ---- the starting station ----
    station st(&tm);
    decks::startingStation(st);
    isometricLevel& lowest = *st.getIsoLevel(0);
    isometricLevel& upper = *st.getIsoLevel(1);
    check(st.getLayerListSize() == 2 && st.getCurrentLevel() == 0 && lowest.getSizeW() == 48 && lowest.areaCount() == 24 * 18 && upper.areaCount() == int(octagon),
        "a new station: two decks on a 48 x 48 grid, the lowest's area 24 x 18, the upper an octagon");
    check(decks::hullCount(lowest) == 96 && count(lowest, "wall") == 40 && decks::isEmpty(upper) && upper.levelBelow() == &lowest && !lowest.levelBelow(),
        "a walled 12 x 8 room on the lowest deck (96 hull tiles, 40 walls); the upper deck empty, linked to the one below");
    // the room: 18..29 x 20..27
    check(!put(lowest, 2, 2, "floor") && put(lowest, 14, 24, "floor") && !upper.inArea(sf::Vector2i(15, 18)) && upper.inArea(mid),
        "nothing can be built outside a deck's area; inside it, it can");
    lowest.removeTopObjectFromTile(sf::Vector2f(14, 24));

    // ---- changing an area: never from under something built ----
    {
        station s(&tm);
        decks::startingStation(s);
        isometricLevel& l = *s.getIsoLevel(0);
        const int kept = decks::setArea(l, decks::shapeTiles(decks::shape::rectangle, sf::Vector2i(4, 4), mid));
        check(kept == 96 - 16 && l.areaCount() == 96, "the area set to a 4 x 4 in the room: the room's 96 built tiles stay in it (" + std::to_string(kept) + " kept)");
        check(decks::removeArea(l, sf::Vector2i(1, 1), sf::Vector2i(48, 48)) == 96 && l.areaCount() == 96, "nor can the rest be taken from under the room");
        decks::addArea(l, sf::Vector2i(30, 20), sf::Vector2i(33, 27));
        check(l.areaCount() == 96 + 32 && l.inArea(sf::Vector2i(33, 27)), "grown by 4 x 8 beside it");
    }

    // ---- saving decks: their areas; a deck taken away doesn't come back ----
    {
        station s(&tm);
        decks::startingStation(s);
        fs::remove_all(cases);
        fs::create_directories(cases);
        const std::string name = cases + "/st";
        gameManager game;
        game.saveStationToDisc(&s, name);
        check(fs::exists(name + "/0.area") && fs::exists(name + "/1.area"), "each deck's area saved beside it");
        station loaded(&tm);
        loaded.appendNewIsoLevel(4, 4, 64);
        check(game.loadStationFromDisc(&loaded, name, &tm) && loaded.getLayerListSize() == 2, "loaded: two decks");
        check(loaded.getIsoLevel(0)->areaText() == s.getIsoLevel(0)->areaText() && loaded.getIsoLevel(1)->areaText() == s.getIsoLevel(1)->areaText() &&
            decks::hullCount(*loaded.getIsoLevel(0)) == 96 && loaded.getIsoLevel(1)->levelBelow() == loaded.getIsoLevel(0), "the same areas, the same room, the decks linked");
        s.deleteIsoLevel(1);
        game.saveStationToDisc(&s, name);
        check(!fs::exists(name + "/1.level") && !fs::exists(name + "/1.area"), "the upper deck taken away and saved: its files are gone");
        station old(&tm);
        old.appendNewIsoLevel(10, 10, 64);
        check(old.getIsoLevel(0)->hasWholeArea() && old.getIsoLevel(0)->inArea(sf::Vector2i(10, 10)), "a deck with no area set (an old save): all of it");
    }

    // ---- adding a deck below: the others move up, still linked; risers still meet ----
    {
        station s(&tm);
        decks::startingStation(s);
        const int at = s.insertNewIsoLevel(0, 48, 48);
        check(at == 0 && s.getLayerListSize() == 3 && decks::hullCount(*s.getIsoLevel(1)) == 96 && s.getIsoLevel(1)->levelBelow() == s.getIsoLevel(0) &&
            s.getIsoLevel(2)->levelBelow() == s.getIsoLevel(1), "a deck added below: the room's deck is now deck 1, each linked to the one below");
        isometricLevel& room = *s.getIsoLevel(1);
        isometricLevel& above = *s.getIsoLevel(2);
        put(above, 24, 24, "floor");
        put(room, 24, 24, "riser"); put(above, 24, 24, "riser");
        electricalNetwork power(s);
        power.update();
        int vertical = 0;
        for (const networkEdge& e : power.network().edges()) vertical += e.vertical;
        check(vertical == 1, "risers on the same tile of two decks still link");
    }

    // ---- outside: on bare tiles, beside the hull or on a roof ----
    {
        station s(&tm);
        decks::startingStation(s);
        isometricLevel& l = *s.getIsoLevel(0);
        isometricLevel& u = *s.getIsoLevel(1);
        check(!put(l, 21, 24, "radiatorPanel"), "a radiator inside the room (on floors): refused");
        check(!put(l, 21, 32, "radiatorPanel"), "out on bare tiles not touching the hull: refused");
        check(put(l, 21, 28, "radiatorPanel"), "on the bare row below the room, beside the hull: placed");
        check(!put(l, 20, 28, "floor") && !put(l, 23, 28, "cable"), "no floor under it; no cable on a bare tile");
        check(put(u, 24, 24, "solarArray"), "a solar array on the upper deck, over the room's roof: placed");
        check(!put(u, 24, 18, "solarArray"), "on the upper deck with nothing under it or beside it: refused");
        const tileTypeInfo* jetty = findTileType("dockingJetty");
        check(jetty && jetty->outside && jetty->storage.isStore() && findTileType("radiatorPanel")->fluid.radiatingArea == 6.0, "the jetty is outside storage; the panel radiates from 6 m2");
    }

    // ---- radiators: e sigma A (T^4 - Ts^4) ----
    {
        const fluidProperties& panel = findTileType("radiatorPanel")->fluid;
        const double at60 = fluid::radiatedWatts(panel, 60.0), at20 = fluid::radiatedWatts(panel, 20.0);
        check(near(at60, 0.9 * 5.670374419e-8 * 6.0 * (std::pow(333.15, 4) - std::pow(3.15, 4)), 1e-9) && near(at60 / at20, 1.668, 0.01),
            "a panel sheds " + f(at20 / 1000.0, 2) + " kW at 20 C and " + f(at60 / 1000.0, 2) + " kW at 60 C (T^4: 1.67 times as much)");
        // a loop: tank, pump and pipes in the room, out through the radiator below it and back
        station s(&tm);
        decks::startingStation(s);
        isometricLevel& l = *s.getIsoLevel(0);
        put(l, 21, 28, "radiatorPanel");                  // 20..22 x 28: in at 20,28 (UR to 20,27), out at 22,28 (UR to 22,27)
        put(l, 20, 27, "pipe"); put(l, 20, 26, "pipe"); put(l, 22, 26, "pipe"); put(l, 22, 27, "pipe");
        put(l, 21, 26, "pump");                           // in on its LR side (22,26), out on its UL side (20,26)
        put(l, 20, 25, "tank");
        fluidNetwork liquid(s, nullptr);
        liquid.update();
        for (int n = 0; n < int(liquid.network().nodes().size()); n++) liquid.setLiquidTemperature(n, 60.0);
        liquid.tick(dt);
        check(liquid.radiators().size() == 1 && liquid.islandState(liquid.network().nodes()[liquid.radiators()[0].node].island) == fluidState::filled,
            "the loop is full, with one radiator on it");
        const double first = liquid.totalRadiated();
        check(first > 3000.0 && first < 3900.0, "hot liquid: it sheds " + f(first / 1000.0, 2) + " kW");
        double flow = 0.0;
        for (const fluidPump& p : liquid.pumps()) flow = p.flow;
        for (int i = 0; i < 600; i++) liquid.tick(dt);
        const int node = liquid.radiators()[0].node;
        const double t = liquid.liquidTemperature(node);
        check(flow > 0.1 && t < 59.95 && t > 58.0 && near(liquid.totalRadiated(), fluid::radiatedWatts(panel, t), 1e-6),
            "pumped round it (" + f(flow, 2) + " L/s) for a minute, the loop and its full 1000 L tank cool to " + f(t, 2) + " C (about 4 MJ/K of liquid), shedding " + f(liquid.totalRadiated() / 1000.0, 2) + " kW");
    }

    // ---- a solar array powers a light; a jetty swaps cargo with the tubes ----
    {
        station s(&tm);
        decks::startingStation(s);
        isometricLevel& l = *s.getIsoLevel(0);
        check(put(l, 16, 22, "solarArray", "r=2"), "a solar array left of the room, turned to face it");   // 16..17 x 22..23, its port at 17,23 LR
        put(l, 18, 23, "cable"); put(l, 18, 23, "light");
        electricalNetwork power(s);
        power.tick(dt);
        double lit = 0.0;
        for (const electricalDevice& d : power.devices()) if (!d.isSource) lit = d.power.real();
        check(lit > 50.0, "a light on the cable across its port is lit: " + f(lit) + " W");

        check(put(l, 31, 24, "dockingJetty"), "a jetty reaching out from the room's right side");   // 30..33 x 24, its port at 30,24 UL
        put(l, 29, 24, "tube");
        put(l, 27, 24, "cargoContainer", "r=2");          // 27..28 x 24: its in port at 28,24 LR
        storage::put(*find(l, 33, 24, "dockingJetty"), *findMaterial("ice"), 100);
        logisticsNetwork items(s);
        for (int i = 0; i < 30; i++) items.tick(dt);
        const double moved = storage::amountOf(*find(l, 28, 24, "cargoContainer"), "ice");
        check(moved > 5.0, "cargo in the jetty goes down the tube to the container: " + f(moved) + " kg in 3 s");
    }

    // ---- outside: the deck under the mouse ----
    {
        isometricLevel& l = *st.getIsoLevel(0);
        const sf::Vector2f roof = l.tileCentreWorld(sf::Vector2f(24.f, 24.f)) - sf::Vector2f(0.f, exteriorView::deckHeight);
        check(exteriorView::deckAt(st, roof) == 0 && exteriorView::deckAt(st, l.tileCentreWorld(sf::Vector2f(3.f, 3.f))) == -1,
            "outside: the room's roof is deck 0; empty space is no deck");
    }

    std::cout << (failures == 0 ? "all passed" : std::to_string(failures) + " failed") << "\n";
    return failures == 0 ? 0 : 1;
}
