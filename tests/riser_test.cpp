// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
#include <iostream>
#include <cstdio>
#include "gameManager.h"
#include "tileCatalogue.h"
#include "electricalNetwork.h"
#include "powerView.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}
static bool close(complexd _a, complexd _b, double _rel = 1e-9) { return std::abs(_a - _b) <= _rel * std::max(1.0, std::abs(_b)); }
static std::string f(double _x, int _d = 3) { char t[48]; snprintf(t, sizeof(t), "%.*f", _d, _x); return t; }
static textureManager tm;

const double w50 = 2 * 3.141592653589793 * 50;
const complexd Zs(0.1, w50 * 0.6e-3), Zr(0.01, w50 * 0.5e-6);
const double Rheater = 26.45;

// a station of _levels levels, each _w x _h with floors everywhere
static void build(station& _st, int _levels, int _w = 6, int _h = 6)
{
    for (int i = 0; i < _levels; i++) _st.appendNewIsoLevel(float(_w), float(_h), 64, "floor");
}
static void put(station& _st, int _level, int _x, int _y, const char* _key)
{
    _st.getIsoLevel(float(_level))->addObjectToTile(sf::Vector2f(float(_x), float(_y)), _key);
}
static int verticalEdges(const tileNetwork& _n)
{
    int count = 0; for (const networkEdge& e : _n.edges()) count += e.vertical; return count;
}
static double heaterWatts(const electricalNetwork& _p)
{
    double w = 0; for (const electricalDevice& d : _p.devices()) if (!d.isSource) w += d.power.real(); return w;
}

