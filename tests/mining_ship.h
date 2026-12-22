#pragma once
// a mining ship for the mining suite and render: the starter ship with a sub-surface laser, and a bulk container on
// more frames, parked beside an asteroid
#include <algorithm>
#include <climits>
#include <iostream>
#include "station.h"
#include "tileCatalogue.h"
#include "terrain.h"
#include "world.h"

namespace miningShip
{
    inline void find(vessel& _ship, tileObject*& _laser, tileObject*& _store)
    {
        _laser = _store = nullptr;
        for (const tile& t : _ship.layout.getIsoLevel(0.f)->levelTiles)
            t.forEachObject([&](tileObject* _o) {
                if (!_o->type || _o->isPart()) return;
                if (_o->type->key == "miningLaser") _laser = _o;
                if (_o->type->key == "bulkContainer") _store = _o;
            });
    }
    inline tileObject* bayOf(vessel& _ship)
    {
        tileObject* bay = nullptr;
        for (const tile& t : _ship.layout.getIsoLevel(0.f)->levelTiles)
            t.forEachObject([&](tileObject* _o) { if (_o->type && _o->type->key == "limpetBay") bay = _o; });
        return bay;
    }
    // (_bay: with a limpet bay at 15,15) the laser at 15,14, its power port facing a cable run down from the one behind the cabin
    inline bool fit(vessel& _ship, tileObject*& _laser, tileObject*& _store, bool _bay = false)
    {
        isometricLevel& deck = *_ship.layout.getIsoLevel(0.f);
        auto put = [&](int _x, int _y, const char* _key) {
            const bool fits = deck.addObjectToTile(sf::Vector2f(float(_x), float(_y)), _key);
            if (!fits) std::cout << "(no room for " << _key << " at " << _x << "," << _y << ")" << std::endl;
            return fits;
        };
        bool ok = true;
        for (int y = 14; y <= 15; y++)
            for (int x = 14; x <= 17; x++)
                ok = put(x, y, "frame") && ok;
        for (int y = 12; y <= 14; y++)
            ok = put(14, y, "cable") && ok;
        ok = put(15, 14, "miningLaser") && put(16, 14, "bulkContainer") && (!_bay || put(15, 15, "limpetBay")) && ok;
        find(_ship, _laser, _store);
        return ok && _laser && _store;
    }
    // the clear place on the grid nearest the asteroid, with the ship up its screen from it (so it is drawn behind)
    inline bool parkBeside(world& _w, vessel& _ship, vessel& _rock)
    {
        sf::Vector2i best;
        int nearest = INT_MAX;
        const terrain& g = *_rock.ground;
        for (int dy = -24; dy <= 24; dy++)
            for (int dx = -24; dx <= 24; dx++)
            {
                const sf::Vector2i at = _rock.gridOffset + sf::Vector2i(dx, dy);
                int d = INT_MAX;
                for (int y = 1; y <= g.depth(); y++)
                    for (int x = 1; x <= g.width(); x++)
                        if (g.hasGround(x, y))
                        {
                            const sf::Vector2i to = sf::Vector2i(x, y) + _rock.gridOffset - at - sf::Vector2i(15, 14);
                            d = std::min(d, to.x * to.x + to.y * to.y);
                        }
                if (d >= nearest || _w.overlapping(_ship, at, 0, 0)) continue;
                nearest = d;
                best = at;
            }
        if (nearest == INT_MAX) return false;
        _w.placeOnGrid(_ship, best, 0);
        return true;
    }
}
