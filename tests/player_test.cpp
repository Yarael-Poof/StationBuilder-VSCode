// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// the player: its inventory (37 slots of 10 kg: the pack's 32 and the hotbar's 5; topping up, then empty slots; solids
// only; moving, merging, swapping, splitting), taking from and putting in a crate by hand, where it can walk (floors and
// frames; walls, machines and lamps stop it; cables don't; a door and a breach let it through; sliding along a wall;
// out of something built on it), the passable field, the derelict start (next to the crate, a door to the annex), and
// saving and loading it with the world
#include <iostream>
#include <filesystem>
#include <cmath>
#include <deque>
#include <set>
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
static bool near(double _a, double _b, double _e = 1e-6) { return std::abs(_a - _b) < _e; }
namespace fs = std::filesystem;
static const std::string game = SB_GAME_DIR;
static const std::string cases = SB_WORK_DIR "/player_cases";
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
// walks a player along a way on the grid (as the screen way that gives it) for _seconds, in steps of a frame
static void walkFor(player& _p, const isometricLevel& _l, sf::Vector2f _gridWay, float _seconds)
{
    // the grid's (1, 0) is the screen's (1, 1) / sqrt 2; its (0, 1) the screen's (-1, 1) / sqrt 2
    sf::Vector2f screen((_gridWay.x - _gridWay.y) * 0.70710678f, (_gridWay.x + _gridWay.y) * 0.70710678f);
    const float length = std::sqrt(screen.x * screen.x + screen.y * screen.y);
    screen /= length;
    for (float t = 0.f; t < _seconds; t += 1.f / 60.f)
        _p.walk(_l, screen, 1.f / 60.f);
}

