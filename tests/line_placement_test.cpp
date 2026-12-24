// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
#include <iostream>
#include <fstream>
#include "gameManager.h"
#include "tileCatalogue.h"
#include "tileNetwork.h"
#include "lineArt.h"
#include "buildMenu.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}
static textureManager tm;
static const std::string tiles = SB_GAME_DIR "/tiles/";

static std::string readFile(const std::string& _path)
{
    std::ifstream f(_path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
static tileObject* find(isometricLevel* _l, int _x, int _y, const std::string& _key)
{
    for (tileObject* o : _l->levelTiles[_l->coords2TileIndex(_x, _y)].allObjects()) if (o->tileTextureKey == _key) return o;
    return nullptr;
}
static bool put(isometricLevel* _l, int _x, int _y, const char* _key, const std::string& _settings = "")
{
    return _l->addObjectToTile(sf::Vector2f(float(_x), float(_y)), _key, _settings);
}
static int linked(station& _st, isometricLevel* _l, int _x, int _y, const std::string& _key)
{
    return lineArt::linkedSides(_st, 0, sf::Vector2i(_x, _y), *find(_l, _x, _y, _key));
}
static int opaque(const sf::Texture* _t)
{
    const sf::Image img = _t->copyToImage();
    int n = 0;
    for (unsigned y = 0; y < img.getSize().y; y++) for (unsigned x = 0; x < img.getSize().x; x++) n += img.getPixel(x, y).a > 0;
    return n;
}

int main()
{
    for (const char* key : { "empty", "floor", "wallUL", "wallUR", "wallLL", "wallLR", "light", "cable", "riser", "generator", "heater",
                             "pipe", "pumpUL", "pumpUR", "pumpLL", "pumpLR", "tank", "exchanger" })
        tm.addTexture(key, "no_such_file.png");

    // ---- shapes ----
    using namespace connections;
    check(rotate(1) == 2 && rotate(2) == 8 && rotate(8) == 4 && rotate(4) == 1 && rotate(15) == 15 && rotate(0) == 0, "a quarter turn: UL -> UR -> LR -> LL -> UL");
    check(opposite(0) == 3 && opposite(1) == 2, "opposite sides: UL-LR, UR-LL");
    check(shapeMask(shape::automatic, 0) == 15 && shapeMask(shape::automatic, 3) == 15, "Auto: every side, whatever the rotation");
    check(shapeMask(shape::straight, 0) == 9 && shapeMask(shape::straight, 1) == 6, "straight: UL-LR (along x), then UR-LL (along y)");
    check(shapeMask(shape::corner, 0) == 3 && shapeMask(shape::corner, 1) == 10 && shapeMask(shape::corner, 2) == 12 && shapeMask(shape::corner, 3) == 5, "corner: 3, 10, 12, 5");
    check(shapeMask(shape::junction, 0) == 7 && shapeMask(shape::junction, 1) == 11 && shapeMask(shape::junction, 2) == 14 && shapeMask(shape::junction, 3) == 13, "T: 7, 11, 14, 13");
    check(rotations(shape::automatic) == 1 && rotations(shape::straight) == 2 && rotations(shape::corner) == 4 && rotations(shape::junction) == 4, "rotations 1, 2, 4, 4");
    check(nextShape(shape::automatic) == shape::straight && nextShape(shape::straight) == shape::corner && nextShape(shape::corner) == shape::junction && nextShape(shape::junction) == shape::automatic,
        "Shift+R: Auto -> straight -> corner -> T -> Auto");
    check(describe(0) == "none" && describe(15) == "all sides", "describe: none / all sides (9 = '" + describe(9) + "')");
    check(sides(*findTileType("cable"), {}) == 15 && sides(*findTileType("cable"), { 9 }) == 9 && sides(*findTileType("pipe"), { 6 }) == 6 && sides(*findTileType("light"), {}) == 0,
        "sides: a cable with no setting is Auto (15), its 'c' otherwise; a light has none");

    // ---- one menu item, turned with R ----
    check(familyOf("wallLR") && familyOf("wallLR")->name == "Wall" && !familyOf("pump") && !familyOf("cable"), "families: Wall; the pump (a machine) and a cable have none");
    check(rotateKey("wallUL", 1) == "wallUR" && rotateKey("wallUL", 2) == "wallLR" && rotateKey("wallUL", 3) == "wallLL" && rotateKey("wallUL", 4) == "wallUL" && rotateKey("wallLL", 1) == "wallUL",
        "walls turn clockwise UL -> UR -> LR -> LL -> UL");
    check(rotateKey("pump", 1) == "pump" && rotateKey("cable", 3) == "cable" && rotateKey("generator", 1) == "generator", "items with no family keep their key");
    bool pumpsTurnClockwise = true;
    for (int turn = 0; turn < 4; turn++)
    {
        int out = -1, outNext = -1;
        for (const portInfo& p : footprint::turnedPorts(*findTileType("pump"), turn)) if (p.flow == portInfo::direction::out) out = p.side;
        for (const portInfo& p : footprint::turnedPorts(*findTileType("pump"), turn + 1)) if (p.flow == portInfo::direction::out) outNext = p.side;
        pumpsTurnClockwise &= (1 << outNext) == rotate(1 << out);
    }
    check(pumpsTurnClockwise, "each turn moves the pump's out port a quarter clockwise");
    int edges = 0;
    for (const std::string& key : familyOf("wallUL")->keys) edges |= 1 << findTileType(key)->wallEdge;
    check(edges == 15, "the four walls cover the four edges");
    int visibleWalls = 0, visiblePumps = 0;
    for (const tileTypeInfo& t : tileCatalogue())
    {
        if (t.category.empty()) continue;
        visibleWalls += familyOf(t.key) && familyOf(t.key)->name == "Wall";
        visiblePumps += t.fluid.pump && t.name == "Pump";   //(a compressor is another machine)
    }
    check(visibleWalls == 1 && visiblePumps == 1 && !findTileType("wallUL")->category.empty() && !findTileType("pump")->category.empty(), "the menu shows one wall and one pump");
    std::string aliasSettings;
    check(findTileType("wallLR") && resolveAlias("pumpUR", aliasSettings) == "pump" && aliasSettings == "r=1", "the turned walls are still in the catalogue; old pump keys are aliases (old saves load)");

    // ---- one cable and one pipe per tile ----
    {
        station st(&tm); st.appendNewIsoLevel(6, 6, 64, "floor");
        isometricLevel* l = st.getIsoLevel(0);
        check(put(l, 1, 1, "cable") && !put(l, 1, 1, "cable") && !put(l, 1, 1, "riser") && !l->canAddToTile(sf::Vector2f(1, 1), "cable"), "a second cable, or a riser, on a cable's tile: refused");
        check(put(l, 1, 1, "pipe") && !put(l, 1, 1, "pipe") && !l->canAddToTile(sf::Vector2f(1, 1), "pipe"), "a pipe shares the cable's tile, a second pipe doesn't");
        check(put(l, 1, 1, "generator") && put(l, 1, 1, "pumpUL") && put(l, 1, 1, "tank") && put(l, 1, 1, "heater"), "devices, pumps and tanks can still join a tile with a cable and a pipe");
        check(put(l, 2, 2, "riser") && !put(l, 2, 2, "cable") && l->canAddToTile(sf::Vector2f(2, 2), "pipe"), "a riser counts as the tile's cable");
        check(l->canAddToTile(sf::Vector2f(3, 3), "wallUL") && put(l, 3, 3, "wallUL") && !l->canAddToTile(sf::Vector2f(3, 3), "wallUL") && l->canAddToTile(sf::Vector2f(3, 3), "wallLR"),
            "canAddToTile: a wall edge once, the other edges still free");
        l->removeTopObjectFromTile(sf::Vector2f(2, 2));
        check(put(l, 2, 2, "cable"), "riser removed: a cable can go there");
    }

    // ---- links: Auto joins, a straight run beside another doesn't, a corner joins them ----
    {
        station st(&tm); st.appendNewIsoLevel(8, 6, 64, "floor");
        isometricLevel* l = st.getIsoLevel(0);
        for (int x = 1; x <= 4; x++) { put(l, x, 1, "cable"); put(l, x, 2, "cable"); }
        tileNetwork net(electricalMedium); net.update(st);
        check(net.edges().size() == 10 && net.islands().size() == 1, "two Auto runs side by side: everything joins (10 links, 1 network)");

        station st2(&tm); st2.appendNewIsoLevel(8, 6, 64, "floor");
        isometricLevel* m = st2.getIsoLevel(0);
        for (int x = 1; x <= 4; x++) { put(m, x, 1, "cable", "c=9"); put(m, x, 2, "cable", "c=9"); }
        tileNetwork net2(electricalMedium); net2.update(st2);
        check(net2.edges().size() == 6 && net2.islands().size() == 2, "the same two runs as straights: two separate networks (6 links)");
        check(linked(st2, m, 1, 1, "cable") == 8 && linked(st2, m, 2, 1, "cable") == 9 && linked(st2, m, 4, 2, "cable") == 1, "line art: the end pieces show one arm, the middle ones two");

        // turn the ends of both runs into corners that meet: (4,1) UL + LL, (4,2) UL + UR
        m->changeObjectSetting(find(m, 4, 1, "cable"), "c", 5);
        m->changeObjectSetting(find(m, 4, 2, "cable"), "c", 3);
        check(net2.update(st2) && net2.edges().size() == 7 && net2.islands().size() == 1, "corners at the end of both runs: joined (7 links, 1 network)");
        check(linked(st2, m, 4, 1, "cable") == 5 && linked(st2, m, 4, 2, "cable") == 3, "and the corners show their two arms");

        // Auto beside a straight that doesn't point at it: no link. Pointing at it: link
        put(m, 6, 3, "cable");
        put(m, 6, 4, "cable", "c=9");
        tileNetwork net3(electricalMedium); net3.update(st2);
        check(net3.nodes()[net3.nodeAt(0, sf::Vector2i(6, 3))].linkSides == 15 && net3.nodes()[net3.nodeAt(0, sf::Vector2i(6, 4))].linkSides == 9, "node linkSides: Auto 15, straight 9");
        check(net3.islands().size() == 3 && linked(st2, m, 6, 3, "cable") == 0, "an Auto cable beside a straight running past it: not joined, no arm drawn");
        m->changeObjectSetting(find(m, 6, 4, "cable"), "c", 6);
        check(net3.update(st2) && net3.islands().size() == 2 && linked(st2, m, 6, 3, "cable") == 4 && linked(st2, m, 6, 4, "cable") == 2, "turn the straight to point at it: joined");
    }

    // ---- cables and pipes don't see each other; pumps join only in line ----
    {
        station st(&tm); st.appendNewIsoLevel(8, 8, 64, "floor");
        isometricLevel* l = st.getIsoLevel(0);
        put(l, 1, 1, "pipe"); put(l, 2, 1, "cable");
        check(linked(st, l, 1, 1, "pipe") == 0 && linked(st, l, 2, 1, "cable") == 0, "a pipe beside a cable: neither draws an arm");
        put(l, 1, 3, "pipe"); put(l, 1, 3, "cable"); put(l, 2, 3, "pipe"); put(l, 2, 3, "cable");
        check(linked(st, l, 1, 3, "pipe") == 8 && linked(st, l, 1, 3, "cable") == 8, "a cable and a pipe sharing tiles: each links to its own kind");

        // a pump at (4,5) with Auto pipes on all four sides
        put(l, 4, 5, "pumpUL");
        for (sf::Vector2i p : { sf::Vector2i(3, 5), sf::Vector2i(5, 5), sf::Vector2i(4, 4), sf::Vector2i(4, 6) }) put(l, p.x, p.y, "pipe");
        tileNetwork fluid(fluidMedium); fluid.update(st);
        const int pumpNode = fluid.nodeAt(0, sf::Vector2i(4, 5));
        int pumpLinks = 0;
        for (const networkEdge& e : fluid.edges()) pumpLinks += (e.a == pumpNode || e.b == pumpNode);
        check(fluid.nodes()[pumpNode].linkSides == 9 && pumpLinks == 2, "pumpUL joins only the pipes in line with it (UL and LR)");
        check(linked(st, l, 3, 5, "pipe") == 8 && linked(st, l, 4, 4, "pipe") == 0, "the pipe in line draws an arm to the pump, the one beside it doesn't");
        check(!lineArt::isLinePiece(*find(l, 4, 5, "pump")) && lineArt::isLinePiece(*find(l, 3, 5, "pipe")) && lineArt::isLinePiece(*find(l, 2, 1, "cable")), "pumps have no shape to pick; pipes and cables do");
        check(linked(st, l, 4, 5, "pump") == 9, "the pump itself links UL and LR (its stubs to draw)");
        check(lineArt::ownSides(*findTileType("pump")) == 9 && lineArt::ownSides(*findTileType("exchanger")) == 15 &&
              lineArt::ownSides(*findTileType("cable")) == 15 && lineArt::ownSides(*findTileType("pipe")) == 15 && lineArt::ownSides(*findTileType("generator")) == 0,
            "ownSides (menu icons): pumps in line, exchangers and Auto lines all four, generators none");

        // the pump turned with R
        l->removeTopObjectFromTile(sf::Vector2f(4, 5));
        put(l, 4, 5, "pump", "r=1");   // the pump turned once (an old save's pumpUR)
        fluid.update(st);
        check(fluid.nodes()[fluid.nodeAt(0, sf::Vector2i(4, 5))].linkSides == 6 && linked(st, l, 4, 4, "pipe") == 4 && linked(st, l, 3, 5, "pipe") == 0, "turned once (pumpUR): now joins UR and LL");
    }

    // ---- the art: 16 versions cut from the cross, swapped as links change ----
    {
        lineArt::makeVariants(tm, "cable", tiles + "cable.png", false);
        lineArt::makeVariants(tm, "riser", tiles + "riser.png", true);
        bool all = true;
        for (int mask = 0; mask <= 15; mask++) all &= tm.hasTexture(lineArt::variantKey("cable", mask)) && tm.hasTexture(lineArt::variantKey("riser", mask));
        check(all && lineArt::variantKey("pipe", 9) == "pipe#9", "cable#0..cable#15 and riser#0..#15 made");
        const int n0 = opaque(tm.getTexture("cable#0")), n1 = opaque(tm.getTexture("cable#1")), n3 = opaque(tm.getTexture("cable#3")), n15 = opaque(tm.getTexture("cable#15"));
        sf::Image cross; cross.loadFromFile(tiles + "cable.png");
        int nCross = 0; for (unsigned y = 0; y < cross.getSize().y; y++) for (unsigned x = 0; x < cross.getSize().x; x++) nCross += cross.getPixel(x, y).a > 0;
        check(n0 > 0 && n0 < n1 && n1 < n3 && n3 < n15 && n15 == nCross, "each arm adds pixels; all four arms is the original art (" + std::to_string(n0) + " < " + std::to_string(n1) + " < " + std::to_string(n3) + " < " + std::to_string(n15) + ")");
        check(opaque(tm.getTexture("riser#0")) > n0, "a riser with no arms keeps its upright conduit");

        station st(&tm); st.appendNewIsoLevel(6, 6, 64, "floor");
        isometricLevel* l = st.getIsoLevel(0);
        put(l, 2, 2, "cable"); put(l, 3, 2, "cable"); put(l, 2, 3, "cable");
        lineArt::update(st, tm);
        check(find(l, 2, 2, "cable")->getTexture() == tm.getTexture("cable#12") && find(l, 3, 2, "cable")->getTexture() == tm.getTexture("cable#1") && find(l, 2, 3, "cable")->getTexture() == tm.getTexture("cable#2"),
            "update: a corner of three cables gets LL+LR, the ends one arm each");
        l->removeTopObjectFromTile(sf::Vector2f(3, 2));
        lineArt::update(st, tm);
        check(find(l, 2, 2, "cable")->getTexture() == tm.getTexture("cable#4"), "one removed: the arm towards it goes");

        // devices on pipe stubs: the pump art over the pipe arms it links on
        lineArt::makeVariants(tm, "pipe", tiles + "pipe.png", false);
        lineArt::makeDeviceVariants(tm, "pump", tiles + "pumpUL.png", tiles + "pipe.png");
        lineArt::makeDeviceVariants(tm, "exchanger", tiles + "exchanger.png", tiles + "pipe.png");
        sf::Image pumpArt; pumpArt.loadFromFile(tiles + "pumpUL.png");
        int nPump = 0; for (unsigned y = 0; y < pumpArt.getSize().y; y++) for (unsigned x = 0; x < pumpArt.getSize().x; x++) nPump += pumpArt.getPixel(x, y).a > 0;
        const int p0 = opaque(tm.getTexture("pump#0")), p9 = opaque(tm.getTexture("pump#9")), p15 = opaque(tm.getTexture("pump#15"));
        check(p0 >= nPump && p0 < p9 && p9 < p15, "pump variants: the device alone, then with stubs (" + std::to_string(p0) + " < " + std::to_string(p9) + " < " + std::to_string(p15) + ")");
        put(l, 4, 4, "pipe"); put(l, 5, 4, "pumpUL"); put(l, 6, 4, "pipe"); put(l, 5, 3, "pipe"); put(l, 1, 5, "tank");
        lineArt::update(st, tm);
        check(find(l, 5, 4, "pump")->getTexture() == tm.getTexture("pump#9") && find(l, 4, 4, "pipe")->getTexture() == tm.getTexture("pipe#8") && find(l, 5, 3, "pipe")->getTexture() == tm.getTexture("pipe#0"),
            "update: the pump shows its in-line stubs; the pipe beside it shows none");
        check(find(l, 1, 5, "tank")->getTexture() == tm.getTexture("tank"), "a tank (no variants) keeps its art");
        put(l, 2, 5, "pipe");
        lineArt::update(st, tm);
        check(find(l, 2, 5, "pipe")->getTexture() == tm.getTexture("pipe#1"), "...and a pipe next to a tank shows an arm to it (tanks join on every side)");
    }

    // ---- save and load ----
    {
        gameManager gm;
        station st(&tm); st.appendNewIsoLevel(4, 2, 64, "floor");
        isometricLevel* l = st.getIsoLevel(0);
        put(l, 1, 1, "cable", "c=9"); put(l, 2, 1, "cable"); put(l, 3, 1, "pipe", "c=6");
        gm.saveStationToDisc(&st, "testLineStation");
        const std::string file = readFile("testLineStation/0.level");
        check(file.find("cable{c=9}") != std::string::npos && file.find("pipe{c=6}") != std::string::npos, "the save holds cable{c=9} and pipe{c=6}");
        check(file.find("cable{c=15}") == std::string::npos && file.find("floor,cable ") != std::string::npos, "an Auto cable is saved as just 'cable'");
        station loaded(&tm);
        check(gm.loadStationFromDisc(&loaded, "testLineStation", &tm), "reload");
        isometricLevel* r = loaded.getIsoLevel(0);
        check(find(r, 1, 1, "cable")->getSetting("c") == 9 && find(r, 2, 1, "cable")->getSetting("c") == 15 && find(r, 3, 1, "pipe")->getSetting("c") == 6, "shapes come back: 9, Auto, 6");
    }

    // ---- the build menu: R and Shift+R ----
    {
        buildMenu menu;
        check(menu.placementKey().empty() && menu.placementSettings().empty(), "nothing selected: nothing to place");
        menu.rotate(); menu.nextShape();
        menu.select("cable");
        check(menu.placementKey() == "cable" && menu.placementSettings().empty(), "cable: Auto, no settings");
        menu.rotate();
        check(menu.placementSettings().empty(), "R on Auto: still Auto");
        menu.nextShape();
        check(menu.placementSettings() == "c=9", "Shift+R: straight, c=9 (got '" + menu.placementSettings() + "')");
        menu.rotate();
        check(menu.placementSettings() == "c=6", "R: c=6");
        menu.rotate();
        check(menu.placementSettings() == "c=9", "R again: back to c=9 (a straight has two)");
        menu.rotate(); menu.nextShape();
        check(menu.placementSettings() == "c=3", "Shift+R: corner, starts unturned at c=3");
        menu.rotate(); menu.rotate(); menu.rotate();
        check(menu.placementSettings() == "c=5", "three R: c=5");
        menu.rotate();
        check(menu.placementSettings() == "c=3", "four: round to c=3");
        menu.nextShape();
        check(menu.placementSettings() == "c=7", "Shift+R: T, c=7");
        menu.nextShape();
        check(menu.placementSettings().empty() && menu.placementKey() == "cable", "Shift+R: back to Auto");
        menu.nextShape();
        menu.select("cable");
        check(menu.placementSettings() == "c=9", "clicking the same item again keeps its shape");
        menu.select("pipe");
        check(menu.placementKey() == "pipe" && menu.placementSettings().empty(), "a new item starts on Auto");

        menu.select("wallUL");
        check(menu.placementKey() == "wallUL" && menu.placementSettings().empty(), "wall: wallUL");
        menu.nextShape();
        check(menu.placementKey() == "wallUL", "Shift+R does nothing to a wall");
        menu.rotate();
        check(menu.placementKey() == "wallUR", "R: wallUR");
        menu.rotate(); menu.rotate(); menu.rotate();
        check(menu.placementKey() == "wallUL", "four R: round to wallUL");
        menu.rotate(); menu.rotate();
        menu.select("pump");
        check(menu.placementKey() == "pump" && menu.placementSettings().empty(), "picking the pump: unturned");
        menu.rotate();
        check(menu.placementKey() == "pump" && menu.placementSettings() == "r=1", "R: the pump turned once, r=1");
        menu.select("generator"); menu.rotate();
        check(menu.placementKey() == "generator" && menu.placementSettings().empty(), "R on a generator: nothing changes");

        // what the menu gives is what lands in the world
        station st(&tm); st.appendNewIsoLevel(4, 4, 64, "floor");
        isometricLevel* l = st.getIsoLevel(0);
        menu.select("cable"); menu.nextShape(); menu.rotate();
        check(l->addObjectToTile(sf::Vector2f(1, 1), menu.placementKey(), menu.placementSettings()) && find(l, 1, 1, "cable")->getSetting("c") == 6, "placed from the menu: a cable along y (c=6)");
        menu.select("wallUL"); menu.rotate(); menu.rotate();
        check(l->addObjectToTile(sf::Vector2f(1, 1), menu.placementKey(), menu.placementSettings()) && find(l, 1, 1, "wallLR"), "and a wall turned twice: wallLR");
    }

    std::cout << (failures ? "FAILURES: " : "ALL PASSED, failures=") << failures << "\n";
    return failures;
}
