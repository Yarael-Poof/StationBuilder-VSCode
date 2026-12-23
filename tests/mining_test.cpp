// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// ship mining step 1: a sub-surface laser on a ship parked beside an asteroid cuts it away. each cut's rock matches the
// yields it gives; the terrain stays whole (columns filled to their drawn tops, none left under its foot); it works only
// parked, in reach, switched on, whole and powered. what it cuts floats loose until a limpet fetches it: with none it stops
// at a pile. the limpet flies clear of the ground in eighths of a turn, on its own battery, and nothing is ever lost:
// cut = loose + carried + aboard, through a full container, the ship leaving, and saving and loading
#include <iostream>
#include <filesystem>
#include <cmath>
#include <map>
#include "small_ship.h"
#include "gameManager.h"
#include "tileCatalogue.h"
#include "content.h"
#include "contentWriter.h"
#include "decks.h"
#include "simulation.h"
#include "world.h"
#include "terrain.h"
#include "mining.h"
#include "limpets.h"
#include <set>
#include "mining_ship.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << std::endl;
    if (!_ok) failures++;
}
static std::string f(double _x, int _d = 1) { char t[48]; snprintf(t, sizeof(t), "%.*f", _d, _x); return t; }
namespace fs = std::filesystem;
static textureManager tm;

static std::map<std::string, double> yieldsIn(const terrain& _g, double* _kg = nullptr)
{
    std::map<std::string, double> all;
    for (int y = 1; y <= _g.depth(); y++)
        for (int x = 1; x <= _g.width(); x++)
            for (int z = 0; z < _g.height(); z++)
                if (const std::uint8_t c = _g.cell(x, y, z))
                    if (const groundInfo* info = findGround(_g.groundKey(c)))
                    {
                        all[info->yields] += info->kg;
                        if (_kg) *_kg += info->kg;
                    }
    return all;
}
// every column's rock reaches its drawn top and no higher, and it is above its foot
static bool whole(const terrain& _g)
{
    for (int y = 1; y <= _g.depth(); y++)
        for (int x = 1; x <= _g.width(); x++)
        {
            if (!_g.hasGround(x, y)) continue;
            const std::array<int, 4> t = _g.topOf(x, y);
            if (_g.columnTop(x, y) != *std::max_element(t.begin(), t.end()) || _g.baseOf(x, y) <= _g.bottomOf(x, y)) return false;
        }
    return true;
}

