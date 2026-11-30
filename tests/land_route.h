#pragma once
// a route over a terrain body's floors (its surface and its caves' floors), tile to tile as the player can walk it, and
// walking it with the game's own player::walk. for the tests and the renders (not the game)
#include <SFML/Graphics.hpp>
#include <cmath>
#include <functional>
#include <map>
#include <tuple>
#include <vector>
#include "isometricLevel.h"
#include "player.h"
#include "terrain.h"

namespace landRoute
{
    // a floor of a tile: the tile, and the floor's height at its middle (half steps)
    struct place
    {
        sf::Vector2i tile;
        double height = 0.0;
    };

    // breadth first from _from over the floors the player can step between: from a floor to the neighbour's floor nearest
    // it at the middle of the edge between them (within a step: terrain::floorNear), where the player fits on the
    // neighbour's middle. the shortest route from _from to the first place _goal accepts, both ends in it; empty if none
    inline std::vector<place> find(const walking::ground& _ground, place _from, const std::function<bool(const place&)>& _goal)
    {
        const terrain& g = *_ground.land;
        std::vector<place> seen{ _from };
        std::vector<int> parent{ -1 };
        std::map<std::tuple<int, int, long>, int> known;
        auto key = [](const place& _p) { return std::make_tuple(_p.tile.x, _p.tile.y, std::lround(_p.height * 4.0)); };
        known[key(_from)] = 0;
        for (size_t head = 0; head < seen.size(); head++)
        {
            const place here = seen[head];
            if (_goal(here))
            {
                std::vector<place> route;
                for (int i = int(head); i >= 0; i = parent[size_t(i)])
                    route.insert(route.begin(), seen[size_t(i)]);
                return route;
            }
            const int dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };
            for (int k = 0; k < 4; k++)
            {
                const sf::Vector2i to(here.tile.x + dx[k], here.tile.y + dy[k]);
                const double ex = here.tile.x + dx[k] * 0.5, ey = here.tile.y + dy[k] * 0.5;
                double atEdge = 0.0, theirs = 0.0, there = 0.0;
                if (!g.floorNear(here.tile.x, here.tile.y, ex, ey, here.height, atEdge) || !g.floorNear(to.x, to.y, ex, ey, atEdge, theirs) ||
                    !g.floorNear(to.x, to.y, to.x, to.y, theirs, there))
                    continue;
                walking::ground probe = _ground;
                probe.height = there;
                if (!walking::fits(probe, sf::Vector2f(to), player::radius))
                    continue;
                const place next{ to, there };
                if (known.count(key(next)))
                    continue;
                known[key(next)] = int(seen.size());
                seen.push_back(next);
                parent.push_back(int(head));
            }
        }
        return {};
    }

    // walks the player along a route, a tile at a time (the screen way to the next tile's middle, until it is there), with
    // player::walk. true if it got to the route's end, on the floor the route ends on
    inline bool walk(player& _you, const walking::ground& _ground, const isometricLevel& _level, const std::vector<place>& _route)
    {
        if (_route.empty())
            return false;
        for (const place& p : _route)
            for (int step = 0; step < 240; step++)
            {
                const sf::Vector2f to = _level.tileCentreWorld(sf::Vector2f(p.tile)) - _level.tileCentreWorld(_you.position);
                const float length = std::sqrt(to.x * to.x + to.y * to.y);
                if (length < 1.f)
                    break;
                _you.walk(_ground, to / length, 1.f / 60.f);
            }
        return _you.tile() == _route.back().tile && std::abs(_you.height - _route.back().height) < 0.5;
    }
}
