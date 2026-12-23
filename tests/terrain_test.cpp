// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// terrain (step 1): grounds read from the content files (and what a bad one gets told); the store (corners shared by
// tiles, tops limited at cliffs, cells and their palette, columns); its file, read back the same (and a broken one
// refused); the test patch (the same seed the same, its cliff, cave, seams and skin); what is drawn of it (faces only
// where the ground drops, heights from the deck it is seen from); a body with terrain in the world: on the grid clear
// of the station, its mass and outline, the tiles it takes, saved and loaded
#include <iostream>
#include <filesystem>
#include <fstream>
#include <cmath>
#include <limits>
#include <map>
#include "gameManager.h"
#include "tileCatalogue.h"
#include "content.h"
#include "decks.h"
#include "simulation.h"
#include "world.h"
#include "terrain.h"
#include "terrainView.h"
#include "player.h"
#include "land_route.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << std::endl;
    if (!_ok) failures++;
}
static std::string f(double _x, int _d = 1) { char t[48]; snprintf(t, sizeof(t), "%.*f", _d, _x); return t; }
namespace fs = std::filesystem;
// a terrain's shape alone, for counting what is drawn of it: all one rock (nothing blended), nothing lying on it
static terrain shapeOf(terrain _t)
{
    const std::uint8_t rock = _t.groundNumber("rock");
    for (int y = 1; y <= _t.depth(); y++)
        for (int x = 1; x <= _t.width(); x++)
        {
            for (int z = 0; z < _t.height(); z++)
                if (_t.cell(x, y, z) != 0) _t.setCell(x, y, z, rock);
            _t.clearDetail(x, y);
        }
    _t.changed();
    return _t;
}
static const std::string game = SB_GAME_DIR;
static const std::string cases = SB_WORK_DIR "/terrain_cases";
static textureManager tm;

