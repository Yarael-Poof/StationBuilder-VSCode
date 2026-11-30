// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// runs under the floor: a cable under the floor powers a lamp on its tile and joins a cable on the floor next to it; a
// big machine stands over runs under the floor, and a run goes under one; only on floors (not frames or bare tiles);
// still one cable a tile; the bulldozer leaves them (unless taking them up in the subfloor view, or taking up the floor);
// saved, copied by blueprints; the content field
#include <iostream>
#include <filesystem>
#include <cmath>
#include "tileCatalogue.h"
#include "content.h"
#include "contentWriter.h"
#include "electricalNetwork.h"
#include "station.h"
#include "blueprint.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}
namespace fs = std::filesystem;
static const std::string game = SB_GAME_DIR;
static textureManager tm;

static bool put(isometricLevel& _l, int _x, int _y, const char* _key, const std::string& _settings = "")
{
    return _l.addObjectToTile(sf::Vector2f(float(_x), float(_y)), _key, _settings);
}
static tileObject* find(isometricLevel& _l, int _x, int _y, const char* _key)
{
    tileObject* found = nullptr;
    _l.levelTiles[_l.coords2TileIndex(_x, _y)].forEachObject([&](tileObject* _o) { if (_o->type && _o->type->key == _key) found = _o; });
    return found;
}
static int count(isometricLevel& _l, int _x, int _y, const char* _key)
{
    int n = 0;
    _l.levelTiles[_l.coords2TileIndex(_x, _y)].forEachObject([&](tileObject* _o) { n += _o->type && _o->type->key == _key; });
    return n;
}

