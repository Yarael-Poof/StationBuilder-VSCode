// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
#include <iostream>
#include <initializer_list>
#include "gameManager.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}

static std::string keysOf(isometricLevel* _level, int _index)
{
    std::string out;
    std::vector<tileObject*> objects = _level->levelTiles[_index].allObjects();
    for (size_t n = 0; n < objects.size(); n++)
    {
        if (n > 0) out += ",";
        out += objects[n]->tileTextureKey;
    }
    return out;
}

static std::string readFile(const std::string& _path)
{
    std::ifstream f(_path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

int main()
{
    // no GL context here, so textures are not loaded from disk: the files don't exist and the textures are empty.
    // the keys are what the save/load round trip is about.
    textureManager tm;
    for (const char* key : { "empty", "floor", "wallUL", "wallUR", "wallLL", "wallLR", "light", "cable" })
        tm.addTexture(key, "no_such_file.png");

    gameManager gm;
    station original(&tm);
    original.appendNewIsoLevel(4, 4, 64);                 // level 0, bare ground
    isometricLevel* l0 = original.getIsoLevel(0);
    l0->addObjectToTile(sf::Vector2f(1, 1), "floor");
    l0->addObjectToTile(sf::Vector2f(1, 1), "wallUL");
    l0->addObjectToTile(sf::Vector2f(1, 1), "wallLR");
    l0->addObjectToTile(sf::Vector2f(1, 1), "light");
    l0->addObjectToTile(sf::Vector2f(2, 2), "wallLL");   // wall on bare ground
    l0->addObjectToTile(sf::Vector2f(3, 3), "floor");
    for (const char* key : { "wallUL", "wallUR", "wallLL", "wallLR", "light", "cable" })
        l0->addObjectToTile(sf::Vector2f(3, 3), key);
    check(!l0->addObjectToTile(sf::Vector2f(2, 1), "light"), "fixture on bare ground refused before saving");
    original.appendNewIsoLevel(3, 2, 64, "floor");        // level 1, every tile starts with a floor
    isometricLevel* l1 = original.getIsoLevel(1);
    l1->addObjectToTile(sf::Vector2f(1, 1), "wallUR");
    l1->addObjectToTile(sf::Vector2f(2, 2), "light");

    gm.saveStationToDisc(&original, "testStation");

    station loaded(&tm);
    check(gm.loadStationFromDisc(&loaded, "testStation", &tm), "station loads");
    check(loaded.getLayerListSize() == 2, "two levels come back");
    check(loaded.getStationName() == "testStation", "loading sets the station name");

    int mismatches = 0;
    for (int level = 0; level < original.getLayerListSize(); level++)
    {
        isometricLevel* before = original.getIsoLevel(level);
        isometricLevel* after = loaded.getIsoLevel(level);
        check(before->levelTiles.size() == after->levelTiles.size(), "level " + std::to_string(level) + " has the same number of tiles");
        for (int i = 0; i < int(before->levelTiles.size()); i++)
        {
            std::string a = keysOf(before, i), b = keysOf(after, i);
            if (a != b) { mismatches++; std::cout << "  tile " << i << " of level " << level << ": saved [" << a << "] loaded [" << b << "]\n"; }
        }
    }
    check(mismatches == 0, "every tile's stack comes back exactly (" + std::to_string(mismatches) + " mismatches)");
    std::cout << "  (3,3) on level 0 after load: [" << keysOf(loaded.getIsoLevel(0), 2 + 2 * 4) << "]\n";

    gm.saveStationToDisc(&loaded, "testStation2");
    check(readFile("testStation/0.level") == readFile("testStation2/0.level"), "re-saved level 0 file is byte-identical");
    check(readFile("testStation/1.level") == readFile("testStation2/1.level"), "re-saved level 1 file is byte-identical");

    station nothing(&tm);
    check(!gm.loadStationFromDisc(&nothing, "noSuchStation", &tm), "missing station is reported, not a crash");
    check(nothing.getLayerListSize() == 0, "missing station leaves the station empty");

    {   // saves made before the save fix have their commas in the wrong places: must still read back
        tile legacy(sf::Vector2f(0, 0), &tm, "emptyfloor,wallUL,wallLR,");
        std::string got;
        for (tileObject* o : legacy.allObjects()) got += o->tileTextureKey + ",";
        check(got == "empty,floor,wallUL,wallLR,", "legacy comma-misplaced tile reads back as [" + got + "]");
    }
    std::cout << (failures ? "FAILURES: " : "ALL PASSED, failures=") << failures << "\n";
    return failures;
}