int main()
{
    fs::current_path(game);
    content::loadArt(tm);
    fs::create_directories(cases);

    // ---- grounds ----
    const groundInfo* regolith = findGround("regolith");
    const groundInfo* rock = findGround("rock");
    check(groundCatalogue().size() >= 4 && regolith && rock && findGround("ironRock") && findGround("iceRock"), std::to_string(groundCatalogue().size()) + " grounds read");
    check(regolith && regolith->name == "Regolith" && regolith->top == sf::Color(0xac, 0x96, 0x76) && regolith->face == sf::Color(0x8c, 0x7a, 0x64) &&
        regolith->kg == 8000.0, "regolith: its name, colours and mass");
    check(content::lastReport().grounds >= 4, "the report counts them");
    {
        const fs::path bad = fs::path(cases) / "bad";
        fs::remove_all(bad);
        fs::create_directories(bad / "content");
        for (const auto& e : fs::directory_iterator(game + "/content"))
            if (e.path().extension() == ".toml")
                fs::copy_file(e.path(), bad / "content" / e.path().filename());
        std::ofstream(bad / "content" / "zz_grounds.toml") <<
            "[ground.badColour]\ntop = \"red\"\nkg = 0\n\n[ground.plain]\ntop = \"#646464\"\nshine = 2\n";
        const content::report& r = content::load((bad / "content").string());
        int errors = 0, warnings = 0;
        for (const auto& m : r.messages)
            if (m.where.find("zz_grounds") != std::string::npos)
            {
                (m.error ? errors : warnings)++;
                std::cout << "    " << (m.error ? "error " : "warning ") << m.where << ": " << m.text << "\n";
            }
        const groundInfo* plain = findGround("plain");
        const groundInfo* badOne = findGround("badColour");
        check(errors == 2 && warnings == 1, "a bad ground: " + std::to_string(errors) + " errors (a colour, kg 0), " + std::to_string(warnings) + " warning (an unknown field)");
        check(plain && plain->name == "plain" && plain->face == sf::Color(80, 80, 80) && badOne && badOne->top == groundInfo().top && badOne->kg == groundInfo().kg,
            "no face colour: its top's, darker; what was wrong left at its default");
        content::load(game + "/content");
        check(findGround("regolith") && !findGround("plain"), "the game's own content loaded again");
    }

    // ---- the store ----
    {
        terrain t;
        t.create(4, 3, 8);
        check(t.width() == 4 && t.depth() == 3 && t.height() == 8 && t.baseOf(2, 2) == 0 && t.columnTop(2, 2) == 0 && !t.hasGround(1, 1), "a new terrain: flat, empty");
        t.setCorner(1, 1, 5);   // shared by tiles 1,1 (bottom), 2,1 (left), 1,2 (right), 2,2 (top)
        check(t.cornersOf(1, 1)[2] == 5 && t.cornersOf(2, 1)[3] == 5 && t.cornersOf(1, 2)[1] == 5 && t.cornersOf(2, 2)[0] == 5, "a corner is shared by the four tiles round it");
        check(t.topOf(1, 1)[2] == 3 && t.baseOf(1, 1) == 0, "a corner more than three half steps up: the tile's top stops at three (a cliff)");
        t.setCorner(1, 1, 99);
        check(t.corner(1, 1) == 8, "heights kept within the terrain");
        t.setCorner(1, 1, 2);
        const std::uint8_t r = t.groundNumber("rock"), g = t.groundNumber("regolith");
        check(r == 1 && g == 2 && t.groundNumber("rock") == 1 && t.groundKey(2) == "regolith" && t.groundKey(0).empty() && t.groundKey(9).empty(), "the palette: numbers for keys");
        t.fillColumn(1, 1, r);
        check(t.columnTop(1, 1) == 2 && t.cell(1, 1, 0) == r && t.cell(1, 1, 1) == r && t.cell(1, 1, 2) == 0 && t.solidWithin(1, 1, 1, 3) && !t.solidWithin(1, 1, 2, 8),
            "a column filled up to its top");
        t.setCell(1, 1, 0, 0);
        check(t.columnTop(1, 1) == 2 && t.cell(1, 1, 0) == 0 && t.hasGround(1, 1), "a cell emptied under the top: a cave");
        t.setCell(1, 1, 1, 77);
        check(t.cell(1, 1, 1) == 0, "a cell given a number not in the palette: nothing");
        check(t.cell(0, 1, 0) == 0 && t.cell(5, 1, 0) == 0 && t.cell(1, 1, -1) == 0 && t.cornersOf(9, 9)[0] == 0, "outside it: nothing");
    }

    // ---- the test patch ----
    terrain patch, again, other;
    terrainMaker::testPatch(patch, 32, 5);
    terrainMaker::testPatch(again, 32, 5);
    terrainMaker::testPatch(other, 32, 6);
    check(patch.sameAs(again) && !patch.sameAs(other), "the same seed: the same patch; another: another");
    {
        int cliffs = 0, caveCells = 0, iron = 0, skinOk = 0, columns = 0, solidToTop = 0;
        const std::uint8_t regolithN = patch.groundNumber("regolith"), ironN = patch.groundNumber("ironRock");
        int lowest = 99, highest = 0;
        for (int y = 1; y <= patch.depth(); y++)
            for (int x = 1; x <= patch.width(); x++)
            {
                const std::array<int, 4> c = patch.cornersOf(x, y), top = patch.topOf(x, y);
                const int lo = *std::min_element(c.begin(), c.end()), hi = *std::max_element(c.begin(), c.end());
                cliffs += hi - lo > terrainTuning::maxRise;
                lowest = std::min(lowest, lo);
                highest = std::max(highest, hi);
                const int drawnTop = *std::max_element(top.begin(), top.end());
                columns++;
                solidToTop += patch.columnTop(x, y) == drawnTop;
                skinOk += patch.cell(x, y, drawnTop - 1) == regolithN;
                for (int z = 0; z < patch.baseOf(x, y); z++)
                {
                    caveCells += patch.cell(x, y, z) == 0;
                    iron += patch.cell(x, y, z) == ironN;
                }
            }
        check(lowest >= 2 && highest > lowest + 6 && highest < patch.height(), "hills: from " + std::to_string(lowest) + " to " + std::to_string(highest) + " half steps");
        check(cliffs > 10, std::to_string(cliffs) + " tiles at a cliff (corners more than three half steps apart)");
        check(solidToTop == columns && skinOk == columns, "every column filled to its top as drawn, regolith on top");
        check(caveCells >= 10, "a cave: " + std::to_string(caveCells) + " empty cells under the surface");
        check(iron > 50, "seams of iron rock: " + std::to_string(iron) + " cells");
    }

    // ---- what lies on it ----
    {
        terrain t = patch;
        check(t.detailSeed() == patch.detailSeed() && t.clearedTiles().empty() && !t.detailCleared(3, 4), "nothing cleared of a new patch");
        const std::uint64_t before = t.revision();
        check(t.clearDetail(3, 4) && !t.clearDetail(3, 4) && !t.clearDetail(0, 4) && t.detailCleared(3, 4) && !t.detailCleared(4, 3) && t.clearedTiles().size() == 1 &&
            t.revision() == before && t.sameAs(patch), "a tile cleared, once; the ground itself unchanged");
        std::string error;
        terrain back;
        check(t.save(cases + "/cleared.dat", error) && back.load(cases + "/cleared.dat", error) && back.detailCleared(3, 4) && back.clearedTiles().size() == 1 &&
            back.detailSeed() == t.detailSeed(), "saved with it and read back");
        // a file from before it was kept (the same, without its end) still reads
        std::ifstream whole(cases + "/cleared.dat", std::ios::binary);
        const std::string bytes((std::istreambuf_iterator<char>(whole)), std::istreambuf_iterator<char>());
        std::ofstream(cases + "/older.dat", std::ios::binary).write(bytes.data(), std::streamsize(bytes.rfind("DET1")));
        terrain older, again;
        check(older.load(cases + "/older.dat", error) && older.sameAs(patch) && older.clearedTiles().empty() && again.load(cases + "/older.dat", error) &&
            again.detailSeed() == older.detailSeed(), "a file from before that: read, nothing cleared, placed the same each time");
    }

    // ---- its file ----
    {
        std::string error;
        const std::string file = cases + "/patch.dat";
        check(patch.save(file, error), "saved (" + error + ")");
        terrain back;
        check(back.load(file, error) && back.sameAs(patch), "read back the same: " + f(double(fs::file_size(file)) / 1024.0) + " KB for " +
            std::to_string(patch.width() * patch.depth() * patch.height()) + " cells");
        {
            std::ofstream cut(cases + "/cut.dat", std::ios::binary);
            std::ifstream whole(file, std::ios::binary);
            std::string bytes((std::istreambuf_iterator<char>(whole)), std::istreambuf_iterator<char>());
            cut.write(bytes.data(), std::streamsize(bytes.size() / 2));
        }
        terrain cut;
        std::string why;
        check(!cut.load(cases + "/cut.dat", why) && !why.empty() && cut.empty(), "a file cut short: refused (" + why + "), the terrain left as it was");
        std::ofstream(cases + "/not.dat") << "hello";
        check(!cut.load(cases + "/not.dat", why) && why.find("isn't a terrain file") != std::string::npos, "not a terrain file: refused");
    }

    // ---- what is drawn of it ----
    {
        station s(&tm);
        s.appendNewIsoLevel(6.f, 5.f, 64.f);
        isometricLevel& level = *s.getIsoLevel(0.f);
        terrain flat;
        flat.create(6, 5, 8);
        const std::uint8_t r = flat.groundNumber("rock");
        for (int j = 0; j <= 5; j++)
            for (int i = 0; i <= 6; i++)
                flat.setCorner(i, j, 2);
        for (int y = 1; y <= 5; y++)
            for (int x = 1; x <= 6; x++)
                flat.fillColumn(x, y, r);
        flat.changed();
        terrainMesh mesh;
        mesh.update(flat, level, 0);
        check(mesh.ready() && mesh.depth() == 5 && mesh.width() == 6 && mesh.anything(3, 1, 6), "made: a row for each row of tiles");
        // a flat block two half steps high: tops (6 vertices each), and faces only at its front edges (two bands of 6 each)
        check(mesh.vertices(3, 1, 1) == 6 && mesh.vertices(3, 6, 6) == 18 && mesh.vertices(5, 1, 1) == 18 && mesh.vertices(5, 6, 6) == 30 &&
            mesh.vertices(1, 1, 6) == 6 * 6 + 12, "a flat block: a top on every tile, faces only at its front edges (" + std::to_string(mesh.vertices(5, 6, 6)) +
            " vertices on its front corner tile)");
        const std::uint64_t madeOnce = mesh.revision();
        mesh.update(flat, level, 0);
        check(mesh.revision() == madeOnce, "nothing changed: not made again");
        mesh.update(flat, level, 1);
        check(mesh.revision() == madeOnce + 1, "seen from another deck: made again");
        flat.setCorner(3, 3, 6);
        flat.changed();
        mesh.update(flat, level, 1);
        check(mesh.revision() == madeOnce + 2, "the terrain changed: made again");
        // the row bounds: seen from deck 0 the block's top is 40 px over the floor; from deck 1, 40 px under it
        terrain flatAgain;
        flatAgain.create(6, 5, 8);
        const std::uint8_t r2 = flatAgain.groundNumber("rock");
        for (int j = 0; j <= 5; j++)
            for (int i = 0; i <= 6; i++)
                flatAgain.setCorner(i, j, 2);
        for (int y = 1; y <= 5; y++)
            for (int x = 1; x <= 6; x++)
                flatAgain.fillColumn(x, y, r2);
        flatAgain.changed();
        terrainMesh a, b;
        a.update(flatAgain, level, 0);
        b.update(flatAgain, level, 1);
        const float topRowFloor = level.tileCentreWorld(sf::Vector2f(1.f, 1.f)).y - 16.f;   // the row's back corner on the floor
        check(std::abs(a.rowBounds(1).top - (topRowFloor - 40.f)) < 0.5f && std::abs(b.rowBounds(1).top - topRowFloor) < 0.5f,
            "heights drawn from the deck seen from: its top 40 px up from deck 0's floor, level with deck 1's (" + f(a.rowBounds(1).top) + ", " +
            f(b.rowBounds(1).top) + ")");
        // a hill: a tile raised four half steps. its neighbours slope up to it (three at most); it drops a half step to them
        terrain hill = flatAgain;
        for (int j = 2; j <= 3; j++)
            for (int i = 2; i <= 3; i++)
                hill.setCorner(i, j, 6);
        for (int y = 1; y <= 5; y++)
            for (int x = 1; x <= 6; x++)
                hill.fillColumn(x, y, r2);
        hill.changed();
        terrainMesh m;
        m.update(hill, level, 3);   //(seen from deck 3, so the hill's top is under the cut: deck 0's would cut it flat)
        check(hill.topOf(3, 2)[2] == 5 && m.vertices(3, 3, 3) == 6 + 6 + 6 && hill.baseOf(3, 3) == 6,
            "a raised tile: its neighbours slope up three half steps; it drops the rest, one band each side (" + std::to_string(m.vertices(3, 3, 3)) + " vertices)");
    }

    // ---- a body with terrain in the world ----
    simulationManager sim;
    world w(tm, sim);
    vessel& home = w.add("terrainTest", false);
    decks::derelictStation(home.layout);
    for (int i = 0; i < 3; i++) sim.step();
    vessel& body = w.addTerrainPatch(0, 5, 32);
    for (int i = 0; i < 3; i++) sim.step();
    check(body.kind == bodyKind::surface && body.ground && body.ground->sameAs(patch) && body.onGrid && body.layout.getLayerListSize() == (patch.height() + 1) / 2,
        "a test patch at home: the seed's terrain, on the grid, decks up to its height (" + std::to_string(body.layout.getLayerListSize()) + ")");
    check(w.regionAt(0).sun.on(), "the region's sun switched on, to see the patch lit");
    w.regionAt(0).sun.azimuth = 200.f;
    check(!w.overlapping(body, body.gridOffset, 0, 2, false) && !w.overlapping(home, home.gridOffset, 0, 1, false), "clear of the station (two tiles between)");
    body.flight.update();
    double expected = 0.0;
    for (int y = 1; y <= patch.depth(); y++)
        for (int x = 1; x <= patch.width(); x++)
            for (int z = 0; z < patch.height(); z++)
                if (const std::uint8_t c = patch.cell(x, y, z))
                    expected += findGround(patch.groundKey(c))->kg;
    check(std::abs(body.flight.status().mass - expected) < 1.0, "its mass is its cells': " + f(expected / 1000.0, 0) + " t");
    int rockCells = 0;
    for (const outlineCell& c : body.flight.outline()) rockCells += c.what == outlineCell::kind::rock;
    check(rockCells == 32 * 32, "on the nav map: rock on every tile (" + std::to_string(rockCells) + ")");
    {
        sf::Vector2i high(1, 1), low(1, 1);
        for (int y = 1; y <= 32; y++)
            for (int x = 1; x <= 32; x++)
            {
                if (patch.baseOf(x, y) > patch.baseOf(high.x, high.y)) high = { x, y };
                if (patch.columnTop(x, y) < patch.columnTop(low.x, low.y)) low = { x, y };
            }
        const int highDeck = (patch.baseOf(high.x, high.y) - 1) / 2;
        const int aboveLow = (patch.columnTop(low.x, low.y) + 1) / 2;
        check(world::takenAt(body, highDeck, high) && world::takenAt(body, 0, low) && !world::takenAt(body, aboveLow, low),
            "the tiles it takes: its rock's decks (deck " + std::to_string(highDeck) + " on its highest ground; the low ground clear from deck " + std::to_string(aboveLow) + ")");
    }
    // ---- walking on it ----
    {
        const terrain& g = *body.ground;
        walking::ground land(*body.layout.getIsoLevel(0.f));
        land.land = &g;
        land.decks = body.layout.getLayerListSize();
        // at its surface's height, a standable tile can be walked on; a cliff with no cave in it can't
        int standable = 0, cliffs = 0, disagree = 0, caveTiles = 0;
        for (int y = 1; y <= g.depth(); y++)
            for (int x = 1; x <= g.width(); x++)
            {
                const bool s = g.standable(x, y), cave = !g.caveFloors(x, y).empty();
                standable += s;
                caveTiles += cave;
                if (g.hasGround(x, y) && !s)
                    cliffs++;
                walking::ground probe = land;
                probe.height = g.surfaceAt(x, y);
                const bool w = walking::walkable(probe, { x, y });
                if ((s && !w) || (!s && !cave && w))
                    disagree++;
            }
        check(standable > 0 && cliffs > 0 && disagree == 0, "standable tiles: " + std::to_string(standable) + " of " + std::to_string(g.width() * g.depth()) +
            ", cliffs stop it (" + std::to_string(cliffs) + " cliff tiles), walking agrees with the terrain everywhere");
        check(caveTiles >= 5, "cave floors (a deck of headroom, rock over them) in " + std::to_string(caveTiles) + " tiles");
        // the surface meets across every edge between standable tiles (no step where a slope runs on)
        int steps = 0;
        for (int y = 1; y <= g.depth(); y++)
            for (int x = 1; x <= g.width(); x++)
            {
                if (!g.standable(x, y))
                    continue;
                if (x < g.width() && g.standable(x + 1, y) && std::abs(g.surfaceAt(x + 0.4999, y) - g.surfaceAt(x + 0.5001, y)) > 0.01)
                    steps++;
                if (y < g.depth() && g.standable(x, y + 1) && std::abs(g.surfaceAt(x, y + 0.4999) - g.surfaceAt(x, y + 0.5001)) > 0.01)
                    steps++;
            }
        check(steps == 0, "the surface meets across each edge between standable tiles (" + std::to_string(steps) + " steps)");
        // a player walks on it in every direction; after each step it stands on standable ground, on the deck its height is at
        player you;
        check(you.placeOnLand(w.numberOf(body), land) && you.placed, "the player is put on the terrain");
        const sf::Vector2f start = you.position;
        bool onDeck = true, onGround = true, moved = false;
        float farthest = 0.f;
        const sf::Vector2f screenWays[8] = { { 1, 0 }, { 1, 1 }, { 0, 1 }, { -1, 1 }, { -1, 0 }, { -1, -1 }, { 0, -1 }, { 1, -1 } };
        for (const sf::Vector2f& way : screenWays)
            for (int i = 0; i < 40; i++)
            {
                you.walk(land, way, 0.05f);
                const sf::Vector2i t = you.tile();
                double floor = 0.0;
                onGround = onGround && g.floorNear(t.x, t.y, you.position.x, you.position.y, you.height, floor) && std::abs(floor - you.height) < 1e-6;
                onDeck = onDeck && you.deck == you.deckAt(land);
                farthest = std::max(farthest, std::hypot(you.position.x - start.x, you.position.y - start.y));
            }
        moved = farthest > 2.f;
        check(onGround, "walking: it is always on a floor, at that floor's height (cliffs stop it)");
        check(onDeck, "walking: its deck is the one its height is at");
        check(moved, "walking: it goes about (" + f(farthest, 1) + " tiles from its start)");
        // the height it stands at: the surface, and the deck under it
        sf::Vector2i high(0, 0);
        for (int y = 1; y <= g.depth(); y++)
            for (int x = 1; x <= g.width(); x++)
                if (g.standable(x, y) && (high.x == 0 || g.surfaceAt(x, y) > g.surfaceAt(high.x, high.y)))
                    high = { x, y };
        player top;
        top.placeOnLand(w.numberOf(body), land);
        top.position = sf::Vector2f(high);
        top.height = g.surfaceAt(high.x, high.y);
        top.deck = top.deckAt(land);
        check(top.deck == int(std::floor(g.surfaceAt(high.x, high.y) / terrainTuning::stepsPerDeck)),
            "its highest standable tile (" + f(g.surfaceAt(high.x, high.y), 0) + " half steps) is on deck " + std::to_string(top.deck));

        // up the ramp: a route from the start to the patch's highest ground, walked by the player
        const isometricLevel& lev0 = *body.layout.getIsoLevel(0.f);
        {
            player climber;
            climber.placeOnLand(w.numberOf(body), land);
            const std::vector<landRoute::place> up = landRoute::find(land, { climber.tile(), climber.height },
                [&](const landRoute::place& _p) { return _p.tile == high; });
            const bool walked = landRoute::walk(climber, land, lev0, up);
            check(!up.empty() && walked && climber.deck == int(std::floor(climber.height / terrainTuning::stepsPerDeck)),
                "the ramp: walked from the start (" + f(up.empty() ? 0.0 : up.front().height, 1) +
                " half steps) up to the highest ground (" + f(climber.height, 1) + ", deck " + std::to_string(climber.deck) + ") over " + std::to_string(up.size()) + " tiles");
        }
        // into the cave: a route from the start through its mouth in the cliff to a floor under rock, walked by the player
        {
            player caver;
            caver.placeOnLand(w.numberOf(body), land);
            const std::vector<landRoute::place> in = landRoute::find(land, { caver.tile(), caver.height }, [&](const landRoute::place& _p) {
                for (int f : g.caveFloors(_p.tile.x, _p.tile.y))
                    if (std::abs(f - _p.height) < 1e-6 && g.columnTop(_p.tile.x, _p.tile.y) >= f + terrainTuning::headroom + 2)
                        return true;   // (on a cave's floor, with two half steps of rock or more over the cave: inside)
                return false;
            });
            const bool walked = landRoute::walk(caver, land, lev0, in);
            const sf::Vector2i t = caver.tile();
            const bool underRock = g.columnTop(t.x, t.y) >= int(std::lround(caver.height)) + terrainTuning::headroom + 2;
            check(!in.empty() && walked && underRock, "the cave: walked in through its mouth to a floor under rock (" + f(caver.height, 1) + " half steps, deck " +
                std::to_string(caver.deck) + ", " + std::to_string(g.columnTop(t.x, t.y) - int(std::lround(caver.height))) + " half steps of open space and rock over it)");
            // seen from its deck, the cave's tile is drawn at its floor (the cut goes through the cave), not the rock over it
            bool has = false, cutPlane = false;
            const std::array<int, 4> shown = shownTopOf(g, t.x, t.y, caver.deck, has, cutPlane);
            const int floorHeight = int(std::lround(caver.height));
            check(has && !cutPlane && shown[0] == floorHeight && shown[1] == floorHeight && shown[2] == floorHeight && shown[3] == floorHeight,
                "the cutaway in the cave: its tile is drawn at the cave's floor from the cave's deck");
            // the cave view: in a cave there; the cave's tiles are its floors and the rock round them, not the open ground
            {
                const std::vector<char> keep = g.caveAround(t.x, t.y, caver.height);
                auto kept = [&](sf::Vector2i _t) { return !keep.empty() && keep[size_t(_t.y - 1) * size_t(g.width()) + size_t(_t.x - 1)] != 0; };
                const sf::Vector2i outside = in.front().tile;
                const int count = int(std::count(keep.begin(), keep.end(), 1));
                check(g.inCave(t.x, t.y, caver.height) && !g.inCave(outside.x, outside.y, in.front().height) && kept(t) && !kept(outside) &&
                    count > 4 && count < g.width() * g.depth() / 3, "the cave view: in a cave there, not at the start; the cave is " + std::to_string(count) +
                    " tiles (its floors and walls), the start not among them");
                check(g.caveAround(outside.x, outside.y, in.front().height).empty(), "out on the ground: no cave");
            }
            // and back out the way it came
            std::vector<landRoute::place> out(in.rbegin(), in.rend());
            check(landRoute::walk(caver, land, lev0, out) && std::abs(caver.height - in.front().height) < 0.5, "and back out to the start");
        }
    }
    // the cutaway: seen from deck 0, nothing above the deck's top is drawn; from the top deck, everything standable is
    {
        // (any deck still there gives the tiles' places: `body` went with the load above)
        const isometricLevel& lev = *w.home().layout.getIsoLevel(0.f);
        terrainMesh low, high;
        low.update(*body.ground, lev, 0);
        high.update(*body.ground, lev, int(body.layout.getLayerListSize()) - 1);
        //nothing is drawn above the deck's top (the cut plane, stepsPerDeck half steps above its floor): the highest point
        //of the grid's corners, cut, is the lowest on screen the drawing may reach
        float highest = std::numeric_limits<float>::max();
        for (int j = 0; j <= 32; j++)
            for (int i = 0; i <= 32; i++)
                highest = std::min(highest, lev.tileCentreWorld(sf::Vector2f(i + 0.5f, j + 0.5f)).y - terrainTuning::stepsPerDeck * terrainTuning::stepPx);
        float drawnTop = std::numeric_limits<float>::max();
        bool allGround = true;
        for (int y = 1; y <= 32; y++)
        {
            drawnTop = std::min(drawnTop, low.rowBounds(y).top);
            for (int x = 1; x <= 32; x++)
                if (body.ground->hasGround(x, y))
                    allGround = allGround && low.vertices(y, x, x) > 0;
        }
        check(drawnTop >= highest - 0.5f && allGround, "the cutaway: nothing above the deck's top is drawn from deck 0, and all the ground is (" +
            f(drawnTop - highest, 1) + " px from the cut)");
        // the hover: a standable tile's drawn top, seen from the deck its height is on, picks that tile
        int picked = 0, missed = 0, hidden = 0;
        std::string firstMiss;
        for (int y = 1; y <= 32; y++)
            for (int x = 1; x <= 32; x++)
            {
                if (!body.ground->standable(x, y))
                    continue;
                // its middle as drawn from the deck its surface is on (the cutaway may cap a corner above that deck's top)
                const int deckOf = int(std::floor(body.ground->surfaceAt(x, y) / terrainTuning::stepsPerDeck));
                bool has = false, cutPlane = false;
                const std::array<int, 4> shown = shownTopOf(*body.ground, x, y, deckOf, has, cutPlane);
                const double h = (shown[0] + shown[1] + shown[2] + shown[3]) / 4.0;
                const float lift = float(h - deckOf * terrainTuning::stepsPerDeck) * terrainTuning::stepPx;
                const sf::Vector2f on = lev.tileCentreWorld(sf::Vector2f(float(x), float(y))) - sf::Vector2f(0.f, lift);
                const sf::Vector2i got = pickOnTerrain(lev, *body.ground, on, deckOf);
                // (a tile in front, drawn over its middle, is what the cursor is on: it's hidden there)
                if (got != sf::Vector2i(x, y) && got.x + got.y > x + y)
                {
                    hidden++;
                    continue;
                }
                (got == sf::Vector2i(x, y) ? picked : missed)++;
                if (got != sf::Vector2i(x, y) && firstMiss.empty())
                    firstMiss = ", first missed " + std::to_string(x) + "," + std::to_string(y) + " (" + f(h, 2) + " half steps, deck " + std::to_string(deckOf) +
                        "): picked " + std::to_string(got.x) + "," + std::to_string(got.y);
            }
        check(missed == 0 && picked > 0 && hidden <= 3, "the hover: a tile's drawn top picks that tile (" + std::to_string(picked) + " of " + std::to_string(picked + missed) +
            firstMiss + "; " + std::to_string(hidden) + " hidden there by a higher tile in front, which it picks)");
        const terrain shape = shapeOf(*body.ground);
        low.update(shape, lev, 0);
        high.update(shape, lev, int(body.layout.getLayerListSize()) - 1);
        size_t lowCount = 0, highCount = 0;
        for (int y = 1; y <= 32; y++)
        {
            lowCount += low.vertices(y, 1, 32);
            highCount += high.vertices(y, 1, 32);
        }
        check(lowCount > 0 && highCount > lowCount, "the cutaway: more of the ground shows from the top deck (" + std::to_string(lowCount) + " < " + std::to_string(highCount) + " vertices)");
        // uncut (Ins): from deck 0, all of the ground, as much as from the top deck, its heights still from deck 0's floor
        terrainMesh lowUncut;
        lowUncut.update(shape, lev, 0, true);
        size_t uncutCount = 0;
        for (int y = 1; y <= 32; y++)
            uncutCount += lowUncut.vertices(y, 1, 32);
        check(uncutCount == highCount && lowUncut.rowBounds(1).top < low.rowBounds(1).top,
            "uncut: from deck 0 all the ground is drawn (" + std::to_string(uncutCount) + " vertices, as from the top deck), rising above the cut");
        low.update(shape, lev, 0, false);
        check(low.revision() > 0 && [&] { size_t n = 0; for (int y = 1; y <= 32; y++) n += low.vertices(y, 1, 32); return n; }() == lowCount,
            "and cut again when it is turned off");
    }
    // saved and loaded
    fs::current_path(cases);
    {
        gameManager files;
        const std::string name = body.name;
        const sf::Vector2i at = body.gridOffset;
        worldFiles::save(w, files);
        check(fs::exists(body.folder + "/terrain.dat"), "saved: its terrain beside its decks (" + body.folder + "/terrain.dat)");
        check(worldFiles::load(w, files, tm), "loaded");
        vessel* back = nullptr;
        for (int i = 0; i < w.count(); i++) if (w.at(i).name == name) back = &w.at(i);
        check(back && back->kind == bodyKind::surface && back->ground && back->ground->sameAs(patch) && back->onGrid && back->gridOffset == at &&
            back->layout.getLayerListSize() == (patch.height() + 1) / 2, "back as it was: its terrain, its place, its decks");
        check(w.regionAt(0).sun.on() && std::abs(w.regionAt(0).sun.azimuth - 200.f) < 1e-3f && std::abs(w.regionAt(0).sun.elevation - lighting::sunlight().elevation) < 1e-3f,
            "the region's sun saved with it");
        if (back)
        {
            sim.step();   // (a tick weighs it)
            check(std::abs(back->flight.status().mass - expected) < 1.0, "its mass from its terrain again: " + f(back->flight.status().mass / 1000.0, 0) + " t");
        }
    }
    fs::current_path(game);

    // ---- asteroids (step 4): floating lumps of terrain ----
    {
        const std::vector<std::pair<std::string, double>> mix = { { "rock", 70 }, { "ironRock", 22 }, { "iceRock", 8 } };
        terrain a, b;
        const terrainMaker::asteroidShape sa = terrainMaker::asteroid(a, 4242, 12, mix);
        terrainMaker::asteroid(b, 4242, 12, mix);
        check(a.sameAs(b) && a.width() == 16, "an asteroid: the same seed, the same lump (" + std::to_string(a.width()) + " tiles square, rim at " + std::to_string(sa.rim) + ")");
        // shapes: rounded and rough ones, knobs on the rough; caves only now and then
        int rounded = 0, rough = 0, knobbly = 0, caves = 0;
        for (std::uint32_t seed = 1; seed <= 60; seed++)
        {
            terrain t;
            const terrainMaker::asteroidShape sh = terrainMaker::asteroid(t, seed * 7919u, 12, mix);
            rounded += sh.roughness < 0.35;
            rough += sh.roughness >= 0.7;
            knobbly += sh.knobs > 0;
            caves += sh.cave;
        }
        check(rounded >= 10 && rough >= 10 && knobbly >= 20, "of 60: " + std::to_string(rounded) + " rounded, " + std::to_string(rough) + " very rough, " +
            std::to_string(knobbly) + " with knobs");
        check(caves >= 2 && caves <= 15, "caves only now and then: " + std::to_string(caves) + " of 60");
        // each cave opens at the asteroid's edge: a tile on its edge (beside open space) with the cave's floor in it, not
        // sealed by the thin rock at the rim
        {
            int caved = 0, open = 0;
            for (std::uint32_t seed = 1; seed <= 1200; seed++)
            {
                terrain t;
                const terrainMaker::asteroidShape sh = terrainMaker::asteroid(t, seed * 7919u, 8 + int(seed % 13), mix);
                if (!sh.cave) continue;
                caved++;
                bool opens = false;
                for (int y = 1; y <= t.depth() && !opens; y++)
                    for (int x = 1; x <= t.width() && !opens; x++)
                    {
                        if (!t.hasGround(x, y)) continue;
                        const bool edge = !t.hasGround(x - 1, y) || !t.hasGround(x + 1, y) || !t.hasGround(x, y - 1) || !t.hasGround(x, y + 1);
                        if (!edge) continue;
                        for (int f : t.caveFloors(x, y))
                            opens = opens || f == sh.rim - 1;
                    }
                open += opens;
            }
            check(caved >= 3 && open == caved, "every cave opens at the asteroid's edge (" + std::to_string(open) + " of " + std::to_string(caved) + ")");
        }
        // the underside: each column from its foot (under the rim, deepest in the middle) up to its top; nothing under its
        // foot, and that open space isn't a cave
        const int m = (a.width() + 1) / 2;
        int edgeFoot = 0;
        for (int x = 1; x <= a.width() && edgeFoot == 0; x++)
            if (a.hasGround(x, m)) edgeFoot = a.bottomOf(x, m);
        bool nothingUnder = true, noFalseCaves = true;
        for (int y = 1; y <= a.depth(); y++)
            for (int x = 1; x <= a.width(); x++)
            {
                if (!a.hasGround(x, y)) continue;
                const int foot = a.bottomOf(x, y);
                nothingUnder = nothingUnder && !a.solidWithin(x, y, 0, foot) && a.cell(x, y, foot) != 0;
                for (int f : a.caveFloors(x, y))
                    noFalseCaves = noFalseCaves && f > foot;
            }
        check(a.bottomOf(m, m) < sa.rim - 1 && a.bottomOf(m, m) < edgeFoot && nothingUnder,
            "its underside hangs under its rim (" + std::to_string(sa.rim) + "): " + std::to_string(sa.rim - a.bottomOf(m, m)) + " half steps in the middle, " +
            std::to_string(sa.rim - edgeFoot) + " at its edge; nothing under it");
        check(noFalseCaves, "the open space under its foot isn't a cave");
        // its file keeps the feet
        fs::create_directories(cases);
        std::string error;
        terrain back;
        check(a.save(cases + "/asteroid.dat", error) && back.load(cases + "/asteroid.dat", error) && back.sameAs(a) && back.bottomOf(m, m) == a.bottomOf(m, m),
            "saved and read back: its feet too " + error);
        // drawn: the faces at its front go down to its feet (its underside shows), lower than they would from its rim
        // (any deck still there gives the tiles' places: `body` went with the load above)
        const isometricLevel& lev = *w.home().layout.getIsoLevel(0.f);
        terrainMesh am, flatFoot;
        const terrain lump = shapeOf(a);
        am.update(lump, lev, 0, true);
        terrain level = lump;
        for (int y = 1; y <= level.depth(); y++)
            for (int x = 1; x <= level.width(); x++)
                if (level.hasGround(x, y)) level.setBottom(x, y, sa.rim - 1);
        level.changed();
        flatFoot.update(level, lev, 0, true);
        size_t hanging = 0, flat = 0;
        for (int y = 1; y <= a.depth(); y++)
        {
            hanging += am.vertices(y, 1, a.width());
            flat += flatFoot.vertices(y, 1, a.width());
        }
        check(hanging > flat + flat / 5, "drawn: its underside's faces show under its rim (" + std::to_string(hanging) + " vertices; " + std::to_string(flat) +
            " if its foot were flat under the rim)");
    }
    // in the world: an asteroid from before (rock items on one deck) is made again as a lump of terrain when loaded
    {
        simulationManager sim2;
        world w2(tm, sim2);
        vessel& home2 = w2.add("Haxel_Port", false);
        decks::derelictStation(home2.layout);
        vessel& made = w2.addAsteroid(0, 77, 12);
        for (int i = 0; i < 3; i++) sim2.step();   // (a tick weighs it)
        check(made.ground && made.kind == bodyKind::asteroid && made.onGrid && !w2.overlapping(made, made.gridOffset, made.deckOffset, 2, true) &&
            made.layout.getLayerListSize() == (made.ground->height() + 1) / 2 && made.flight.status().mass > 1e5,
            "a new asteroid: terrain, on the grid clear of the station, decks up through it, " + f(made.flight.status().mass / 1000.0, 0) + " t");
        vessel& old = w2.add("Asteroid 9", false);
        old.kind = bodyKind::asteroid;
        old.owned = false;
        old.region = 0;
        old.layout.appendNewIsoLevel(14.f, 14.f, 64.f);
        isometricLevel& od = *old.layout.getIsoLevel(0.f);
        std::vector<sf::Vector2i> lump;
        for (int y = 3; y <= 12; y++)
            for (int x = 3; x <= 12; x++)
                if ((x - 7.5) * (x - 7.5) + (y - 7.5) * (y - 7.5) <= 22.0) lump.push_back({ x, y });
        decks::setArea(od, lump);
        int ironPut = 0;
        for (const sf::Vector2i& t : lump)
        {
            const bool iron = (t.x + t.y) % 4 == 0;
            ironPut += iron;
            od.addObjectToTile(sf::Vector2f(t), iron ? "ironRock" : "rock");
        }
        const sf::Vector2i oldAt = made.gridOffset + sf::Vector2i(40, 0);
        w2.placeOnGrid(old, oldAt, 0);
        fs::current_path(cases);
        gameManager files;
        worldFiles::save(w2, files);
        check(worldFiles::load(w2, files, tm), "a world with an asteroid from before: loaded");
        fs::current_path(game);
        vessel* conv = nullptr;
        for (int i = 0; i < w2.count(); i++) if (w2.at(i).name == "Asteroid 9") conv = &w2.at(i);
        int columns = 0;
        std::map<std::string, int> grounds;
        if (conv && conv->ground)
            for (int y = 1; y <= conv->ground->depth(); y++)
                for (int x = 1; x <= conv->ground->width(); x++)
                {
                    columns += conv->ground->hasGround(x, y);
                    for (int z = 0; z < conv->ground->height(); z++)
                        if (const std::uint8_t c = conv->ground->cell(x, y, z)) grounds[conv->ground->groundKey(c)]++;
                }
        check(conv && conv->ground && conv->kind == bodyKind::asteroid && conv->onGrid && grounds.count("rock") && grounds.count("ironRock") &&
            grounds["rock"] > grounds["ironRock"] && std::abs(columns - int(lump.size())) <= int(lump.size()) / 2,
            "made again as terrain: " + std::to_string(columns) + " columns (it had " + std::to_string(lump.size()) + " rock tiles), of rock and iron rock");
        check(conv && std::abs(conv->gridOffset.x - oldAt.x) <= 3 && std::abs(conv->gridOffset.y - oldAt.y) <= 3 && !w2.overlapping(*conv, conv->gridOffset, conv->deckOffset, 2, true),
            "where it was, clear of everything");
    }

    std::cout << (failures == 0 ? "ALL PASSED" : "SOME FAILED") << ", failures=" << failures << std::endl;
    return failures == 0 ? 0 : 1;
}