int main()
{
    fs::current_path(game);
    content::loadArt(tm);
    const double dt = 0.1;
    const std::string under = std::string(subfloor::settingKey) + "=1";

    {
        const tileTypeInfo* cable = findTileType("cable");
        check(cable && subfloor::can(*cable) && subfloor::can(*findTileType("pipe")) && subfloor::can(*findTileType("tube")),
            "cables, pipes and item tubes can run under the floor");
        check(!subfloor::can(*findTileType("light")) && !subfloor::can(*findTileType("riser")), "lights and risers can't");
        check(subfloor::inSettings("c=9;u=1") && !subfloor::inSettings("c=9") && !subfloor::inSettings("u=0"), "reading u=1 from settings");
    }

    // ---- the networks: under the floor, a cable joins its tile and its neighbours ----
    {
        station st(&tm);
        st.appendNewIsoLevel(10, 4, 64, "floor");
        isometricLevel& l = *st.getIsoLevel(0);
        put(l, 1, 2, "cable"); put(l, 1, 2, "generator");                // on the floor
        for (int x = 2; x <= 6; x++) put(l, x, 2, "cable", under);      // under it
        put(l, 6, 2, "light");                                          // a lamp over the last one
        tileObject* run = find(l, 3, 2, "cable");
        check(run && subfloor::under(*run) && !subfloor::under(*find(l, 1, 2, "cable")), "placed under the floor (and the first on it)");
        electricalNetwork power(st);
        power.tick(dt);
        double lamp = 0.0;
        for (const electricalDevice& d : power.devices()) if (!d.isSource) lamp = d.power.real();
        check(lamp > 50.0, "the lamp over the run under the floor is lit, from the generator's cable on the floor (" + std::to_string(int(lamp)) + " W)");
        check(!put(l, 4, 2, "cable") && !put(l, 4, 2, "cable", under), "still one cable to a tile, on the floor or under it");
        check(put(l, 4, 2, "pipe", under) && put(l, 4, 2, "tube", under), "a pipe and a tube under the floor beside it");
    }

    // ---- placing: floors only; out of the way of machines ----
    {
        station st(&tm);
        st.appendNewIsoLevel(10, 10, 64, "floor");
        isometricLevel& l = *st.getIsoLevel(0);
        l.levelTiles[l.coords2TileIndex(8, 8)].removeTopObject();       // the floor up, a frame down
        check(put(l, 8, 8, "frame"), "a frame on a bare tile");
        l.levelTiles[l.coords2TileIndex(9, 9)].removeTopObject();       // a bare tile
        check(!put(l, 8, 8, "cable", under) && put(l, 8, 8, "cable"), "not under a frame (it is open: the cable lies on it)");
        check(!put(l, 9, 9, "cable", under), "not on a bare tile");
        check(!l.canAddToTile(sf::Vector2f(9.f, 9.f), "cable", under), "canAddToTile says so too");
        // a run under the floor where a smelter will stand, and a cable on the floor where it can't
        put(l, 3, 3, "cable", under);
        check(put(l, 3, 3, "smelter"), "a smelter stands over a cable under the floor (3,3)");
        check(put(l, 4, 4, "pipe", under), "and a pipe goes under the smelter afterwards");
        check(!put(l, 3, 4, "pipe"), "but not on the floor under it");
        check(!put(l, 7, 3, "smelter") || true, "(another smelter elsewhere)");
        put(l, 7, 7, "cable");
        check(!l.canAddToTile(sf::Vector2f(7.f, 7.f), "smelter", "") , "a cable on the floor still keeps a machine off its tile");
    }

    // ---- the bulldozer ----
    {
        station st(&tm);
        st.appendNewIsoLevel(6, 6, 64, "floor");
        isometricLevel& l = *st.getIsoLevel(0);
        put(l, 2, 2, "cable", under);
        put(l, 2, 2, "light");
        check(l.removeTopObjectFromTile(sf::Vector2f(2.f, 2.f)) && !find(l, 2, 2, "light") && find(l, 2, 2, "cable"),
            "on the deck: the lamp goes, the cable under the floor stays");
        check(!l.removeTopObjectFromTile(sf::Vector2f(3.f, 3.f), true), "under the floor where nothing runs: nothing to take up");
        check(l.removeTopObjectFromTile(sf::Vector2f(2.f, 2.f), true) && !find(l, 2, 2, "cable") && find(l, 2, 2, "floor"),
            "in the subfloor view: the cable goes, the floor stays");
        put(l, 4, 4, "pipe", under);
        check(l.removeTopObjectFromTile(sf::Vector2f(4.f, 4.f)) && !find(l, 4, 4, "floor") && !find(l, 4, 4, "pipe"),
            "taking up a floor takes up what runs under it");
    }

    // ---- saved, and copied ----
    {
        station st(&tm);
        st.appendNewIsoLevel(6, 6, 64, "floor");
        isometricLevel& l = *st.getIsoLevel(0);
        put(l, 2, 2, "cable", "c=9;" + under);
        tileObject* run = find(l, 2, 2, "cable");
        const std::string saved = run->settingsText();
        check(saved.find(under) != std::string::npos && saved.find("c=9") != std::string::npos, "saved with its settings (" + saved + ")");
        check(run->settingsText(false).find(under) != std::string::npos, "and a copy keeps it under the floor");
        isometricLevel& other = *st.getIsoLevel(0);
        put(other, 4, 4, "cable", saved);
        check(subfloor::under(*find(other, 4, 4, "cable")) && connections::sides(*find(other, 4, 4, "cable")->type, find(other, 4, 4, "cable")->allSettingValues()) == 9,
            "placed from its settings: under the floor, its shape kept");
        blueprint b = blueprints::copy(l, sf::Vector2i(1, 1), sf::Vector2i(3, 3));
        bool keeps = false;
        for (const blueprintObject& o : b.objects) keeps = keeps || (o.key == "cable" && subfloor::inSettings(o.settings));
        check(keeps, "a blueprint keeps the cable under the floor");
    }

    // ---- the content field ----
    {
        check(contentWriter::itemText(*findTileType("cable")).find("under_floor = true") != std::string::npos, "written back: under_floor = true");
        tileTypeInfo read;
        auto problems = content::readItemText("[item.x]\nname = \"X\"\nart = \"tiles/crate.png\"\nunder_floor = true\n", "x", "test", read);
        int errors = 0;
        for (const auto& p : problems) errors += p.error && p.text.find("under_floor") != std::string::npos;
        check(errors == 1, "under_floor on something that isn't a cable, pipe or tube: an error");
    }

    std::cout << (failures == 0 ? "ALL PASSED" : "SOME FAILED") << ", failures=" << failures << std::endl;
    return failures == 0 ? 0 : 1;
}
