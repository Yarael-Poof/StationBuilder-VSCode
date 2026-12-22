// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from)
// levelling (terrain step 5c): building is refused only where rock reaches into the deck (floors over lower ground are
// fine); grounds' yields read from the content files; a tile cut to its nearest deck, the rock going into a container
// (waiting while there is no room); a neighbour levelled a deck higher, the lower tile left as a ramp up to it; filling
// taking rock back out of storage; and nothing filled into a deck where something is built
#include <iostream>
#include <filesystem>
#include <cmath>
#include "gameManager.h"
#include "tileCatalogue.h"
#include "content.h"
#include "decks.h"
#include "simulation.h"
#include "world.h"
#include "terrain.h"
#include "levelling.h"
#include "fixed_sizes.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << std::endl;
    if (!_ok) failures++;
}
static std::string f(double _x, int _d = 1) { char t[48]; snprintf(t, sizeof(t), "%.*f", _d, _x); return t; }
namespace fs = std::filesystem;
static const std::string game = SB_GAME_DIR;
static textureManager tm;

static tileObject* find(isometricLevel& _l, int _x, int _y, const char* _key)
{
    tileObject* found = nullptr;
    _l.levelTiles[_l.coords2TileIndex(_x, _y)].forEachObject([&](tileObject* _o) { if (_o->type && _o->type->key == _key && !_o->isPart()) found = _o; });
    return found;
}

