// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// the whole stack (the exterior view, O): which decks it draws, of the station and the bodies beside it, where each lands
// on the screen, and an asteroid's ground whatever deck is shown; the deck and tile picked under the mouse; and when the
// player counts as out in space
#include <cmath>
#include <filesystem>
#include <iostream>
#include "content.h"
#include "decks.h"
#include "exteriorView.h"
#include "world.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}

int main()
{
    std::filesystem::current_path(SB_GAME_DIR);
    textureManager tm;
    content::load("content");
    content::loadArt(tm);
    simulationManager sim;
    world w(tm, sim);
    vessel& home = w.add("Test_Port", false);
    decks::startingStation(home.layout);
    auto put = [&](int _deck, int _x, int _y, const char* _key) {
        return home.layout.getIsoLevel(float(_deck))->addObjectToTile(sf::Vector2f(float(_x), float(_y)), _key);
    };
    // a second deck over part of the first, an empty third, and a jetty and a frame outside
    bool built = true;
    for (int y = 22; y <= 24; y++)
        for (int x = 22; x <= 24; x++)
            built = put(1, x, y, "floor") && built;
    while (home.layout.getLayerListSize() < 3)
        home.layout.insertNewIsoLevel(home.layout.getLayerListSize(), 48, 48);
    built = put(0, 31, 24, "dockingJetty") && put(0, 30, 27, "frame") && built;
    check(built, "a station with two decks built on, a jetty and a frame");

    vessel& rock = w.addAsteroid(0, 11);
    const sf::Vector2i rockAt = rock.gridOffset;
    w.leaveGrid(rock);
    w.placeOnGrid(rock, rockAt, 1);   // a deck up from the station's lowest
    const std::vector<besideVessel> beside = w.beside(home);
    check(beside.size() == 1 && beside[0].deckOffset == 1 && rock.ground, "an asteroid beside it, a deck higher");

    // ---- which decks ----
    auto decksOf = [&](const std::vector<exteriorView::stackDeck>& _s, vessel& _v) { int n = 0; for (const auto& d : _s) n += d.body == &_v; return n; };
    const auto one = exteriorView::stackOf(home, 0, beside, false);
    check(one.size() == 1 && one[0].body == &home, "inside: the shown deck alone (the asteroid has nothing level with it)");
    for (int shown = 0; shown < 3; shown++)
    {
        const auto all = exteriorView::stackOf(home, shown, beside, true);
        bool lowestFirst = true, places = true;
        int grounds = 0;
        for (size_t i = 0; i < all.size(); i++)
        {
            lowestFirst = lowestFirst && (i == 0 || all[i - 1].below >= all[i].below);
            places = places && all[i].below == shown - all[i].deck - (all[i].body == &rock ? 1 : 0);
            grounds += all[i].ground;
        }
        check(decksOf(all, home) == (shown == 2 ? 3 : 2) && lowestFirst && places, "outside, from deck " + std::to_string(shown) +
            ": every deck built on (and the shown one), lowest first, each at its height");
        check(grounds == 1 && decksOf(all, rock) >= 1, "  and the asteroid's ground, once");
    }

    // ---- where they land ----
    {
        const auto all = exteriorView::stackOf(home, 0, beside, true);
        const auto drawn = exteriorView::toDraw(home, 0, all, true, true);
        bool right = drawn.size() == all.size(), bare = true, ground = false;
        for (size_t i = 0; i < drawn.size(); i++)
        {
            const sf::Vector2f at = drawn[i].moved.transformPoint(drawn[i].level->tileCentreWorld(sf::Vector2f(3.f, 4.f)));
            const sf::Vector2f want = home.layout.getIsoLevel(0.f)->tileCentreWorld(sf::Vector2f(sf::Vector2i(3, 4) + all[i].offset)) +
                sf::Vector2f(0.f, 40.f * float(all[i].below));
            right = right && std::hypot(at.x - want.x, at.y - want.y) < 0.01f;
            bare = bare && drawn[i].builtOnly;
            ground = ground || (all[i].body == &rock && drawn[i].ground != nullptr);
        }
        check(right, "each drawn on its grid tile, 40 px up the screen for a deck higher");
        check(bare, "only what is built is drawn, no blank tiles");
        check(ground, "the asteroid with its terrain");
    }

    // ---- under the mouse ----
    for (int shown = 0; shown < 2; shown++)
    {
        const auto all = exteriorView::stackOf(home, shown, beside, true);
        const isometricLevel& level = *home.layout.getIsoLevel(float(shown));
        auto under = [&](int _deck, sf::Vector2i _tile) {
            return exteriorView::pick(home, shown, all, level.tileCentreWorld(sf::Vector2f(_tile)) + sf::Vector2f(0.f, 40.f * float(shown - _deck)));
        };
        const auto upper = under(1, { 23, 23 }), lower = under(0, { 27, 26 }), none = under(0, { 3, 40 });
        check(upper.deck.body && upper.deck.deck == 1 && upper.tile == sf::Vector2i(23, 23) && lower.deck.body &&
            lower.deck.deck == 0 && lower.tile == sf::Vector2i(27, 26) && !none.deck.body,
            "from deck " + std::to_string(shown) + ": the upper deck's floor, the lower deck's, and empty space told apart");
    }

    // ---- roofs ----
    {
        isometricLevel& d0 = *home.layout.getIsoLevel(0.f);
        isometricLevel& d1 = *home.layout.getIsoLevel(1.f);
        auto floorsOf = [](isometricLevel& _l) { int n = 0; for (const tile& t : _l.levelTiles) n += t.hasFloor(); return n; };
        auto pieces = [](isometricLevel& _l) { int n = 0; for (const tile& t : _l.levelTiles) t.forEachObject([&](tileObject*) { n++; }); return n; };
        tileObject* worn = nullptr;
        d0.levelTiles[size_t(d0.coords2TileIndex(27, 26))].forEachObject([&](tileObject* _o) { if (_o->layer == tileLayer::floor) worn = _o; });
        if (worn) d0.setDamage(worn, 0.6);
        auto all = exteriorView::stackOf(home, 0, beside, true, true);
        roofing::deckRoof& low = home.roofs.of(0);
        roofing::deckRoof& high = home.roofs.of(1);
        check(pieces(low.plates) == floorsOf(d0) - 9 && pieces(high.plates) == 9, "a roof over each floor with none above it");
        check(pieces(high.edges) == 6, "and edges along the upper room's front sides (3 + 3)");
        double wear = -1.0;
        low.plates.levelTiles[size_t(low.plates.coords2TileIndex(27 - low.at.x, 26 - low.at.y))].forEachObject([&](tileObject* _o) { wear = _o->damage(); });
        check(worn && std::abs(wear - 0.6) < 1e-9, "a worn floor's roof is worn");
        check(home.roofs.over(0, { 23, 23 }) && home.roofs.over(0, { 27, 26 }) && !home.roofs.over(0, { 31, 24 }), "under a roof or the deck above; not on the jetty");
        const auto drawn = exteriorView::toDraw(home, 0, all, true, true);
        bool right = true;
        int roofs = 0;
        for (size_t i = 0; i < all.size(); i++)
            if (all[i].body == &home && all[i].what == exteriorView::stackDeck::part::roof)
            {
                roofs++;
                const sf::Vector2i at = all[i].deck == 0 ? sf::Vector2i(27, 26) : sf::Vector2i(23, 23);
                const sf::Vector2f is = drawn[i].moved.transformPoint(drawn[i].level->tileCentreWorld(sf::Vector2f(at - home.roofs.of(all[i].deck).at)));
                const sf::Vector2f want = d0.tileCentreWorld(sf::Vector2f(at)) - sf::Vector2f(0.f, 40.f * float(all[i].deck + 1));
                right = right && std::hypot(is.x - want.x, is.y - want.y) < 0.01f;
            }
        check(roofs == 2 && right, "each drawn a deck's height over its floors");
        const auto onRoof = exteriorView::pick(home, 0, all, d0.tileCentreWorld(sf::Vector2f(27.f, 26.f)) - sf::Vector2f(0.f, 40.f));
        check(onRoof.deck.body == &home && onRoof.deck.deck == 0 && onRoof.deck.below == 0 && onRoof.deck.offset == sf::Vector2i() && onRoof.tile == sf::Vector2i(27, 26),
            "a roof picked: the deck and tile under it");
        const std::uint64_t before = low.plates.getRevision();
        exteriorView::stackOf(home, 0, beside, true, true);
        check(low.plates.getRevision() == before, "not made again while nothing changes");
        d1.addObjectToTile(sf::Vector2f(25.f, 22.f), "floor");
        exteriorView::stackOf(home, 0, beside, true, true);
        check(pieces(high.plates) == 10 && pieces(low.plates) == floorsOf(d0) - 10, "a floor added above: its roof there, and none under it");

        // on terrain: a walled room has a roof, a platform hasn't
        station camp(&tm);
        camp.insertNewIsoLevel(0, 20, 20);
        isometricLevel& ground = *camp.getIsoLevel(0.f);
        for (int y = 5; y <= 6; y++)
            for (int x = 5; x <= 6; x++)
            {
                ground.addObjectToTile(sf::Vector2f(float(x), float(y)), "floor");
                ground.addObjectToTile(sf::Vector2f(float(x + 6), float(y)), "floor");
            }
        for (int k = 5; k <= 6; k++)
        {
            ground.addObjectToTile(sf::Vector2f(float(k), 5.f), "wallUR");
            ground.addObjectToTile(sf::Vector2f(float(k), 6.f), "wallLL");
            ground.addObjectToTile(sf::Vector2f(5.f, float(k)), "wallUL");
            ground.addObjectToTile(sf::Vector2f(6.f, float(k)), "wallLR");
        }
        roofing campRoofs;
        campRoofs.update(camp, tm, true);
        check(campRoofs.over(0, { 5, 5 }) && campRoofs.over(0, { 6, 6 }) && !campRoofs.over(0, { 11, 5 }) && pieces(campRoofs.of(0).plates) == 4,
            "on terrain: a room with walls all round has a roof, an open platform hasn't");
        ground.removeTopObjectFromTile(sf::Vector2f(6.f, 5.f));
        campRoofs.update(camp, tm, true);
        check(!campRoofs.over(0, { 5, 5 }), "with a wall gone it is open again");
    }

    // ---- out in space ----
    check(exteriorView::outInSpace(home, 0, { 31, 24 }) && exteriorView::outInSpace(home, 0, { 30, 27 }), "on the jetty or a frame: out in space");
    check(!exteriorView::outInSpace(home, 0, { 23, 23 }) && !exteriorView::outInSpace(home, 0, { 27, 26 }) && !exteriorView::outInSpace(home, 1, { 23, 23 }),
        "on a floor: inside, on any deck, with a deck over it or not");
    check(!exteriorView::outInSpace(rock, 0, { 5, 5 }), "on terrain: the ground's own rule, not this one");

    std::cout << (failures == 0 ? "ALL PASSED" : std::to_string(failures) + " FAILED") << "\n";
    return failures == 0 ? 0 : 1;
}