int main()
{
    for (const char* key : { "empty", "floor", "wallUL", "wallUR", "wallLL", "wallLR", "light", "cable", "riser", "generator", "generator60", "heater" })
        tm.addTexture(key, "no_such_file.png");

    // ---- the catalogue ----
    const tileTypeInfo* riser = findTileType("riser");
    check(riser && riser->electrical.conductor && riser->electrical.vertical && riser->electrical.ratedCurrent == 32 && riser->category == "Risers",
        "riser: a vertical conductor, 32 A, in the Risers tab");
    check(!findTileType("cable")->electrical.vertical, "a plain cable is not vertical");

    // ---- the network ----
    {
        station st(&tm); build(st, 2);
        put(st, 0, 2, 2, "riser"); put(st, 1, 2, 2, "riser");
        tileNetwork net(electricalMedium); net.update(st);
        check(net.nodes().size() == 2 && net.edges().size() == 1 && verticalEdges(net) == 1 && net.islands().size() == 1,
            "risers on the same tile of levels 0 and 1: one vertical link, one network");
        const networkEdge& e = net.edges()[0];
        const networkNode& lower = net.nodes()[e.a];
        const networkNode& upper = net.nodes()[e.b];
        check(lower.level == 0 && upper.level == 1 && lower.edgeUp == 0 && upper.edgeDown == 0 && lower.edgeDown == -1 && upper.edgeUp == -1,
            "the edge goes from level 0 (a) to level 1 (b); each end knows it");
        check(net.levelCount() == 2, "levelCount 2");
    }
    {
        station st(&tm); build(st, 2);
        put(st, 0, 2, 2, "riser"); put(st, 1, 2, 2, "cable");    // a plain cable above
        put(st, 0, 4, 4, "riser"); put(st, 1, 5, 4, "riser");    // risers on different tiles
        tileNetwork net(electricalMedium); net.update(st);
        check(verticalEdges(net) == 0 && net.islands().size() == 4, "a riser under a plain cable, or under a riser on another tile: no link");
    }
    {
        station st(&tm); build(st, 3);
        for (int lv = 0; lv < 3; lv++) put(st, lv, 3, 3, "riser");
        put(st, 0, 2, 3, "cable");                               // joins the riser horizontally too
        put(st, 2, 3, 4, "cable");
        tileNetwork net(electricalMedium); net.update(st);
        const networkNode& middle = net.nodes()[net.nodeAt(1, sf::Vector2i(3, 3))];
        check(verticalEdges(net) == 2 && net.islands().size() == 1 && middle.edgeUp >= 0 && middle.edgeDown >= 0,
            "three levels of risers plus a cable on the top and bottom: 2 vertical links, 1 network; the middle one links both ways");
        check(net.edges().size() == 4, "4 edges: 2 vertical + the 2 cables joining their risers sideways");
        st.getIsoLevel(1)->removeTopObjectFromTile(sf::Vector2f(3, 3));
        check(net.update(st) && net.islands().size() == 2 && verticalEdges(net) == 0, "middle riser removed: top and bottom are separate networks");
    }
    {
        station st(&tm);
        st.appendNewIsoLevel(8, 8, 64, "floor");
        st.appendNewIsoLevel(3, 3, 64, "floor");                 // a smaller level above
        put(st, 0, 5, 5, "riser"); put(st, 0, 2, 2, "riser"); put(st, 1, 2, 2, "riser");
        tileNetwork net(electricalMedium); net.update(st);
        check(verticalEdges(net) == 1, "levels of different sizes: (5,5) has no tile above (no crash, no link), (2,2) links");
    }
    {   // deleting a level brings the ones either side together
        station st(&tm); build(st, 3);
        put(st, 0, 2, 2, "riser"); put(st, 2, 2, 2, "riser");
        tileNetwork net(electricalMedium); net.update(st);
        check(verticalEdges(net) == 0, "risers on levels 0 and 2 with nothing on level 1: no link");
        st.deleteIsoLevel(1);
        check(net.update(st) && verticalEdges(net) == 1, "level 1 deleted: they are now adjacent and link");
    }
    {   // save and load
        gameManager gm;
        station st(&tm); build(st, 2);
        put(st, 0, 3, 3, "riser"); put(st, 1, 3, 3, "riser");
        gm.saveStationToDisc(&st, "testRiserStation");
        station loaded(&tm);
        check(gm.loadStationFromDisc(&loaded, "testRiserStation", &tm), "reload");
        tileNetwork net(electricalMedium); net.update(loaded);
        check(verticalEdges(net) == 1, "after loading: still linked");
    }

    // ---- electrical ----
    {   // generator below, heater above, through one pair of risers
        station st(&tm); build(st, 2);
        put(st, 0, 2, 2, "riser"); put(st, 0, 2, 2, "generator");
        put(st, 1, 2, 2, "riser"); put(st, 1, 2, 2, "heater");
        electricalNetwork p(st); p.tick(0.1);
        const complexd I = 230.0 / (Zs + Zr + Rheater);
        const int top = p.network().nodeAt(1, sf::Vector2i(2, 2));
        check(close(p.nodeVoltage(top), I * Rheater), "heater upstairs: V = E Zl / (Zs + Zr + Zl), the riser pair in series = one riser's impedance (" + f(std::abs(I * Rheater)) + " V)");
        check(close(p.edgeCurrent(0), I), "the vertical link carries " + f(std::abs(I)) + " A");
        const acSolution& s = p.islandSolution(0);
        check(std::abs(s.generatedWatts - s.consumedWatts - s.lossWatts) < 1e-9 * s.generatedWatts && std::abs(s.lossWatts - std::norm(I) * 0.01) < 1e-9,
            "balanced, and the loss is |I|^2 x the riser's 0.01 ohm");

        // one cable (or riser) per tile: no cable on a riser's tile, no second riser
        check(!st.getIsoLevel(0)->addObjectToTile(sf::Vector2f(2, 2), "cable") && !st.getIsoLevel(1)->addObjectToTile(sf::Vector2f(2, 2), "riser"),
            "a cable or a second riser on a riser's tile is refused: one per tile");
        const int vertical = p.network().nodes()[p.network().nodeAt(0, sf::Vector2i(2, 2))].edgeUp;
        check(powerView::linkRating(p, vertical) == 32.0, "the vertical link is rated by its risers: 32 A");

        // clear the 2 fixtures upstairs (the riser and the heater; the floor stays), then put back a heater on a plain cable
        isometricLevel* up = st.getIsoLevel(1);
        for (int i = 0; i < 2; i++) up->removeTopObjectFromTile(sf::Vector2f(2, 2));
        check(up->levelTiles[up->coords2TileIndex(2, 2)].allObjects().size() == 2, "upstairs tile cleared down to its floor");
        put(st, 1, 2, 2, "cable"); put(st, 1, 2, 2, "heater");
        check(up->levelTiles[up->coords2TileIndex(2, 2)].allObjects().size() == 4, "cable and heater placed upstairs");
        p.tick(0.1);
        check(heaterWatts(p) == 0.0, "heater on a plain cable above the riser: not linked, no power");
    }
    {   // a run across two levels: cable on level 0 to a riser, riser up, cable on level 1 to a heater
        station st(&tm); build(st, 2, 8, 4);
        for (int x = 1; x <= 3; x++) put(st, 0, x, 1, "cable");
        put(st, 0, 1, 1, "generator");
        put(st, 0, 4, 1, "riser");   // a riser is a cable too: it joins the run on its own
        put(st, 1, 4, 1, "riser");
        for (int x = 5; x <= 7; x++) put(st, 1, x, 1, "cable");
        put(st, 1, 7, 1, "heater");
        electricalNetwork p(st); p.tick(0.1);
        // level 0: generator tile (1,1) - cables (2),(3) - the riser at (4)
        const complexd horizontal0 = 3.0 * Zr;                     // 1-2, 2-3, 3-4 (the riser counts as a cable sideways)
        const complexd verticalZ = Zr;                             // the risers only
        const complexd Z4up = Zr;                                  // tile (4,1) on level 1: just the riser
        const complexd horizontal1 = 0.5 * (Z4up + Zr) + 2.0 * Zr; // 4-5, 5-6, 6-7
        const complexd I = 230.0 / (Zs + horizontal0 + verticalZ + horizontal1 + Rheater);
        check(close(p.nodeVoltage(p.network().nodeAt(1, sf::Vector2i(7, 1))), I * Rheater), "level-spanning run: heater voltage matches the chain formula (" + f(std::abs(I * Rheater)) + " V)");
        check(p.islandSolution(0).state == islandState::live && heaterWatts(p) > 1900, "the heater upstairs gets " + f(heaterWatts(p), 0) + " W from the generator downstairs");
    }

    std::cout << (failures ? "FAILURES: " : "ALL PASSED, failures=") << failures << "\n";
    return failures;
}