int main()
{
    fs::current_path(game);
    content::loadArt(tm);

    // ---- the inventory ----
    {
        inventory inv;
        check(inventory::slotCount == 37 && inventory::packSlots == 32 && inventory::hotbarSlots == 5 && inventory::slotKg == 10.0 &&
            inventory::hotbarIndex(0) == 32, "37 slots: the pack's 8 x 4, then the hotbar's 5, 10 kg each");
        check(near(inv.add("iron", 25.0), 25.0) && near(inv.slot(0).kg, 10.0) && near(inv.slot(1).kg, 10.0) && near(inv.slot(2).kg, 5.0) &&
            inv.usedSlots() == 3, "25 kg of iron: two full slots and one of 5 kg");
        check(near(inv.add("iron", 3.0), 3.0) && near(inv.slot(2).kg, 8.0) && inv.usedSlots() == 3, "3 kg more tops the part-full slot up");
        check(inv.add("water", 5.0) == 0.0 && inv.add("nothing_like_it", 5.0) == 0.0 && inv.room("water") == 0.0, "no liquids, nothing unknown");
        check(near(inv.room("iron"), 370.0 - 28.0) && near(inv.add("iron", 1000.0), 342.0) && near(inv.totalKg(), 370.0) && inv.room("iron") == 0.0,
            "it fills to 370 kg and no more");
        inv.clear();
        inv.add("iron", 25.0);
        check(near(inv.remove("iron", 7.0), 7.0) && inv.slot(2).empty() && near(inv.slot(1).kg, 8.0) && near(inv.amountOf("iron"), 18.0),
            "taking 7 kg out empties the last slot first");
        inv.clear();
        inv.setSlot(5, "ice", 4.0);
        inv.move(5, inventory::hotbarIndex(0));
        check(inv.slot(5).empty() && inv.slot(32).material == "ice" && near(inv.slot(32).kg, 4.0), "dragged onto an empty hotbar slot: moved");
        inv.setSlot(0, "iron", 10.0);
        inv.move(0, 32);
        check(inv.slot(0).material == "ice" && inv.slot(32).material == "iron", "onto another solid: swapped");
        inv.setSlot(10, "iron", 6.0);
        inv.setSlot(11, "iron", 7.0);
        inv.move(10, 11);
        check(near(inv.slot(11).kg, 10.0) && near(inv.slot(10).kg, 3.0), "onto the same solid: topped up to 10 kg, the rest left");
        inv.setSlot(20, "iron", 9.0);
        check(inv.split(20, 21) && near(inv.slot(20).kg, 4.5) && near(inv.slot(21).kg, 4.5) && !inv.split(20, 21), "split in half, into an empty slot only");
        check(!inv.setSlot(3, "water", 5.0) && inv.setSlot(3, "iron", 25.0) && near(inv.slot(3).kg, 10.0), "a loaded slot: solids only, 10 kg at most");
    }

    // ---- by hand, from a crate ----
    {
        station st(&tm);
        st.appendNewIsoLevel(6, 6, 64, "floor");
        isometricLevel& l = *st.getIsoLevel(0);
        put(l, 3, 3, "crate", "@iron=450");
        tileObject* crate = find(l, 3, 3, "crate");
        inventory inv;
        check(crate && near(carrying::take(*crate, inv, "iron", 10.0), 10.0) && near(storage::amountOf(*crate, "iron"), 440.0) &&
            near(inv.amountOf("iron"), 10.0), "take 10 kg of iron out of the crate");
        check(near(carrying::take(*crate, inv, "iron", 440.0), 360.0) && near(storage::amountOf(*crate, "iron"), 80.0), "take all: only what fits (360 kg more)");
        check(near(carrying::put(*crate, inv, "iron", 25.0), 25.0) && near(storage::amountOf(*crate, "iron"), 105.0) && near(inv.amountOf("iron"), 345.0),
            "put 25 kg back");
        check(carrying::take(*crate, inv, "ice", 10.0) == 0.0, "nothing of what it doesn't hold");
    }

    // ---- walking ----
    {
        station st(&tm);
        st.appendNewIsoLevel(10, 10, 64, "floor");
        isometricLevel& l = *st.getIsoLevel(0);
        // a wall along x = 4.5 (the lower right edges of x = 4), a door at y = 5, a breach at y = 8
        for (int y = 1; y <= 10; y++)
            if (y != 5)
                put(l, 4, y, "wallLR");
        check(put(l, 4, 5, "doorLR"), "a door where the wall has a gap");
        l.setDamage(find(l, 4, 8, "wallLR"), 1.0);
        put(l, 7, 2, "generator");
        put(l, 7, 4, "light");
        put(l, 7, 6, "cable");
        l.levelTiles[l.coords2TileIndex(9, 9)].removeTopObject();
        l.levelTiles[l.coords2TileIndex(8, 9)].removeTopObject();    // bare below 8,8
        l.levelTiles[l.coords2TileIndex(10, 7)].removeTopObject();   // bare beyond the frame
        l.levelTiles[l.coords2TileIndex(9, 7)].removeTopObject();
        put(l, 9, 7, "frame");
        check(walking::walkable(l, { 5, 5 }) && !walking::walkable(l, { 7, 2 }) && !walking::walkable(l, { 7, 4 }) && walking::walkable(l, { 7, 6 }),
            "a floor: yes; with a generator or a lamp on it: no; with a cable: yes");
        check(!walking::walkable(l, { 9, 9 }) && walking::walkable(l, { 9, 7 }) && !walking::walkable(l, { 0, 5 }) && !walking::walkable(l, { 11, 5 }),
            "a bare tile: no; a frame: yes; off the deck: no");
        check(walking::wallBetween(l, { 4, 2 }, 3) && walking::wallBetween(l, { 5, 2 }, 0) && !walking::wallBetween(l, { 4, 5 }, 3) &&
            !walking::wallBetween(l, { 4, 8 }, 3), "between tiles: a wall stops it (from either side), a door and a breach don't");

        player p;
        p.placed = true;
        p.position = { 3.f, 2.f };
        walkFor(p, l, { 1.f, 0.f }, 3.f);
        check(p.position.x > 4.5f - player::radius - 0.06f && p.position.x < 4.5f - player::radius + 1e-3f && near(p.position.y, 2.0, 1e-4),
            "walking into the wall: stopped against it (x " + f(p.position.x, 3) + ")");
        walkFor(p, l, { 1.f, 1.f }, 1.f);
        check(p.position.x < 4.5f - player::radius + 1e-3f && p.position.y > 2.5f, "walking along it at a slant: it slides (y " + f(p.position.y) + ")");
        p.position = { 3.f, 5.f };
        walkFor(p, l, { 1.f, 0.f }, 1.5f);
        check(p.position.x > 5.5f, "through the door (x " + f(p.position.x) + ")");
        p.position = { 3.f, 8.f };
        walkFor(p, l, { 1.f, 0.f }, 1.5f);
        check(p.position.x > 5.5f, "through the breach (x " + f(p.position.x) + ")");
        p.position = { 5.f, 2.f };
        walkFor(p, l, { 1.f, 0.f }, 2.f);
        check(p.position.x < 6.5f - player::radius + 1e-3f && p.position.x > 6.2f, "stopped by the generator (x " + f(p.position.x, 3) + ")");
        p.position = { 5.f, 6.f };
        walkFor(p, l, { 1.f, 0.f }, 1.f);
        check(p.position.x > 7.f, "over the cable (x " + f(p.position.x) + ")");
        p.position = { 8.f, 7.f };
        walkFor(p, l, { 1.f, 0.f }, 1.f);
        check(p.position.x > 8.9f && p.position.x < 9.5f - player::radius + 1e-3f, "onto the frame, and stopped at its edge (bare beyond: x " + f(p.position.x, 3) + ")");
        p.position = { 8.f, 8.f };
        walkFor(p, l, { 0.f, 1.f }, 1.f);
        check(p.position.y < 8.5f - player::radius + 1e-3f, "stopped at a bare tile (y " + f(p.position.y, 3) + ")");
        check(p.facing.y > 0.99f && std::abs(p.facing.x) < 1e-3f, "it faces the way it last moved");
        // something built where it stands: it walks out of it
        p.position = { 6.f, 9.f };
        put(l, 6, 9, "heater");
        check(!walking::fits(l, p.position, player::radius), "a heater built where it stands: it doesn't fit there");
        walkFor(p, l, { -1.f, 0.f }, 1.f);
        check(p.position.x < 5.5f && walking::fits(l, p.position, player::radius), "it walks out of it (x " + f(p.position.x) + ")");

        // the tiles it is over, in drawing order
        const std::vector<sf::Vector2i> one = walking::tilesUnder(l, { 5.f, 5.f }, player::radius);
        const std::vector<sf::Vector2i> four = walking::tilesUnder(l, { 5.4f, 5.4f }, player::radius);
        check(one.size() == 1 && four.size() == 4 && four.back() == sf::Vector2i(6, 6) && four.front() == sf::Vector2i(5, 5),
            "the tiles under it: 1 in a tile's middle, 4 at its corner (the last drawn last)");
        check(p.reaches(0, 0, { 4, 9 }) && !p.reaches(0, 0, { 3, 9 }) && !p.reaches(1, 0, { 4, 9 }) && !p.reaches(0, 1, { 4, 9 }),
            "it reaches the tiles next to it, on its own vessel and deck");
    }

    // ---- the content field ----
    {
        const tileTypeInfo* door = findTileType("doorUL");
        check(door && door->passable && door->layer == tileLayer::wall && findTileType("doorLR") && findTileType("doorLR")->passable &&
            !findTileType("wallUL")->passable, "doors are passable walls; walls aren't");
        check(findTileType("cable")->passable && findTileType("pipe")->passable && findTileType("tube")->passable, "cables, pipes and tubes are, by default");
        check(!findTileType("riser")->passable && !findTileType("light")->passable && !findTileType("crate")->passable && !findTileType("generator")->passable,
            "risers, lamps, crates and generators aren't");
        check(contentWriter::itemText(*door).find("passable = true") != std::string::npos &&
            contentWriter::itemText(*findTileType("cable")).find("passable") == std::string::npos, "written back only where it isn't the default");
        tileTypeInfo read;
        auto problems = content::readItemText("[item.x]\nname = \"X\"\nart = \"tiles/crate.png\"\npassable = true\n", "x", "test", read);
        check(read.passable, "passable = true read");
        tileTypeInfo flat;
        problems = content::readItemText("[item.y]\nname = \"Y\"\nlayer = \"floor\"\nart = \"tiles/floor64.png\"\npassable = true\n", "y", "test", flat);
        int warnings = 0;
        for (const auto& m : problems) warnings += !m.error && m.text.find("passable") != std::string::npos;
        check(warnings == 1, "passable on a floor: a warning");
    }

    // ---- the derelict start ----
    simulationManager sim;
    world w(tm, sim);
    vessel& home = w.add("playerTest", false);
    decks::derelictStation(home.layout);
    isometricLevel& low = *home.layout.getIsoLevel(0);
    check(find(low, 29, 25, "doorLR") && !find(low, 29, 25, "wallLR"), "the derelict room has a door to the annex");
    check(!walking::wallBetween(low, { 29, 25 }, 3) && walking::wallBetween(low, { 29, 24 }, 3), "the door lets it through; the wall beside it doesn't");
    player& you = w.character;
    check(you.placeAtStart(0, 0, low) && walking::fits(low, you.position, player::radius), "placed at the start, where it fits");
    check(you.reaches(0, 0, { 28, 26 }), "next to the crate of salvaged iron (at " + f(you.position.x, 0) + "," + f(you.position.y, 0) + ")");
    {
        // the annex can be reached on foot from the start
        std::set<std::pair<int, int>> seen{ { you.tile().x, you.tile().y } };
        std::deque<sf::Vector2i> todo{ you.tile() };
        while (!todo.empty())
        {
            const sf::Vector2i t = todo.front();
            todo.pop_front();
            for (int side = 0; side < 4; side++)
            {
                const sf::Vector2i n = t + footprint::step(side);
                if (seen.count({ n.x, n.y }) || !walking::walkable(low, n) || walking::wallBetween(low, t, side))
                    continue;
                seen.insert({ n.x, n.y });
                todo.push_back(n);
            }
        }
        check(seen.count({ 31, 24 }) == 1, "the annex is a walk away (" + std::to_string(seen.size()) + " tiles reachable)");
    }

    // ---- saved and loaded ----
    fs::create_directories(cases);
    fs::current_path(cases);
    gameManager files;
    you.carried.add("iron", 23.5);
    you.carried.setSlot(inventory::hotbarIndex(2), "ice", 6.0);
    you.torch = true;
    you.inHand = 2;
    you.position = { 27.25f, 25.5f };
    you.facing = { 0.f, -1.f };
    worldFiles::save(w, files);
    you.carried.clear();
    you.torch = false;
    you.position = { 1.f, 1.f };
    const bool loaded = worldFiles::load(w, files, tm);
    player& back = w.character;
    check(loaded && back.placed && back.vessel == 0 && back.deck == 0 && near(back.position.x, 27.25, 1e-4) && near(back.position.y, 25.5, 1e-4),
        "saved and loaded: where it stands");
    check(back.torch && back.inHand == 2 && near(back.facing.y, -1.0, 1e-4), "its torch on, slot 3 in hand, facing the way it did");
    check(near(back.carried.amountOf("iron"), 23.5) && back.carried.slot(34).material == "ice" && near(back.carried.slot(34).kg, 6.0) &&
        back.carried.usedSlots() == 4, "and what it carries, slot by slot");

    std::cout << (failures == 0 ? "ALL PASSED" : "SOME FAILED") << ", failures=" << failures << std::endl;
    return failures == 0 ? 0 : 1;
}