int main()
{
    fs::current_path(SB_GAME_DIR);
    content::loadArt(tm);
    const tileTypeInfo* type = findTileType("miningLaser");
    check(type && type->mining.isLaser() && type->mining.reach > 0.0, "the sub-surface laser is read from the content files");
    if (!type) return 1;
    check(contentWriter::itemText(*type).find("mining = {") != std::string::npos, "the editor writes its mining field");

    // ---- cutting asteroids up, piece by piece, to nothing ----
    const std::vector<std::pair<std::string, double>> mix = { { "rock", 70 }, { "ironRock", 22 }, { "iceRock", 8 } };
    int wrong = 0, unwhole = 0, unfinished = 0, caves = 0, most = 0;
    double heaviest = 0.0;
    for (std::uint32_t s = 1; s <= 60; s++)
    {
        terrain g;
        caves += terrainMaker::asteroid(g, s * 7919u, 6 + int(s % 9), mix).cave;
        const bool startsWhole = whole(g);
        std::map<std::string, double> before = yieldsIn(g), got;
        int cuts = 0;
        bool brokeUp = false;
        for (int y = 1; y <= g.depth(); y++)
            for (int x = 1; x <= g.width(); x++)
                while (g.hasGround(x, y) && cuts < 100000)
                {
                    const miningCut c = miningSystem::planCut(g, { x, y });
                    if (c.empty()) { cuts = 100000; break; }
                    most = std::max(most, int(c.cells.size()));
                    heaviest = std::max(heaviest, c.kg);
                    miningSystem::apply(g, c);
                    for (const auto& [m, kg] : c.yields) got[m] += kg;
                    if (startsWhole && cuts % 25 == 0 && !whole(g)) brokeUp = true;
                    cuts++;
                }
        unwhole += brokeUp;
        double left = 0.0;
        yieldsIn(g, &left);
        unfinished += left > 0.0;
        for (const auto& [m, kg] : before)
            wrong += std::abs(kg - got[m]) > 1.0;
    }
    check(unfinished == 0, "60 asteroids (" + std::to_string(caves) + " with caves) can each be cut away to nothing");
    check(wrong == 0, "what the cuts gave is all the rock that was there, of each kind");
    check(unwhole == 0, "their terrain stays whole on the way");
    std::cout << "     (the biggest cut: " << most << " cells, the heaviest " << f(heaviest / 1000.0) << " t)" << std::endl;

    // ---- a ship parked beside one ----
    simulationManager sim;
    world w(tm, sim);
    vessel& home = w.add("home", false);
    decks::derelictStation(home.layout);
    const vec2 aim = w.gridCorner(0) + vec2(120.0, 20.0) * shipTuning::tileMetres;
    vessel& rock = w.addAsteroid(0, 7919u * 3u, 12, mix, &aim);
    vessel& ship = w.newShip(smallShip::layout);
    tileObject *laser = nullptr, *store = nullptr;
    check(miningShip::fit(ship, laser, store), "a laser and a bulk container put on the starter ship's frames");
    if (!laser || !store) return 1;
    for (int i = 0; i < 10; i++) sim.step();
    auto state = [&]() { return ship.mining.laserOf(*laser); };
    check(state() && state()->status == miningStatus::off, "placed switched off");
    laser->setSetting("on", 1.0);
    ship.layout.getIsoLevel(0.f)->markChanged();
    for (int i = 0; i < 10; i++) sim.step();
    check(state()->status == miningStatus::notParked, "in flight it doesn't work");
    ship.flight.holdHere();
    check(miningShip::parkBeside(w, ship, rock), "parked beside the asteroid");
    // (everything in its containers: the starter ship's crate takes some too)
    auto stored = [](vessel& _v) {
        double kg = 0.0;
        for (int lv = 0; lv < _v.layout.getLayerListSize(); lv++)
            for (const tile& t : _v.layout.getIsoLevel(float(lv))->levelTiles)
                t.forEachObject([&](tileObject* _o) { if (!_o->isPart() && storage::isStore(*_o)) kg += storage::usedKg(*_o); });
        return kg;
    };
    auto rockLeft = [](vessel& _rock) { double kg = 0.0; yieldsIn(*_rock.ground, &kg); return kg; };
    auto loose = [&]() { double kg = 0.0; for (const orePiece& p : w.pieces.all()) kg += p.kg; return kg; };
    auto carried = [](vessel& _v) { double kg = 0.0; for (const limpet& l : _v.limpets.limpets()) kg += l.kg; return kg; };
    const std::uint64_t was = rock.ground->revision();
    const double massBefore = rockLeft(rock);
    // cut = loose + carried + aboard
    auto allThere = [&](vessel& _ship, vessel& _rock) { return std::abs(massBefore - rockLeft(_rock) - loose() - carried(_ship) - stored(_ship)) < 5.0; };
    for (int i = 0; i < 20; i++) sim.step();
    check(state()->status == miningStatus::cutting && state()->powerShare > 0.8, std::string("it cuts (") + miningStatusName(state()->status) + ", " +
        f(100.0 * state()->powerShare, 0) + "% power, a cut of " + f(state()->cut.kg / 1000.0) + " t)");
    int steps = 0;
    while (rock.ground->revision() == was && steps < 5000) { sim.step(); steps++; }
    check(rockLeft(rock) < massBefore && std::abs(loose() - (massBefore - rockLeft(rock))) < 1.0 && stored(ship) == 0.0, "a cut in " + f(steps * sim.tickLength, 0) +
        " s: " + f((massBefore - rockLeft(rock)) / 1000.0) + " t off the asteroid, floating as " + std::to_string(w.pieces.all().size()) + " loose pieces");
    bool overGround = true;
    for (const orePiece& p : w.pieces.all()) overGround = overGround && p.height > w.topAt(0, p.at) && p.kg <= limpetTuning::pieceKg + 1e-6;
    check(overGround, "each over the ground, and no more than 4 t");

    // ---- no limpet: the pieces pile up, and it stops ----
    steps = 0;
    while (state()->status != miningStatus::piledUp && steps < 20000) { sim.step(); steps++; }
    sim.step(); sim.step();
    check(state()->status == miningStatus::piledUp && state()->idle && int(w.pieces.all().size()) >= limpetTuning::pileLimit && allThere(ship, rock),
        "with no limpet it stops at " + std::to_string(w.pieces.all().size()) + " loose pieces, its power off");

    // ---- a limpet bay: its drone fetches them ----
    check(ship.layout.getIsoLevel(0.f)->addObjectToTile(sf::Vector2f(15, 15), "limpetBay"), "a limpet bay put on, with no cable");
    tileObject* bay = miningShip::bayOf(ship);
    if (!bay) return 1;
    auto drone = [&]() { return ship.limpets.limpetOf(*bay); };
    std::set<int> headings;
    int low = 0, jumps = 0, turned = 0, trips = 0, moving = 0;
    sf::Vector2<double> before;
    bool wasOut = false, cutAgain = false;
    double least = 1e9;
    auto watch = [&]() {
        const limpet* l = drone();
        if (!l) return;
        const sf::Vector2<double> d = l->at - l->was;
        const double far = std::hypot(d.x, d.y);
        if (l->out && wasOut)
        {
            // never quicker than it can go, and only along eighths of a turn (a tick that turns a corner has some of each)
            jumps += far > bay->type->limpet.speed * sim.tickLength + 1e-6;
            if (far > 1e-6)
            {
                moving++;
                headings.insert(l->heading);
                const double ax = std::abs(d.x), ay = std::abs(d.y);
                turned += ax > 1e-6 && ay > 1e-6 && std::abs(ax - ay) > 1e-6;
                // over the asteroid: clear of its rock
                const sf::Vector2i on(int(std::lround(l->at.x)) - rock.gridOffset.x, int(std::lround(l->at.y)) - rock.gridOffset.y);
                if (rock.ground->inside(on.x, on.y) && rock.ground->hasGround(on.x, on.y))
                    low += l->height < rock.ground->columnTop(on.x, on.y) + rock.deckOffset * 2;
            }
        }
        if (l->out && !wasOut) trips++;
        wasOut = l->out;
        least = std::min(least, l->battery);
        cutAgain = cutAgain || state()->status == miningStatus::cutting;
    };
    bool balanced = true;
    steps = 0;
    while (drone() == nullptr || (drone()->status != limpetStatus::noRoom && steps < 30000))
    {
        sim.step(); steps++; watch();
        if (steps % 20 == 0) balanced = balanced && allThere(ship, rock);
    }
    check(trips > 5 && stored(ship) > 40000.0, std::to_string(trips) + " trips filled the containers with " + f(stored(ship) / 1000.0) + " t in " + f(steps * sim.tickLength, 0) + " s");
    check(cutAgain, "and with the pile going down the laser cut on");
    check(balanced, "nothing lost on the way: cut = loose + carried + aboard");
    check(low == 0, "it flies clear of the asteroid's rock (" + std::to_string(low) + " of " + std::to_string(moving) + " ticks in it)");
    check(jumps == 0 && headings.size() >= 4 && turned * 4 < moving, "it moves smoothly, along eighths of a turn (" + std::to_string(headings.size()) + " headings; " + std::to_string(turned) +
        " of " + std::to_string(moving) + " ticks turning)");
    check(least > 0.0 && least < bay->type->limpet.batterySeconds, "its battery runs down as it flies, never flat (" + f(least, 0) + " s at the least)");

    // ---- switched off while it is out; the ship leaving ----
    for (int lv = 0; lv < ship.layout.getLayerListSize(); lv++)
        for (const tile& t : ship.layout.getIsoLevel(float(lv))->levelTiles)
            t.forEachObject([&](tileObject* _o) { if (!_o->isPart() && storage::isStore(*_o)) storage::empty(*_o); });
    const double gone = massBefore - rockLeft(rock) - loose() - carried(ship);   // (what was emptied out)
    auto stillThere = [&](vessel& _ship, vessel& _rock) { return std::abs(massBefore - gone - rockLeft(_rock) - loose() - carried(_ship) - stored(_ship)) < 5.0; };
    auto runTo = [&](limpetStatus _status) { int n = 0; while (drone()->status != _status && n < 3000) { sim.step(); n++; } return drone()->status == _status; };
    check(runTo(limpetStatus::going), "emptied: it goes out again");
    bay->setSetting("on", 0.0);
    int n = 0;
    while (drone()->out && n < 600) { sim.step(); n++; }
    for (int i = 0; i < 20; i++) sim.step();
    check(!drone()->out && drone()->status == limpetStatus::off, "switched off while out: it comes home");
    bay->setSetting("on", 1.0);
    check(runTo(limpetStatus::returning) && carried(ship) > 0.0, "back on: it is bringing a piece");
    const size_t piecesOut = w.pieces.all().size();
    const sf::Vector2i place = ship.gridOffset;
    w.leaveGrid(ship);
    sim.step();
    check(carried(ship) == 0.0 && w.pieces.all().size() == piecesOut + 1 && !drone()->out && drone()->status == limpetStatus::notParked && stillThere(ship, rock),
        "the ship leaves: the limpet is aboard, its piece and the others stay in the region");
    w.placeOnGrid(ship, place, 0);
    check(runTo(limpetStatus::returning), "parked again, it fetches on");

    // ---- saved and loaded, with it carrying a piece ----
    const double left = rockLeft(rock), looseBefore = loose() + carried(ship);
    const std::string shipName = ship.name, rockName = rock.name;
    const std::string savedAt = std::string(SB_WORK_DIR) + "/mining_cases";
    fs::create_directories(savedAt);
    fs::current_path(savedAt);
    {
        gameManager files;
        worldFiles::save(w, files);
        const bool loaded = worldFiles::load(w, files, tm);
        vessel *shipBack = nullptr, *rockBack = nullptr;
        for (int i = 0; i < w.count(); i++)
        {
            if (w.at(i).name == shipName) shipBack = &w.at(i);
            if (w.at(i).name == rockName) rockBack = &w.at(i);
        }
        fs::current_path(SB_GAME_DIR);
        check(loaded && shipBack && rockBack && std::abs(rockLeft(*rockBack) - left) < 1.0, "loaded: the asteroid as far cut as it was");
        if (!shipBack || !rockBack) return 1;
        check(looseBefore > 0.0 && std::abs(loose() - looseBefore) < 1.0, "and every loose piece, with the one it carried (" + f(loose() / 1000.0) + " t)");
        tileObject *laserBack = nullptr, *storeBack = nullptr;
        miningShip::find(*shipBack, laserBack, storeBack);
        tileObject* bayBack = miningShip::bayOf(*shipBack);
        check(laserBack && storeBack && bayBack, "the laser, the container and the limpet bay are there");
        if (!laserBack || !storeBack || !bayBack) return 1;
        n = 0;
        const double storedBack = stored(*shipBack);
        while (stored(*shipBack) <= storedBack && n < 1000) { sim.step(); n++; }
        check(stored(*shipBack) > storedBack && shipBack->mining.laserOf(*laserBack)->status == miningStatus::cutting, "both go on with their work");
        bayBack->setSetting("on", 0.0);
        for (int i = 0; i < 400 && (shipBack->limpets.limpetOf(*bayBack)->out || shipBack->limpets.limpetOf(*bayBack)->kg > 0.0); i++) sim.step();
        w.pieces.clear();

        // ---- moved while it cuts: it works on what is nearest from there ----
        sim.step();
        const sf::Vector2i wasAt = shipBack->mining.laserOf(*laserBack)->target;
        const sf::Vector2i parkedAt = shipBack->gridOffset;
        const std::uint64_t rockAt = rockBack->ground->revision();
        const miningLaser* moved = nullptr;
        // (tried further and further along, until other rock is the nearest)
        for (int k = 1; k <= 6 && (!moved || moved->target == wasAt || moved->status != miningStatus::cutting); k++)
            for (const sf::Vector2i& way : { sf::Vector2i(-1, 0), sf::Vector2i(1, 0), sf::Vector2i(0, -1) })
            {
                const sf::Vector2i to = parkedAt + way * k;
                if (moved && moved->target != wasAt && moved->status == miningStatus::cutting) break;
                if (w.overlapping(*shipBack, to, shipBack->deckOffset, shipBack->region)) continue;
                w.placeOnGrid(*shipBack, to, shipBack->deckOffset);
                sim.step();
                moved = shipBack->mining.laserOf(*laserBack);
            }
        check(rockBack->ground->revision() == rockAt, "(the rock itself unchanged meanwhile)");
        bool onTarget = false;
        if (moved)
            for (const miningCut::cell& c : moved->cut.cells)
                onTarget = onTarget || (std::abs(c.x - moved->target.x) <= 1 && std::abs(c.y - moved->target.y) <= 1);
        check(moved && moved->status == miningStatus::cutting && moved->target != wasAt && onTarget, "re-parked, it cuts what is nearest from there (" + std::string(moved ? miningStatusName(moved->status) : "no laser") + ", from " +
            std::to_string(wasAt.x) + "," + std::to_string(wasAt.y) + " to " + (moved ? std::to_string(moved->target.x) + "," + std::to_string(moved->target.y) : "") + (onTarget ? "" : ", its cut elsewhere") + ")");
        w.placeOnGrid(*shipBack, parkedAt, shipBack->deckOffset);

        // ---- switched off, broken, out of reach ----
        isometricLevel& deck = *shipBack->layout.getIsoLevel(0.f);
        laserBack->setSetting("on", 0.0);
        deck.markChanged();
        for (int i = 0; i < 5; i++) sim.step();
        check(shipBack->mining.laserOf(*laserBack)->status == miningStatus::off, "switched off, it stops");
        laserBack->setSetting("on", 1.0);
        deck.setDamage(laserBack, 1.0);
        for (int i = 0; i < 5; i++) sim.step();
        check(shipBack->mining.laserOf(*laserBack)->status == miningStatus::broken, "broken, it does nothing");
        deck.setDamage(laserBack, 0.0);
        w.placeOnGrid(*shipBack, shipBack->gridOffset + sf::Vector2i(60, 0), shipBack->deckOffset);
        for (int i = 0; i < 5; i++) sim.step();
        check(shipBack->mining.laserOf(*laserBack)->status == miningStatus::nothingInReach, "parked too far away, there is nothing in its reach");
    }

    std::cout << (failures == 0 ? "ALL PASSED" : std::to_string(failures) + " FAILED") << std::endl;
    return failures == 0 ? 0 : 1;
}
