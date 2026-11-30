// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
#include <iostream>
#include <fstream>
#include <cmath>
#include "gameManager.h"
#include "tileCatalogue.h"
#include "tileNetwork.h"
#include "electricalNetwork.h"
#include "thermalNetwork.h"
#include "fluidNetwork.h"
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
static std::string keysOf(isometricLevel* _l, int _x, int _y)
{
    std::string out;
    for (tileObject* o : _l->levelTiles[_l->coords2TileIndex(_x, _y)].allObjects()) out += (out.empty() ? "" : ",") + o->tileTextureKey;
    return out;
}
static tileObject* find(isometricLevel* _l, int _x, int _y, const std::string& _key)
{
    for (tileObject* o : _l->levelTiles[_l->coords2TileIndex(_x, _y)].allObjects()) if (o->tileTextureKey == _key) return o;
    return nullptr;
}
static bool put(station& _st, int _level, int _x, int _y, const char* _key, const std::string& _settings = "")
{
    return _st.getIsoLevel(float(_level))->addObjectToTile(sf::Vector2f(float(_x), float(_y)), _key, _settings);
}
static void build(station& _st, int _levels, int _w = 6, int _h = 6)
{
    for (int i = 0; i < _levels; i++) _st.appendNewIsoLevel(float(_w), float(_h), 64, "floor");
}
static int verticalEdges(const tileNetwork& _n)
{
    int count = 0; for (const networkEdge& e : _n.edges()) count += e.vertical; return count;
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
    for (const char* key : { "empty", "floor", "wallUL", "wallUR", "wallLL", "wallLR", "light", "cable", "riser", "riserPipe", "riserDuct", "generator", "heater",
                             "pipe", "pumpUL", "pumpUR", "pumpLL", "pumpLR", "tank", "exchanger" })
        tm.addTexture(key, "no_such_file.png");

    // ---- the catalogue ----
    const tileTypeInfo* cableRiser = findTileType("riser");
    const tileTypeInfo* pipeRiser = findTileType("riserPipe");
    const tileTypeInfo* ductRiser = findTileType("riserDuct");
    check(cableRiser && pipeRiser && ductRiser, "riser, riserPipe and riserDuct are in the catalogue");
    if (!(cableRiser && pipeRiser && ductRiser)) return 1;
    const kindFamily* kinds = kindFamilyOf("riserDuct");
    check(kinds && kinds->name == "Riser" && kinds->keys.size() == 4 && kinds->keys[0] == "riser" && kinds->labels[1] == "Pipe" && kinds->labels[2] == "Air duct" &&
          kinds->labels[3] == "Tube", "one Riser family: Cable (riser), Pipe, Air duct, Tube");
    check(kindIndex("riser") == 0 && kindIndex("riserPipe") == 1 && kindIndex("riserDuct") == 2 && kindIndex("cable") == -1 && !kindFamilyOf("pipe"), "kindIndex 0, 1, 2; a cable has none");
    check(cableRiser->category == "Risers" && pipeRiser->category.empty() && ductRiser->category.empty(), "the menu shows one Riser, in its own tab");
    check(pipeRiser->fluid.carriesLiquid && pipeRiser->fluid.vertical && !pipeRiser->electrical.isElectrical() && findSetting(*pipeRiser, connections::settingKey),
        "pipe riser: carries liquid, links between levels, has a shape like a pipe");
    check(ductRiser->thermal.ductConductance == 200.0 && !ductRiser->fluid.carriesLiquid && !ductRiser->electrical.isElectrical() && ductRiser->settings.empty(),
        "air duct riser: 200 W/K between levels, nothing else");
    check(!fluid::summary(pipeRiser->fluid).empty() && !thermal::summary(ductRiser->thermal).empty() && thermal::summary(findTileType("floor")->thermal).empty(),
        "menu summaries for the pipe and duct risers");

    // ---- one of each per tile ----
    {
        station st(&tm); build(st, 1);
        check(put(st, 0, 1, 1, "riser") && put(st, 0, 1, 1, "riserPipe") && put(st, 0, 1, 1, "riserDuct"), "a cable, a pipe and an air duct riser can share a tile");
        check(!put(st, 0, 1, 1, "riserDuct") && !put(st, 0, 1, 1, "pipe") && !put(st, 0, 1, 1, "cable"), "but not a second duct, or a pipe or cable beside its riser");
        check(put(st, 0, 2, 2, "pipe") && !put(st, 0, 2, 2, "riserPipe") && put(st, 0, 2, 2, "riserDuct"), "a pipe riser counts as the tile's pipe; a duct doesn't");
    }

    // ---- pipes between levels: a loop up one riser and down another ----
    {
        station st(&tm); build(st, 2, 6, 4);
        put(st, 0, 1, 1, "riserPipe"); put(st, 0, 2, 1, "pipe"); put(st, 0, 3, 1, "pumpLR"); put(st, 0, 4, 1, "riserPipe");
        put(st, 1, 1, 1, "riserPipe"); put(st, 1, 2, 1, "pipe"); put(st, 1, 3, 1, "pipe"); put(st, 1, 4, 1, "riserPipe");
        put(st, 1, 2, 2, "tank");
        fluidNetwork fl(st, nullptr);
        for (int i = 0; i < 200; i++) fl.tick(0.1);
        const tileNetwork& net = fl.network();
        check(net.islands().size() == 1 && verticalEdges(net) == 2, "pipe risers at both ends: one network, 2 links between levels");
        const int up = net.nodes()[net.nodeAt(0, sf::Vector2i(4, 1))].edgeUp;
        const int down = net.nodes()[net.nodeAt(0, sf::Vector2i(1, 1))].edgeUp;
        const double rising = up >= 0 ? fl.flow(up) : 0.0, falling = down >= 0 ? fl.flow(down) : 0.0;
        check(fl.islandState(0) == fluidState::filled && rising > 0.05 && falling < -0.05 && std::abs(rising + falling) < 0.01 * rising,
            "the pump drives liquid up one riser (" + std::to_string(rising) + " L/s) and back down the other (" + std::to_string(falling) + ")");

        tileNetwork power(electricalMedium); power.update(st);
        check(power.nodeAt(0, sf::Vector2i(1, 1)) < 0 && power.nodeAt(1, sf::Vector2i(4, 1)) < 0 && verticalEdges(power) == 0,
            "pipe risers are nothing to the electrical network (only the pump is on it)");

        // a cable riser above a pipe riser doesn't carry the liquid
        st.getIsoLevel(1)->removeTopObjectFromTile(sf::Vector2f(4, 1));
        put(st, 1, 4, 1, "riser");
        for (int i = 0; i < 50; i++) fl.tick(0.1);
        check(verticalEdges(fl.network()) == 1 && fl.network().nodes()[fl.network().nodeAt(0, sf::Vector2i(4, 1))].edgeUp < 0,
            "a cable riser above a pipe riser: no link (the loop is broken)");
        const int stillDown = fl.network().nodes()[fl.network().nodeAt(0, sf::Vector2i(1, 1))].edgeUp;
        check(stillDown >= 0 && std::abs(fl.flow(stillDown)) < 0.01, "...so nothing circulates any more");
    }

    // ---- air ducts: heat between levels ----
    {
        station ducted(&tm); build(ducted, 2, 3, 3);
        station plain(&tm); build(plain, 2, 3, 3);
        put(ducted, 0, 2, 2, "riserDuct"); put(ducted, 1, 2, 2, "riserDuct");
        put(plain, 0, 2, 2, "riserDuct");   // only one end: just the deck
        thermalNetwork hd(ducted, nullptr), hp(plain, nullptr);
        hd.update(); hp.update();
        const int bottom = hd.network().nodeAt(0, sf::Vector2i(2, 2));
        const int link = hd.network().nodes()[bottom].edgeUp;
        check(link >= 0 && hd.edgeConductance(link) == 200.0 && hd.ductLink(link) && hd.ductConductance(bottom) == 200.0, "duct risers on both levels: the link is 200 W/K");
        const int plainLink = hp.network().nodes()[hp.network().nodeAt(0, sf::Vector2i(2, 2))].edgeUp;
        check(plainLink >= 0 && hp.edgeConductance(plainLink) == thermalTuning::deck && !hp.ductLink(plainLink), "a duct riser on one level only: just the deck (4 W/K)");
        int otherDucts = 0;
        for (const networkEdge& e : hd.network().edges()) if (e.vertical && hd.edgeConductance(int(&e - &hd.network().edges()[0])) != thermalTuning::deck) otherDucts++;
        check(otherDucts == 1, "the other tiles still link through the deck");

        // warm level 0, cold level 1: the ducted station's upstairs tile warms far faster
        for (thermalNetwork* h : { &hd, &hp })
            for (int n = 0; n < int(h->network().nodes().size()); n++) h->setTemperature(n, h->network().nodes()[n].level == 0 ? 60.0 : 0.0);
        for (int i = 0; i < 100; i++) { hd.tick(0.1); hp.tick(0.1); }
        const double riseDucted = hd.temperatureAt(1, sf::Vector2i(2, 2)), risePlain = hp.temperatureAt(1, sf::Vector2i(2, 2));
        check(riseDucted > 5.0 * std::max(risePlain, 0.01), "after 10 s the tile above the duct is at " + std::to_string(riseDucted) + " C, without it " + std::to_string(risePlain) + " C");
        check(hd.heatFlow(link) > 0.0, "heat rises through the duct (warm below)");

        ducted.getIsoLevel(1)->removeTopObjectFromTile(sf::Vector2f(2, 2));
        hd.update();
        const int after = hd.network().nodes()[hd.network().nodeAt(0, sf::Vector2i(2, 2))].edgeUp;
        check(after >= 0 && hd.edgeConductance(after) == thermalTuning::deck, "the upper duct removed: back to the deck");
    }

    // ---- switching a placed riser's kind: the whole shaft ----
    {
        station st(&tm); build(st, 3);
        for (int lv = 0; lv < 3; lv++) put(st, lv, 2, 2, "riser");
        put(st, 0, 2, 2, "generator");
        put(st, 0, 1, 2, "cable");
        isometricLevel* l0 = st.getIsoLevel(0);
        isometricLevel* l1 = st.getIsoLevel(1);
        l1->changeObjectSetting(find(l1, 2, 2, "riser"), "c", 9);
        tileNetwork power(electricalMedium), liquid(fluidMedium);
        power.update(st); liquid.update(st);
        check(verticalEdges(power) == 2 && verticalEdges(liquid) == 0, "three cable risers: 2 electrical links up the shaft");

        std::string why = "unset";
        check(st.changeRiserKind(1, sf::Vector2i(2, 2), find(l1, 2, 2, "riser"), "riserPipe", &why) == 3 && why.empty(), "switching the middle one to Pipe switches all 3");
        bool allPipes = true;
        for (int lv = 0; lv < 3; lv++) allPipes &= find(st.getIsoLevel(float(lv)), 2, 2, "riserPipe") && !find(st.getIsoLevel(float(lv)), 2, 2, "riser");
        check(allPipes, "every level now has a pipe riser there, no cable riser");
        check(find(l1, 2, 2, "riserPipe")->getSetting("c") == 9 && find(l0, 2, 2, "riserPipe")->getSetting("c") == 15, "each keeps its shape (9 in the middle, Auto at the ends)");
        check(keysOf(l0, 2, 2) == "empty,floor,riserPipe,generator", "in the same place in the tile's stack: [" + keysOf(l0, 2, 2) + "]");
        power.update(st); liquid.update(st);
        check(verticalEdges(power) == 0 && verticalEdges(liquid) == 2, "the networks follow: 2 liquid links, no electrical ones");
        check(lineArt::linkedSides(st, 0, sf::Vector2i(2, 2), *find(l0, 2, 2, "riserPipe")) == 0, "the cable beside it no longer links to it");

        check(st.changeRiserKind(0, sf::Vector2i(2, 2), find(l0, 2, 2, "riserPipe"), "riserDuct") == 3 && find(st.getIsoLevel(2), 2, 2, "riserDuct"), "and on to Air duct: 3 again");
        check(st.changeRiserKind(2, sf::Vector2i(2, 2), find(st.getIsoLevel(2), 2, 2, "riserDuct"), "riser") == 3 && find(l1, 2, 2, "riser")->getSetting("c") == 15,
            "back to Cable: an air duct had no shape, so they come back on Auto");

        // all or nothing: a pipe already on level 2's tile stops the switch to Pipe
        for (int lv = 0; lv < 3; lv++) put(st, lv, 3, 3, "riser");
        put(st, 2, 3, 3, "pipe");
        why.clear();
        check(st.changeRiserKind(0, sf::Vector2i(3, 3), find(l0, 3, 3, "riser"), "riserPipe", &why) == 0 && why == "level 2 already has a pipe on 3,3",
            "a pipe on level 2's tile: refused, '" + why + "'");
        bool unchanged = true;
        for (int lv = 0; lv < 3; lv++) unchanged &= find(st.getIsoLevel(float(lv)), 3, 3, "riser") != nullptr;
        check(unchanged, "...and none of the shaft changed");
        check(st.changeRiserKind(0, sf::Vector2i(3, 3), find(l0, 3, 3, "riser"), "riserDuct") == 3, "an air duct doesn't mind the pipe: 3 switched");

        // the shaft stops at a different kind, or a gap
        put(st, 0, 4, 4, "riser"); put(st, 1, 4, 4, "riserPipe"); put(st, 2, 4, 4, "riser");
        check(st.changeRiserKind(2, sf::Vector2i(4, 4), find(st.getIsoLevel(2), 4, 4, "riser"), "riserDuct") == 1 && find(l0, 4, 4, "riser"), "a pipe riser between: only the top one switches");
        put(st, 0, 5, 5, "riser"); put(st, 2, 5, 5, "riser");
        check(st.changeRiserKind(0, sf::Vector2i(5, 5), find(l0, 5, 5, "riser"), "riserPipe") == 1 && find(st.getIsoLevel(2), 5, 5, "riser"), "a gap between: only the one switches");

        // things that aren't a switch
        check(st.changeRiserKind(0, sf::Vector2i(1, 2), find(l0, 1, 2, "cable"), "riserPipe", &why) == 0 && !why.empty(), "a cable isn't a riser: nothing");
        check(st.changeRiserKind(0, sf::Vector2i(5, 5), find(l0, 5, 5, "riserPipe"), "pipe") == 0 && find(l0, 5, 5, "riserPipe"), "a pipe isn't a riser kind: nothing");
        check(st.changeRiserKind(0, sf::Vector2i(5, 5), find(l0, 5, 5, "riserPipe"), "riserPipe") == 0, "the same kind: nothing to do");
        check(st.changeRiserKind(1, sf::Vector2i(5, 5), find(l0, 5, 5, "riserPipe"), "riser") == 0 && find(l0, 5, 5, "riserPipe"), "the wrong level for that riser: nothing");
    }

    // ---- line art: a pipe riser joins pipes beside it, keeping its upright ----
    {
        lineArt::makeVariants(tm, "pipe", tiles + "pipe.png", false);
        lineArt::makeVariants(tm, "riserPipe", tiles + "riserPipe.png", true);
        check(tm.hasTexture("riserPipe#15") && opaque(tm.getTexture("riserPipe#0")) > opaque(tm.getTexture("pipe#0")) + 200, "riserPipe variants keep the upright pipe");
        station st(&tm); build(st, 1);
        put(st, 0, 2, 2, "riserPipe"); put(st, 0, 3, 2, "pipe"); put(st, 0, 2, 3, "riser");
        lineArt::update(st, tm);
        check(find(st.getIsoLevel(0), 2, 2, "riserPipe")->getTexture() == tm.getTexture("riserPipe#8"), "a pipe riser shows an arm to the pipe beside it, none to the cable riser");
    }

    // ---- save and load ----
    {
        gameManager gm;
        station st(&tm); build(st, 2, 4, 2);
        put(st, 0, 1, 1, "riserPipe", "c=9"); put(st, 1, 1, 1, "riserPipe"); put(st, 0, 2, 1, "riserDuct"); put(st, 0, 3, 1, "riser");
        gm.saveStationToDisc(&st, "testRiserKindsStation");
        const std::string file = readFile("testRiserKindsStation/0.level");
        check(file.find("riserPipe{c=9}") != std::string::npos && file.find("riserDuct") != std::string::npos && file.find("floor,riser ") != std::string::npos,
            "saved as riserPipe{c=9}, riserDuct, riser");
        station loaded(&tm);
        check(gm.loadStationFromDisc(&loaded, "testRiserKindsStation", &tm), "reload");
        isometricLevel* r = loaded.getIsoLevel(0);
        check(find(r, 1, 1, "riserPipe") && find(r, 1, 1, "riserPipe")->getSetting("c") == 9 && find(r, 2, 1, "riserDuct") && find(r, 3, 1, "riser"), "all three kinds come back");
        tileNetwork liquid(fluidMedium); liquid.update(loaded);
        check(verticalEdges(liquid) == 1, "the pipe risers still link after loading");
    }

    // ---- the build menu ----
    {
        buildMenu menu;
        menu.select("riser");
        check(menu.kind() == 0 && menu.placementKey() == "riser", "Riser starts as Cable");
        menu.setKind(1);
        check(menu.placementKey() == "riserPipe" && menu.placementSettings().empty(), "Pipe: places riserPipe on Auto");
        menu.nextShape();
        check(menu.placementSettings() == "c=9", "Shift+R shapes a pipe riser too: c=9");
        menu.setKind(2);
        menu.rotate(); menu.nextShape();
        check(menu.placementKey() == "riserDuct" && menu.placementSettings().empty(), "Air duct: no shape, R and Shift+R do nothing");
        menu.setKind(0);
        check(menu.placementKey() == "riser" && menu.placementSettings() == "c=9", "back to Cable: the shape picked earlier is still there");
        menu.setKind(1);
        menu.select("cable");
        check(menu.placementKey() == "cable", "a cable is still a cable whatever the riser kind");
        menu.select("riser");
        check(menu.kind() == 1 && menu.placementKey() == "riserPipe" && menu.placementSettings().empty(), "picking Riser again remembers Pipe (a new pick starts on Auto)");
        station st(&tm); build(st, 1);
        check(st.getIsoLevel(0)->addObjectToTile(sf::Vector2f(2, 2), menu.placementKey(), menu.placementSettings()) && find(st.getIsoLevel(0), 2, 2, "riserPipe"),
            "placed from the menu: a pipe riser");
    }

    std::cout << (failures ? "FAILURES: " : "ALL PASSED, failures=") << failures << "\n";
    return failures;
}
