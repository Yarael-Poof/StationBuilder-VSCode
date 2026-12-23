// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// the debug teleport (world::debugTeleport): the player from a planet to a station and a ship in another region, onto a
// tile it can stand on; near a tile; onto terrain; and staying put, with a reason, when there is nowhere to stand
#include <SFML/Graphics.hpp>
#include <filesystem>
#include <iostream>
#include "content.h"
#include "decks.h"
#include "player.h"
#include "tileCatalogue.h"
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
    const int station = w.numberOf(home);
    player& you = w.character;
    auto standing = [&]() {
        const isometricLevel& deck = *w.at(you.vessel).layout.getIsoLevel(float(you.deck));
        return you.placed && walking::walkable(deck, you.tile()) && walking::fits(deck, you.position, player::radius);
    };

    // ---- the player on a planet, a ship of theirs left at home ----
    const regionKindInfo* planet = nullptr;
    for (const regionKindInfo& kind : regionKindCatalogue())
        if (kind.hasSurface && !planet)
            planet = &kind;
    check(planet != nullptr, "there is a kind of region with a surface");
    if (!planet)
        return 1;
    const int lander = w.debugLand(*planet);
    check(lander >= 0, "a ship lands");
    const int left = w.numberOf(w.newShip());
    w.at(left).region = 0;
    const vessel* site = w.surfaceOf(w.at(lander).region);
    const int surface = site ? w.numberOf(*site) : -1;
    check(w.debugTeleport(surface, 0) && you.vessel == surface, "onto the planet's surface");
    {
        walking::ground land(*w.at(surface).layout.getIsoLevel(0.f));
        land.land = w.at(surface).ground.get();
        land.decks = w.at(surface).layout.getLayerListSize();
        land.height = you.height;
        check(walking::walkable(land, you.tile()) && you.deck == you.deckAt(land), "on ground it can walk on, on the deck its height is at");
    }
    check(w.debugTeleport(left, 0) && you.vessel == left && standing(), "to the ship in another region, on its deck");
    check(w.regionAt(0).active, "time passes there");
    check(you.height == double(you.deck * terrainTuning::stepsPerDeck), "its height is that deck's");
    check(w.debugTeleport(station, 0) && you.vessel == station && standing(), "to the station");

    // ---- near a tile ----
    const sf::Vector2i start = you.tile();
    check(w.debugTeleport(station, 0, &start) && you.tile() == start, "a tile it can stand on: that tile");
    const sf::Vector2i outside(1, 1);
    check(w.debugTeleport(station, 0, &outside) && standing(), "a tile it can't: the nearest it can");
    check(w.debugTeleport(station, 99) && standing(), "a deck there isn't: the first with somewhere to stand");

    // ---- nowhere to stand ----
    vessel& bare = w.add("Bare", false);
    const sf::Vector2f was = you.position;
    std::string why;
    const bool refused = !w.debugTeleport(w.numberOf(bare), 0, nullptr, &why) && !why.empty();
    check(refused, "a body with no floors: refused (" + why + ")");
    check(you.vessel == station && you.position == was, "and the player stays where it was");
    check(!w.debugTeleport(-1, 0, nullptr, &why) && !w.debugTeleport(w.count(), 0), "no such body: refused");

    std::cout << (failures ? std::to_string(failures) + " FAILED" : std::string("all passed")) << "\n";
    return failures ? 1 : 0;
}
