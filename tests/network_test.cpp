// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
#include <iostream>
#include <set>
#include "gameManager.h"
#include "tileCatalogue.h"
#include "tileNetwork.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}

static std::string counts(const tileNetwork& _n)
{
    return std::to_string(_n.nodes().size()) + " nodes, " + std::to_string(_n.edges().size()) + " links, " +
        std::to_string(_n.islands().size()) + " networks";
}

// island index of the node on a tile, -1 if none
static int islandAt(const tileNetwork& _n, int _level, int _x, int _y)
{
    const int node = _n.nodeAt(_level, sf::Vector2i(_x, _y));
    return node < 0 ? -1 : _n.nodes()[node].island;
}

static textureManager tm;

// a fresh station: one 6x6 level of floors (plus a second when _twoLevels)
static void freshStation(station& _st, bool _twoLevels = false)
{
    _st.appendNewIsoLevel(6, 6, 64, "floor");
    if (_twoLevels) _st.appendNewIsoLevel(6, 6, 64, "floor");
}

int main()
{
    for (const char* key : { "empty", "floor", "wallUL", "wallUR", "wallLL", "wallLR", "light", "cable", "generator", "heater" })
        tm.addTexture(key, "no_such_file.png");

    {   // empty station
        station st(&tm); freshStation(st);
        tileNetwork net(electricalMedium);
        check(net.update(st), "first update builds");
        check(net.nodes().empty() && net.edges().empty() && net.islands().empty(), "floors only: nothing electrical (" + counts(net) + ")");
        check(!net.update(st), "no change -> no rebuild");
    }
    {   // straight run along x
        station st(&tm); freshStation(st);
        isometricLevel* l = st.getIsoLevel(0);
        for (int x = 1; x <= 5; x++) l->addObjectToTile(sf::Vector2f(float(x), 2.f), "cable");
        tileNetwork net(electricalMedium); net.update(st);
        check(net.nodes().size() == 5 && net.edges().size() == 4 && net.islands().size() == 1, "straight run of 5: 5 nodes, 4 links, 1 network (" + counts(net) + ")");
        check(net.islands()[0].nodes.size() == 5 && net.islands()[0].edges.size() == 4, "the network holds all 5 nodes and 4 links");
        bool ordered = true;
        for (const networkEdge& e : net.edges()) ordered = ordered && e.a < e.b;
        check(ordered, "every link has a < b");
        const networkNode& n = net.nodes()[net.nodeAt(0, sf::Vector2i(3, 2))];
        check(n.tile == sf::Vector2i(3, 2) && n.level == 0 && n.tileIndex == 2 + 6 * 1, "node knows its tile (3,2), level 0, index 8");
        check(n.conductors == 1 && n.objects.size() == 1 && n.objects[0]->key == "cable", "node holds the cable");
        check(net.nodeAt(0, sf::Vector2i(6, 2)) == -1 && net.nodeAt(0, sf::Vector2i(0, 2)) == -1 && net.nodeAt(0, sf::Vector2i(7, 2)) == -1 && net.nodeAt(5, sf::Vector2i(1, 1)) == -1,
            "no node off the run, outside the level, or on a missing level");
    }
    {   // L bend: along x then along y
        station st(&tm); freshStation(st);
        isometricLevel* l = st.getIsoLevel(0);
        for (int x = 1; x <= 4; x++) l->addObjectToTile(sf::Vector2f(float(x), 1.f), "cable");
        for (int y = 2; y <= 4; y++) l->addObjectToTile(sf::Vector2f(4.f, float(y)), "cable");
        tileNetwork net(electricalMedium); net.update(st);
        check(net.nodes().size() == 7 && net.edges().size() == 6 && net.islands().size() == 1, "L bend: 7 nodes, 6 links, 1 network (" + counts(net) + ")");
    }
    {   // gap splits; diagonals don't touch
        station st(&tm); freshStation(st);
        isometricLevel* l = st.getIsoLevel(0);
        for (int x : { 1, 2, 4, 5 }) l->addObjectToTile(sf::Vector2f(float(x), 1.f), "cable");
        l->addObjectToTile(sf::Vector2f(1.f, 4.f), "cable");
        l->addObjectToTile(sf::Vector2f(2.f, 5.f), "cable");
        tileNetwork net(electricalMedium); net.update(st);
        check(net.islands().size() == 4, "gap at x=3 makes 2 networks, diagonal pair makes 2 more: 4 (" + counts(net) + ")");
        check(islandAt(net, 0, 1, 1) == islandAt(net, 0, 2, 1) && islandAt(net, 0, 4, 1) == islandAt(net, 0, 5, 1) && islandAt(net, 0, 2, 1) != islandAt(net, 0, 4, 1),
            "x=1,2 together, x=4,5 together, apart from each other");
        check(islandAt(net, 0, 1, 4) != islandAt(net, 0, 2, 5), "diagonal neighbours are not linked");
    }
    {   // the row edge must not wrap to the next row
        station st(&tm); freshStation(st);
        isometricLevel* l = st.getIsoLevel(0);
        l->addObjectToTile(sf::Vector2f(6.f, 1.f), "cable");   // last tile of row 1 (index 5)
        l->addObjectToTile(sf::Vector2f(1.f, 2.f), "cable");   // first tile of row 2 (index 6)
        l->addObjectToTile(sf::Vector2f(1.f, 6.f), "cable");   // bottom row, below it is outside the level
        tileNetwork net(electricalMedium); net.update(st);
        check(net.edges().empty() && net.islands().size() == 3, "tile indices 5 and 6 are next to each other in memory but not on the map: no link (" + counts(net) + ")");
    }
    {   // devices: on a cable they join, without one they stand alone
        station st(&tm); freshStation(st);
        isometricLevel* l = st.getIsoLevel(0);
        for (int x = 1; x <= 3; x++) l->addObjectToTile(sf::Vector2f(float(x), 1.f), "cable");
        l->addObjectToTile(sf::Vector2f(1.f, 1.f), "generator");
        l->addObjectToTile(sf::Vector2f(3.f, 1.f), "light");
        l->addObjectToTile(sf::Vector2f(4.f, 1.f), "heater");    // next to the run, but no cable under it
        tileNetwork net(electricalMedium); net.update(st);
        check(net.nodes().size() == 4 && net.edges().size() == 2 && net.islands().size() == 2, "3 cables + generator + light, heater beside: 4 nodes, 2 links, 2 networks (" + counts(net) + ")");
        const networkNode& gen = net.nodes()[net.nodeAt(0, sf::Vector2i(1, 1))];
        check(gen.objects.size() == 2 && gen.conductors == 1, "generator tile: cable + generator, 1 conductor");
        check(islandAt(net, 0, 1, 1) == islandAt(net, 0, 3, 1), "generator and light are on the same network");
        const networkNode& heater = net.nodes()[net.nodeAt(0, sf::Vector2i(4, 1))];
        check(heater.conductors == 0 && net.islands()[heater.island].nodes.size() == 1, "heater with no cable: its own one-node network, unconnected");
        check(islandAt(net, 0, 4, 1) != islandAt(net, 0, 3, 1), "a device doesn't link to the cable next to it");
    }
    {   // parallel cables on one tile
        station st(&tm); freshStation(st);
        isometricLevel* l = st.getIsoLevel(0);
        l->addObjectToTile(sf::Vector2f(2.f, 2.f), "cable");
        l->addObjectToTile(sf::Vector2f(2.f, 2.f), "cable");
        l->addObjectToTile(sf::Vector2f(3.f, 2.f), "cable");
        tileNetwork net(electricalMedium); net.update(st);
        check(net.nodes().size() == 2 && net.edges().size() == 1, "a second cable on a tile is refused, the first still links (" + counts(net) + ")");
        check(net.nodes()[net.nodeAt(0, sf::Vector2i(2, 2))].conductors == 1, "...one cable per tile");
    }
    {   // deleting splits, placing joins, and only real changes rebuild
        station st(&tm); freshStation(st);
        isometricLevel* l = st.getIsoLevel(0);
        for (int x = 1; x <= 5; x++) l->addObjectToTile(sf::Vector2f(float(x), 3.f), "cable");
        tileNetwork net(electricalMedium); net.update(st);
        check(net.islands().size() == 1, "run of 5 is one network");
        l->removeTopObjectFromTile(sf::Vector2f(3.f, 3.f));
        check(net.update(st), "removing a cable triggers a rebuild");
        check(net.islands().size() == 2 && net.nodes().size() == 4 && net.edges().size() == 2, "...and splits it into 2 networks (" + counts(net) + ")");
        check(!l->addObjectToTile(sf::Vector2f(3.f, 3.f), "floor"), "refused placement");
        check(!net.update(st), "a refused placement doesn't rebuild");
        l->addObjectToTile(sf::Vector2f(3.f, 3.f), "cable");
        check(net.update(st) && net.islands().size() == 1, "putting the cable back joins them again");
        l->addObjectToTile(sf::Vector2f(3.f, 3.f), "light");
        check(net.update(st) && net.islands().size() == 1 && net.edges().size() == 4, "adding a light on the run rebuilds, still 1 network");
        const std::uint64_t before = net.builtRevision();
        l->addObjectToTile(sf::Vector2f(1.f, 1.f), "wallUL");
        l->addObjectToTile(sf::Vector2f(2.f, 3.f), "wallLR");    // a wall on a cabled tile
        check(!net.update(st), "walls (even on a cabled tile) change the station but not the network: update says unchanged");
        check(net.builtRevision() != before && net.islands().size() == 1 && net.edges().size() == 4, "...but it did catch up with the station's revision, same network");
        l->removeTopObjectFromTile(sf::Vector2f(2.f, 3.f));       // fixtures go before walls, so this takes the cable
        check(net.update(st) && net.edges().size() == 2 && net.islands().size() == 2, "bulldozing (2,3) removes its cable, not the wall: changed, run split in 2");
    }
    {   // levels are separate
        station st(&tm); freshStation(st, true);
        for (int lvl = 0; lvl < 2; lvl++)
            for (int x = 1; x <= 3; x++) st.getIsoLevel(float(lvl))->addObjectToTile(sf::Vector2f(float(x), 1.f), "cable");
        tileNetwork net(electricalMedium); net.update(st);
        check(net.nodes().size() == 6 && net.islands().size() == 2, "same run on both levels: 2 networks, nothing joins levels (" + counts(net) + ")");
        check(islandAt(net, 0, 1, 1) != islandAt(net, 1, 1, 1), "level 0 and level 1 runs are separate");
        check(net.nodes()[net.nodeAt(1, sf::Vector2i(2, 1))].level == 1, "level-1 node knows its level");
    }
    {   // every node in exactly one island, every edge in its nodes' island
        station st(&tm); freshStation(st);
        isometricLevel* l = st.getIsoLevel(0);
        const char* pattern[6] = { "CC.CCC", ".C.C..", ".CCC.C", "......", "C.C.CC", "CCC..C" };
        for (int y = 0; y < 6; y++) for (int x = 0; x < 6; x++)
            if (pattern[y][x] == 'C') l->addObjectToTile(sf::Vector2f(float(x + 1), float(y + 1)), "cable");
        tileNetwork net(electricalMedium); net.update(st);
        std::set<int> seen; bool consistent = true; size_t total = 0;
        for (int i = 0; i < int(net.islands().size()); i++)
        {
            for (int n : net.islands()[i].nodes) { consistent = consistent && net.nodes()[n].island == i && seen.insert(n).second; total++; }
            for (int e : net.islands()[i].edges) consistent = consistent && net.nodes()[net.edges()[e].a].island == i && net.nodes()[net.edges()[e].b].island == i;
        }
        check(consistent && total == net.nodes().size(), "pattern: every node in exactly one network, every link inside its network (" + counts(net) + ")");
        // by hand: {(1,1),(2,1),(2,2),(2,3),(3,3),(4,3),(4,2),(4,1),(5,1),(6,1)} {(6,3)} {(1,5),(1,6),(2,6),(3,6),(3,5)} {(5,5),(6,5),(6,6)}
        check(net.islands().size() == 4, "pattern has 4 networks by hand");
        check(islandAt(net, 0, 1, 1) == islandAt(net, 0, 6, 1), "the U shape at the top is one network");
    }
    {   // loading a station rebuilds
        gameManager gm;
        station st(&tm); freshStation(st);
        for (int x = 1; x <= 4; x++) st.getIsoLevel(0)->addObjectToTile(sf::Vector2f(float(x), 1.f), "cable");
        gm.saveStationToDisc(&st, "testNetStation");
        station other(&tm); freshStation(other);
        tileNetwork net(electricalMedium); net.update(other);
        check(net.nodes().empty(), "empty station has no nodes");
        check(gm.loadStationFromDisc(&other, "testNetStation", &tm), "load the wired station into it");
        check(net.update(other) && net.nodes().size() == 4 && net.islands().size() == 1, "after load: rebuilt, 4 nodes, 1 network (" + counts(net) + ")");
    }
    {   // a 40x40 level full of cable: size and time
        station st(&tm); st.appendNewIsoLevel(40, 40, 64, "floor");
        for (int y = 1; y <= 40; y++) for (int x = 1; x <= 40; x++) st.getIsoLevel(0)->addObjectToTile(sf::Vector2f(float(x), float(y)), "cable");
        tileNetwork net(electricalMedium); net.update(st);
        check(net.nodes().size() == 1600 && net.edges().size() == 2 * 40 * 39 && net.islands().size() == 1, "40x40 all cable: 1600 nodes, 3120 links, 1 network (" + counts(net) + ")");
    }

    std::cout << (failures ? "FAILURES: " : "ALL PASSED, failures=") << failures << "\n";
    return failures;
}
