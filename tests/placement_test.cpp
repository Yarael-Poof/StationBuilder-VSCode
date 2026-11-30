// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
#include <iostream>
#include "tileObject.h"   // (no textures here: objects are built from the rules directly)
#include "tile.h"
#include "tileCatalogue.h"

static int failures = 0;
static void check(bool got, bool want, const char* what)
{
    std::cout << (got == want ? "PASS " : "FAIL ") << what << " (got " << got << ", want " << want << ")\n";
    if (got != want) failures++;
}

// same steps as isometricLevel::addObjectToTile, minus the texture
static bool place(tile& _t, const std::string& _key)
{
    tileObject* obj = new tileObject();
    obj->tileTextureKey = _key;
    obj->setTypeFromKey(_key);
    if (!_t.placeObject(obj)) { delete obj; return false; }
    return true;
}
static bool placeFixture(tile& _t, const std::string& _key)
{
    tileObject* obj = new tileObject();
    obj->tileTextureKey = _key;
    obj->setTypeFromKey(_key);         // light and cable are catalogue fixtures, like the real constructor sets them
    if (obj->layer != tileLayer::fixture) { std::cout << "FAIL " << _key << " is not a fixture in the catalogue\n"; failures++; }
    if (!_t.placeObject(obj)) { delete obj; return false; }
    return true;
}
static std::string keysOf(tile& _t)
{
    std::string out;
    for (tileObject* o : _t.allObjects()) out += o->tileTextureKey + " ";
    return out;
}

int main()
{
    { tile t; check(place(t, "floor"), true, "floor on bare tile");
      check(place(t, "floor"), false, "second floor on same tile"); }
    { tile t; check(place(t, "wallUL"), true, "wall on bare tile (no floor needed)");
      check(place(t, "wallUL"), false, "same wall edge twice");
      check(place(t, "wallUR"), true, "different wall edge on same tile"); }
    { tile t; place(t, "floor");
      check(place(t, "wallUL"), true, "wall on floor");
      check(place(t, "wallUR"), true, "second wall on floor");
      check(place(t, "wallLL"), true, "third wall on floor");
      check(place(t, "wallLR"), true, "fourth wall on floor (full room)");
      check(place(t, "wallLR"), false, "no fifth wall"); }
    { tile t; place(t, "wallLL");
      check(place(t, "floor"), true, "floor placed over a wall"); }
    { tile t;
      check(placeFixture(t, "light"), false, "fixture on bare tile refused");
      check(place(t, "floor"), true, "floor after refused fixture");
      check(placeFixture(t, "light"), true, "fixture on floor");
      check(placeFixture(t, "light"), true, "second fixture on same floor (container)");
      check(place(t, "wallUL"), true, "wall on floor with fixtures"); }
    { tile t; place(t, "wallUR");
      check(placeFixture(t, "light"), true, "fixture on a wall with no floor"); }
    { tile t;
      check(place(t, "empty"), false, "empty background is not placeable");
      check(place(t, "nonsense"), false, "unknown key refused"); }
    { tile t; place(t, "floor"); place(t, "wallUL"); place(t, "wallLR"); placeFixture(t, "light"); placeFixture(t, "cable");
      std::string want = "floor wallUL wallLR cable light ";   // cables always draw under the other fixtures
      std::string got = keysOf(t);
      check(got == want, true, ("draw order floor, walls, fixtures: [" + got + "]").c_str()); }
    { tile t; place(t, "floor"); place(t, "wallUL"); placeFixture(t, "light");
      bool a = t.removeTopObject(); std::string afterFixture = keysOf(t);
      bool b = t.removeTopObject(); std::string afterWall = keysOf(t);
      bool c = t.removeTopObject(); std::string afterFloor = keysOf(t);
      bool d = t.removeTopObject();
      check(a && b && c && !d, true, "remove top: fixture, then wall, then floor, then nothing");
      check(afterFixture == "floor wallUL ", true, "fixture removed first");
      check(afterWall == "floor ", true, "wall removed second");
      check(afterFloor == "", true, "floor removed last"); }
    std::cout << (failures ? "FAILURES: " : "ALL PASSED, failures=") << failures << "\n";
    return failures;
}

