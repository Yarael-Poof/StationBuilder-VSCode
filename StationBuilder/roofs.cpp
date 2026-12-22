#include "roofs.h"
#include "station.h"
#include "tileCatalogue.h"
#include "turning.h"
#include <algorithm>

const tileObject* wallOnSide(const isometricLevel& _level, sf::Vector2i _tile, int _side)
{
	auto look = [&](sf::Vector2i _at, int _edge) {
		return _level.isInLevel(_at) ? _level.levelTiles[size_t(_level.coords2TileIndex(_at.x, _at.y))].wallAt(_edge) : nullptr;
	};
	const tileObject* own = look(_tile, _side);
	return own ? own : look(_tile + footprint::step(_side), connections::opposite(_side));
}

bool roofing::over(int _deck, sf::Vector2i _tile) const
{
	if (_deck < 0 || _deck >= int(covered.size()) || _tile.x < 1 || _tile.y < 1 || _tile.x > widths[size_t(_deck)])
		return false;
	const size_t i = size_t(_tile.x - 1) + size_t(widths[size_t(_deck)]) * size_t(_tile.y - 1);
	return i < covered[size_t(_deck)].size() && covered[size_t(_deck)][i];
}

void roofing::update(station& _station, textureManager& _textures, bool _onTerrain)
{
	if (revision == _station.getRevision() && generation == catalogueGeneration() && terrain == _onTerrain && heading == _station.getHeading())
		return;
	heading = _station.getHeading();
	revision = _station.getRevision();
	generation = catalogueGeneration();
	terrain = _onTerrain;
	const int count = _station.getLayerListSize();
	decks.resize(size_t(count));
	covered.assign(size_t(count), {});
	widths.assign(size_t(count), 0);
	const bool plateArt = findTileType("roof") != nullptr;
	static const char* const edgeKeys[4] = { "roofEdgeUL", "roofEdgeUR", "roofEdgeLL", "roofEdgeLR" };
	for (int k = 0; k < count; k++)
	{
		if (!decks[size_t(k)])
			decks[size_t(k)] = std::make_unique<deckRoof>();
		deckRoof& roof = *decks[size_t(k)];
		roof.anyPlates = roof.anyEdges = false;
		const isometricLevel& level = *_station.getIsoLevel(float(k));
		const isometricLevel* above = k + 1 < count ? _station.getIsoLevel(float(k + 1)) : nullptr;
		const int width = int(level.getSizeW());
		widths[size_t(k)] = width;
		std::vector<char>& under = covered[size_t(k)];
		under.assign(level.levelTiles.size(), 0);
		auto tileOf = [&](int _i) { return sf::Vector2i(_i % width + 1, _i / width + 1); };
		std::vector<int> floors;
		for (const int i : level.builtTiles())
			if (level.levelTiles[size_t(i)].hasFloor())
				floors.push_back(i);
		if (!_onTerrain)
			for (const int i : floors)
				under[size_t(i)] = 1;
		else
		{
			//room by room: floors joined where there is no wall between them. one with an open side has no roof
			std::vector<char> seen(level.levelTiles.size(), 0);
			for (const int start : floors)
			{
				if (seen[size_t(start)])
					continue;
				std::vector<int> room = { start };
				seen[size_t(start)] = 1;
				bool open = false;
				for (size_t n = 0; n < room.size(); n++)
				{
					const sf::Vector2i at = tileOf(room[n]);
					for (int side = 0; side < 4; side++)
					{
						if (wallOnSide(level, at, side))
							continue;
						const sf::Vector2i next = at + footprint::step(side);
						if (!level.hasFloor(next))
						{
							open = true;
							continue;
						}
						const int j = level.coords2TileIndex(next.x, next.y);
						if (!seen[size_t(j)])
						{
							seen[size_t(j)] = 1;
							room.push_back(j);
						}
					}
				}
				for (const int i : room)
					under[size_t(i)] = !open || (above && above->hasFloor(tileOf(i)));
			}
		}
		//the box round them
		sf::Vector2i lo(1 << 20, 1 << 20), hi(0, 0);
		for (const int i : floors)
			if (under[size_t(i)])
			{
				const sf::Vector2i t = tileOf(i);
				lo = sf::Vector2i(std::min(lo.x, t.x), std::min(lo.y, t.y));
				hi = sf::Vector2i(std::max(hi.x, t.x), std::max(hi.y, t.y));
			}
		if (hi.x == 0)
			continue;
		roof.at = lo - sf::Vector2i(1, 1);
		const int w = hi.x - lo.x + 1, h = hi.y - lo.y + 1;
		const float size = level.getTileSize();
		for (isometricLevel* made : { &roof.plates, &roof.edges })
		{
			*made = isometricLevel(&_textures, float(w), float(h), size);
			made->levelTiles.reserve(size_t(w) * size_t(h));
			for (int y = 0; y < h; y++)
				for (int x = 0; x < w; x++)
					made->levelTiles.push_back(tile(made->cartToIso(sf::Vector2f(size / 2 * x, size / 2 * y)), &_textures, ""));
		}
		auto put = [&](isometricLevel& _on, sf::Vector2i _tile, const char* _key, double _damage) {
			tile& t = _on.levelTiles[size_t(_on.coords2TileIndex(_tile.x - roof.at.x, _tile.y - roof.at.y))];
			tileObject* piece = new tileObject(&_textures, _key, t.getRootObjectCoords());
			piece->setDamage(_damage);
			if (t.placeObject(piece))
				return true;
			delete piece;
			return false;
		};
		for (const int i : floors)
		{
			if (!under[size_t(i)])
				continue;
			const sf::Vector2i at = tileOf(i);
			double wear = 0.0;
			level.levelTiles[size_t(i)].forEachObject([&](tileObject* _o) {
				if (_o->layer == tileLayer::floor)
					wear = _o->damage();
			});
			if (plateArt && !(above && above->hasFloor(at)))
				roof.anyPlates = put(roof.plates, at, "roof", wear) || roof.anyPlates;
			for (int side = 0; side < 4; side++)
			{
				if (!turning::inFront(side, heading) || !findTileType(edgeKeys[side]) || level.hasFloor(at + footprint::step(side)))
					continue;
				const tileObject* wall = wallOnSide(level, at, side);
				roof.anyEdges = put(roof.edges, at, edgeKeys[side], wall ? wall->damage() : wear) || roof.anyEdges;
			}
		}
		roof.plates.turnTo(heading);
		roof.edges.turnTo(heading);
		roof.plates.markChanged();
		roof.edges.markChanged();
	}
}