int main()
{
    if (!fixedSizes::load(SB_WORK_DIR "/levelling_sizes")) return 1;   // (its sums are for containers, tanks and tubes of these sizes)
    fs::current_path(game);
    content::loadArt(tm);

    // ---- the grounds' yields ----
    const groundInfo* rock = findGround("rock");
    const groundInfo* iron = findGround("ironRock");
    const groundInfo* regolith = findGround("regolith");
    check(rock && iron && regolith && rock->yields == "rock" && iron->yields == "stonyiron_chunk" && regolith->yields == "regolith" &&
        findMaterial("rock") && findMaterial("regolith"), "grounds yield materials: rock -> Rock, iron rock -> stonyiron_chunk, regolith -> Regolith");
    if (!rock)
        return 1;

    // a body with a slope: 8 x 8 tiles, its corners rising a half step a tile to the right (1 at the left edge, 9 at the
    // right), of rock; 5 decks over it, all area
    simulationManager sim;
    world w(tm, sim);
    vessel& body = w.add("slope", false);
    body.kind = bodyKind::surface;
    for (int k = 0; k < 5; k++)
    {
        body.layout.appendNewIsoLevel(8.f, 8.f, 64.f, "");
        decks::addArea(*body.layout.getIsoLevel(float(k)), sf::Vector2i(1, 1), sf::Vector2i(8, 8));
    }
    terrain& ground = *body.makeGround();
    ground.create(8, 8, 10);
    for (int j = 0; j <= 8; j++)
        for (int i = 0; i <= 8; i++)
            ground.setCorner(i, j, 1 + i);
    const std::uint8_t rockNumber = ground.groundNumber("rock");
    for (int y = 1; y <= 8; y++)
        for (int x = 1; x <= 8; x++)
            ground.fillColumn(x, y, rockNumber);
    ground.changed();
    check(body.ticking, "the body ticks (it is the player's, in the home region)");
    isometricLevel& deck1 = *body.layout.getIsoLevel(1.f);
    isometricLevel& deck2 = *body.layout.getIsoLevel(2.f);
    isometricLevel& deck3 = *body.layout.getIsoLevel(3.f);

    // ---- building on terrain ----
    // tile 4,3: corners 4 and 5, rock up to half step 5 (deck 2 holds its top)
    check(deck1.rockIn({ 4, 3 }) && !deck1.addObjectToTile(sf::Vector2f(4, 3), "floor"), "a floor refused where rock is in the deck (deck 1 of tile 4,3)");
    check(deck2.rockIn({ 4, 3 }) && !deck2.addObjectToTile(sf::Vector2f(4, 3), "floor"), "and where the slope's top reaches into the deck (deck 2)");
    check(!deck3.rockIn({ 4, 3 }) && deck3.addObjectToTile(sf::Vector2f(4, 3), "floor"), "a floor over lower ground is fine (deck 3)");
    deck3.removeTopObjectFromTile(sf::Vector2f(4, 3));

    // ---- levelling: cutting ----
    levellingSystem& levelling = body.levelling;
    {
        const levelPlan p = levelling.plan({ 4, 3 });
        check(p.problem.empty() && p.height == 4 && p.moves.size() == 1 && p.moves[0].cut && p.moves[0].material == "rock" &&
            std::abs(p.moves[0].kg - rock->kg) < 1e-6, "tile 4,3 (corners 4, 5): cut to deck 2, one cell of rock (" + f(p.cutKg() / 1000.0) + " t)");
    }
    check(!levelling.mark({ 1, 9 }) && !levelling.mark({ 9, 1 }), "nothing marked off the terrain");
    check(levelling.mark({ 4, 3 }) && levelling.marked({ 4, 3 }) && !levelling.mark({ 4, 3 }), "tile 4,3 marked (once)");
    for (int i = 0; i < 30; i++) sim.step();
    check(levelling.jobs().size() == 1 && levelling.jobs()[0].waitingFor == "rock" && levelling.jobs()[0].waitingForRoom &&
        levelling.jobs()[0].progress() == 0.0, "no container: it waits for room for the rock");

    // a cargo container on deck 2 at 1,7 (rock there only up to half step 3)
    check(deck2.addObjectToTile(sf::Vector2f(1, 7), "floor") && deck2.addObjectToTile(sf::Vector2f(2, 7), "floor") &&
        deck2.addObjectToTile(sf::Vector2f(1, 7), "cargoContainer"), "a cargo container put on deck 2");
    tileObject* store = find(deck2, 1, 7, "cargoContainer");
    if (!store)
        store = find(deck2, 2, 7, "cargoContainer");
    if (!store)
    {
        check(false, "the cargo container is found");
        return 1;
    }
    int steps = 0;
    while (!levelling.jobs().empty() && steps < 1000) { sim.step(); steps++; }
    const std::array<int, 4> c43 = ground.cornersOf(4, 3);
    check(levelling.jobs().empty() && levelling.level({ 4, 3 }) && c43[0] == 4 && c43[2] == 4 && ground.cell(4, 3, 4) == 0 && ground.cell(4, 3, 3) == rockNumber,
        "levelled in " + f(steps * sim.tickLength) + " s: flat at half step 4, the cell over it cut");
    check(std::abs(storage::amountOf(*store, "rock") - rock->kg) < 1e-3, "the rock in the container (" + f(storage::amountOf(*store, "rock") / 1000.0) + " t)");
    check(!deck2.rockIn({ 4, 3 }) && deck1.rockIn({ 4, 3 }), "deck 2 there is clear of rock now; deck 1 still holds it");

    // ---- something built in the way of filling ----
    check(deck2.addObjectToTile(sf::Vector2f(4, 3), "floor"), "a floor built on the levelled tile (deck 2)");
    {
        // levelling 5,3 (corners 4, 6 now) to deck 3 would raise the corner it shares with 4,3 and fill rock into deck 2
        const levelPlan p = levelling.plan({ 5, 3 });
        check(p.height == 6 && !p.problem.empty() && !levelling.mark({ 5, 3 }), "tile 5,3 can't be levelled to deck 3 while 4,3's floor is in the way (" + p.problem + ")");
    }
    deck2.removeTopObjectFromTile(sf::Vector2f(4, 3));

    // ---- a terrace a deck higher: the lower tile becomes a ramp ----
    // two more containers, and all three filled with rock (60 t)
    std::vector<tileObject*> stores = { store };
    for (int y : { 5, 3 })
    {
        deck2.addObjectToTile(sf::Vector2f(1, float(y)), "floor");
        deck2.addObjectToTile(sf::Vector2f(2, float(y)), "floor");
        deck2.addObjectToTile(sf::Vector2f(1, float(y)), "cargoContainer");
        if (tileObject* more = find(deck2, 1, y, "cargoContainer"); more)
            stores.push_back(more);
        else if (tileObject* other = find(deck2, 2, y, "cargoContainer"); other)
            stores.push_back(other);
    }
    for (tileObject* s : stores)
        storage::put(*s, *findMaterial("rock"), 20000.0);
    auto rockStored = [&]() { double kg = 0.0; for (tileObject* s : stores) kg += storage::amountOf(*s, "rock"); return kg; };
    check(stores.size() == 3 && std::abs(rockStored() - 60000.0) < 1e-3, "three containers of rock: " + f(rockStored() / 1000.0) + " t");
    {
        const levelPlan p = levelling.plan({ 5, 3 });
        check(p.problem.empty() && p.fillKg() > 0.0 && p.cutKg() == 0.0, "5,3 to deck 3: fills " + f(p.fillKg() / 1000.0) + " t of rock, cuts none");
        check(levelling.mark({ 5, 3 }), "5,3 marked");
        steps = 0;
        while (!levelling.jobs().empty() && steps < 2000) { sim.step(); steps++; }
        const std::array<int, 4> c = ground.cornersOf(4, 3);
        check(levelling.jobs().empty() && levelling.level({ 5, 3 }) && !levelling.level({ 4, 3 }) && c[0] == 4 && c[1] == 6 && c[2] == 6 && c[3] == 4,
            "5,3 flat at deck 3; 4,3 a ramp up to it (corners " + std::to_string(c[0]) + "," + std::to_string(c[1]) + "," + std::to_string(c[2]) + "," + std::to_string(c[3]) + ")");
        check(std::abs(rockStored() - (60000.0 - p.fillKg())) < 1e-3 && ground.cell(4, 3, 4) == rockNumber && ground.cell(4, 3, 5) == rockNumber,
            "the fill came out of the containers (" + f(rockStored() / 1000.0) + " t left); 4,3's column filled to its new top");
        check(deck2.rockIn({ 4, 3 }) && !deck3.rockIn({ 5, 3 }), "the ramp isn't built on at deck 2; deck 3 over 5,3 is clear");
        // the ramp levelled again: its corners average deck 2.5, so it rises to deck 3 and joins the terrace
        const levelPlan again = levelling.plan({ 4, 3 });
        check(again.problem.empty() && again.height == 6 && again.cutKg() == 0.0, "the ramp levelled again would join the terrace at deck 3");
    }

    // ---- short of rock: it waits ----
    {
        for (tileObject* s : stores)
            storage::empty(*s);
        // 7,6 (corners 7, 8): to deck 4 fills its neighbours' raised corners
        const levelPlan p = levelling.plan({ 7, 6 });
        check(p.problem.empty() && p.height == 8 && p.fillKg() > 0.0, "7,6 to deck 4 fills " + f(p.fillKg() / 1000.0) + " t");
        levelling.mark({ 7, 6 });
        for (int i = 0; i < 20; i++) sim.step();
        check(levelling.jobs().size() == 1 && levelling.jobs()[0].waitingFor == "rock" && !levelling.jobs()[0].waitingForRoom, "an empty container: it waits for rock");
        levelling.cancel({ 7, 6 });
        check(levelling.jobs().empty(), "called off");
    }

    // ---- the debug landing: straight to a planet ----
    {
        simulationManager sim2;
        world w2(tm, sim2);
        vessel& home = w2.add("home", false);
        decks::derelictStation(home.layout);
        for (int i = 0; i < 3; i++) sim2.step();
        const regionKindInfo* dusty = findRegionKind("dusty_moon");
        std::string why;
        const int n = dusty ? w2.debugLand(*dusty, &why) : -1;
        check(n >= 0, "debug landing on a dusty moon (" + why + ")");
        if (n >= 0)
        {
            vessel& ship = w2.at(n);
            const vessel* site = w2.surfaceOf(ship.region);
            check(ship.ship && ship.onGrid && site && w2.regionAt(ship.region).kind == "dusty_moon" && !w2.overlapping(ship, ship.gridOffset, ship.deckOffset, 0),
                "a ship down on the site's ground at " + std::to_string(ship.gridOffset.x) + "," + std::to_string(ship.gridOffset.y) + " (deck offset " +
                std::to_string(ship.deckOffset) + ")");
            const int regions = w2.regionCount();
            check(w2.debugLand(*dusty, &why) == n && w2.regionCount() == regions && ship.onGrid, "again: the same ship and region, down again");
            for (int i = 0; i < 20; i++) sim2.step();
            check(ship.onGrid && ship.ticking, "it stays down, ticking");

            // ---- what is marked, saved and loaded ----
            vessel& siteBody = *const_cast<vessel*>(site);
            const int repairsMarked = home.repairs.markArea(0, { 1, 1 }, { 60, 60 });
            // two tiles of the site with rock to cut, away from the ship
            std::vector<sf::Vector2i> picked;
            const sf::Vector2i mid((siteBody.ground->width() + 1) / 2, (siteBody.ground->depth() + 1) / 2);
            for (int r = 30; r < 120 && picked.size() < 2; r++)
                for (int k = -r; k <= r && picked.size() < 2; k += 7)
                {
                    const sf::Vector2i t = mid + sf::Vector2i(k, r);
                    const levelPlan p = siteBody.levelling.plan(t);
                    if (!siteBody.levelling.level(t) && p.problem.empty() && p.cutKg() > 0.0 && siteBody.levelling.mark(t))
                        picked.push_back(t);
                }
            tileObject bin(&tm, "cargoContainer");
            siteBody.levelling.setMoreStores([&](std::vector<tileObject*>& _list) { _list.push_back(&bin); });
            for (int i = 0; i < 15; i++) sim2.step();
            const bool partway = !siteBody.levelling.jobs().empty() && siteBody.levelling.jobs()[0].started && siteBody.levelling.jobs()[0].progress() > 0.0;
            const double movedBefore = partway ? siteBody.levelling.jobs()[0].moved[0] : 0.0;
            check(repairsMarked > 0 && picked.size() == 2 && partway, std::to_string(repairsMarked) + " things marked for repair at home; 2 site tiles marked for levelling, the first " +
                f(movedBefore / 1000.0) + " t along");
            const std::string siteName = siteBody.name;
            const std::string savedAt = std::string(SB_WORK_DIR) + "/levelling_cases";
            fs::create_directories(savedAt);
            fs::current_path(savedAt);
            {
                gameManager files;
                worldFiles::save(w2, files);
                const bool loaded = worldFiles::load(w2, files, tm);
                vessel* back = nullptr;
                for (int i = 0; i < w2.count(); i++)
                    if (w2.at(i).name == siteName)
                        back = &w2.at(i);
                check(loaded && back && w2.home().repairs.jobs().size() == size_t(repairsMarked), "loaded: the repairs marked again (" +
                    std::to_string(w2.home().repairs.jobs().size()) + ")");
                const bool jobsBack = back && back->levelling.jobs().size() == 2 && back->levelling.jobs()[0].tile == picked[0] &&
                    back->levelling.jobs()[1].tile == picked[1];
                check(jobsBack && back->levelling.jobs()[0].started && std::abs(back->levelling.jobs()[0].moved[0] - movedBefore) < 1.0 &&
                    !back->levelling.jobs()[1].started, "the levelling marked again, the first as far along as it was (" +
                    (jobsBack ? f(back->levelling.jobs()[0].moved[0] / 1000.0) : std::string("-")) + " t), the second not started");
            }
            fs::current_path(game);
        }
    }

    std::cout << (failures == 0 ? "ALL PASSED" : std::to_string(failures) + " FAILED") << std::endl;
    return failures == 0 ? 0 : 1;
}
