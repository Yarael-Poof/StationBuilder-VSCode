// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
#include <iostream>
#include <cmath>
#include "station.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}
static std::string str(sf::Vector2i _t) { return std::to_string(_t.x) + "," + std::to_string(_t.y); }

// the cursor maths main.cpp used before: isoToCart, then floor(cart / 32), clamped to the level
static sf::Vector2i oldPick(station& _st, sf::Vector2f _world)
{
    const sf::Vector2f cart = _st.isoToCart(_world);
    return sf::Vector2i(int(std::floor(cart.x / 32.f)), int(std::floor(cart.y / 32.f)));
}

int main()
{
    textureManager tm;
    for (const char* key : { "empty", "floor" }) tm.addTexture(key, "no_such_file.png");
    station st(&tm);
    st.appendNewIsoLevel(10, 8, 64, "floor");
    isometricLevel* l = st.getIsoLevel(0);

    {   // centres round-trip, and agree with where the sprites actually are
        bool roundTrip = true, matchesSprites = true;
        for (int y = 1; y <= 8; y++) for (int x = 1; x <= 10; x++)
        {
            const sf::Vector2f c = l->tileCentreWorld(sf::Vector2f(float(x), float(y)));
            roundTrip = roundTrip && l->tileAtWorld(c) == sf::Vector2i(x, y);
            const sf::Vector2f sprite = l->tileWorldPosition(sf::Vector2f(float(x), float(y)));
            matchesSprites = matchesSprites && std::abs(c.x - (sprite.x + 32.f)) < 1e-4f && std::abs(c.y - (sprite.y + 46.5f)) < 1e-4f;
        }
        check(roundTrip, "every tile's centre picks that tile (10x8 level)");
        check(matchesSprites, "tileCentreWorld = sprite position + (32, 46.5) for every tile");
    }
    {   // just inside / just outside each edge of tile 4,4
        const sf::Vector2i t(4, 4);
        const sf::Vector2f c = l->tileCentreWorld(sf::Vector2f(t));
        struct probe { sf::Vector2f edgeMid; sf::Vector2i neighbour; const char* name; };
        const probe probes[] = {
            { sf::Vector2f(16, -8), sf::Vector2i(4, 3), "upper right edge -> 4,3" },
            { sf::Vector2f(-16, -8), sf::Vector2i(3, 4), "upper left edge -> 3,4" },
            { sf::Vector2f(16, 8), sf::Vector2i(5, 4), "lower right edge -> 5,4" },
            { sf::Vector2f(-16, 8), sf::Vector2i(4, 5), "lower left edge -> 4,5" },
        };
        for (const probe& p : probes)
        {
            const sf::Vector2i inside = l->tileAtWorld(c + p.edgeMid * 0.9f);
            const sf::Vector2i outside = l->tileAtWorld(c + p.edgeMid * 1.1f);
            check(inside == t && outside == p.neighbour, std::string("4,4 ") + p.name + ": 90% of the way to the edge is " + str(inside) + ", 110% is " + str(outside));
        }
        const sf::Vector2f corners[] = { sf::Vector2f(0, -15), sf::Vector2f(31, 0), sf::Vector2f(0, 15), sf::Vector2f(-31, 0) };
        bool cornersInside = true;
        for (const sf::Vector2f& k : corners) cornersInside = cornersInside && l->tileAtWorld(c + k) == t;
        check(cornersInside, "1 px inside each of the 4 corners still picks 4,4");
    }
    {   // the real art: every visible pixel of floor64.png drawn at tile 5,3 should pick tile 5,3
        sf::Image floor;
        if (!floor.loadFromFile(SB_GAME_DIR "/tiles/floor64.png"))
        {
            check(false, "load floor64.png");
        }
        else
        {
            const sf::Vector2i t(5, 3);
            const sf::Vector2f sprite = l->tileWorldPosition(sf::Vector2f(t));
            int visible = 0, newHits = 0, oldHits = 0, newBorderMisses = 0, newInnerMisses = 0;
            for (unsigned py = 0; py < floor.getSize().y; py++) for (unsigned px = 0; px < floor.getSize().x; px++)
            {
                if (floor.getPixel(px, py).a == 0) continue;
                visible++;
                const sf::Vector2f world = sprite + sf::Vector2f(px + 0.5f, py + 0.5f);
                if (oldPick(st, world) == t) oldHits++;
                if (l->tileAtWorld(world) == t) { newHits++; continue; }
                // a miss: how far is the pixel from the diamond's edge? (|dx|/32 + |dy|/16 = 1 on the edge)
                const sf::Vector2f d = world - l->tileCentreWorld(sf::Vector2f(t));
                const float edge = std::abs(d.x) / 32.f + std::abs(d.y) / 16.f;
                if (edge > 0.94f) newBorderMisses++; else newInnerMisses++;
            }
            std::cout << "  floor64.png at tile 5,3: " << visible << " visible pixels; old maths picks 5,3 for " << oldHits
                      << " (" << 100 * oldHits / visible << "%), new maths for " << newHits << " (" << 100 * newHits / visible << "%)\n";
            check(newInnerMisses == 0, "new: no pixel away from the outline picks another tile (" + std::to_string(newInnerMisses) + ")");
            check(newHits >= visible * 90 / 100, "new: at least 90% of the diamond's pixels pick it; the rest are outline pixels the art shares with its neighbours (" + std::to_string(newBorderMisses) + ")");
            check(oldHits < visible / 2, "old maths really was off: under half the diamond picked its own tile");
        }
    }
    {   // the level's edges
        check(l->isInLevel(sf::Vector2i(1, 1)) && l->isInLevel(sf::Vector2i(10, 8)), "corners 1,1 and 10,8 are in the level (the last row and column count)");
        check(!l->isInLevel(sf::Vector2i(0, 1)) && !l->isInLevel(sf::Vector2i(1, 0)) && !l->isInLevel(sf::Vector2i(11, 1)) && !l->isInLevel(sf::Vector2i(1, 9)),
            "0 and size + 1 are outside");
        const sf::Vector2f last = l->tileCentreWorld(sf::Vector2f(10, 8));
        check(l->tileAtWorld(last) == sf::Vector2i(10, 8), "the last tile can be picked");
        const sf::Vector2i beyond = l->tileAtWorld(last + sf::Vector2f(40, 20));
        check(!l->isInLevel(beyond), "past the bottom right corner is off the map (" + str(beyond) + "), not clamped onto the edge");
        const sf::Vector2i before = l->tileAtWorld(l->tileCentreWorld(sf::Vector2f(1, 1)) - sf::Vector2f(40, 20));
        check(!l->isInLevel(before), "past the top left corner is off the map (" + str(before) + ")");
    }

    std::cout << (failures ? "FAILURES: " : "ALL PASSED, failures=") << failures << "\n";
    return failures;
}
