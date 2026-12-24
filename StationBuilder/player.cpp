#include "player.h"
#include "isometricLevel.h"
#include "terrain.h"
#include "turning.h"
#include "tileCatalogue.h"
#include <algorithm>
#include <cmath>
#include <limits>

//---------------------------------------------------------------- the inventory ----------------------------------------------------------------

namespace
{
	const double tiny = 1e-9;

	bool isSolid(const std::string& _material)
	{
		const materialInfo* m = findMaterial(_material);
		return m && !m->removed && m->state == materialInfo::phase::solid;
	}
}

inventory::inventory() : slots(size_t(slotCount)) {}

double inventory::amountOf(const std::string& _material) const
{
	double kg = 0.0;
	for (const inventorySlot& s : slots)
		if (!s.empty() && s.material == _material)
			kg += s.kg;
	return kg;
}

double inventory::totalKg() const
{
	double kg = 0.0;
	for (const inventorySlot& s : slots)
		if (!s.empty())
			kg += s.kg;
	return kg;
}

int inventory::usedSlots() const
{
	return int(std::count_if(slots.begin(), slots.end(), [](const inventorySlot& _s) { return !_s.empty(); }));
}

double inventory::room(const std::string& _material) const
{
	if (!isSolid(_material))
		return 0.0;
	double kg = 0.0;
	for (const inventorySlot& s : slots)
		if (s.empty())
			kg += slotKg;
		else if (s.material == _material)
			kg += std::max(slotKg - s.kg, 0.0);
	return kg;
}

double inventory::add(const std::string& _material, double _kg)
{
	if (!(_kg > tiny) || !isSolid(_material))
		return 0.0;
	double left = _kg;
	//topping up what holds it already, then the empty slots
	for (int pass = 0; pass < 2 && left > tiny; pass++)
		for (inventorySlot& s : slots)
		{
			if (left <= tiny)
				break;
			const bool fits = pass == 0 ? !s.empty() && s.material == _material : s.empty();
			if (!fits)
				continue;
			if (s.empty())
			{
				s.material = _material;
				s.kg = 0.0;
			}
			const double in = std::min(left, slotKg - s.kg);
			if (in <= tiny)
				continue;
			s.kg += in;
			left -= in;
		}
	return _kg - left;
}

double inventory::remove(const std::string& _material, double _kg)
{
	if (!(_kg > tiny))
		return 0.0;
	double left = _kg;
	for (auto s = slots.rbegin(); s != slots.rend() && left > tiny; ++s)
	{
		if (s->empty() || s->material != _material)
			continue;
		const double out = std::min(left, s->kg);
		s->kg -= out;
		left -= out;
		if (s->kg <= tiny)
			*s = inventorySlot();
	}
	return _kg - left;
}

void inventory::move(int _from, int _to)
{
	if (_from == _to || _from < 0 || _to < 0 || _from >= slotCount || _to >= slotCount)
		return;
	inventorySlot& from = slots[size_t(_from)];
	inventorySlot& to = slots[size_t(_to)];
	if (from.empty())
		return;
	if (to.empty())
	{
		to = from;
		from = inventorySlot();
	}
	else if (to.material == from.material)
	{
		const double in = std::min(from.kg, slotKg - to.kg);
		to.kg += in;
		from.kg -= in;
		if (from.kg <= tiny)
			from = inventorySlot();
	}
	else
		std::swap(from, to);
}

bool inventory::split(int _from, int _to)
{
	if (_from == _to || _from < 0 || _to < 0 || _from >= slotCount || _to >= slotCount)
		return false;
	inventorySlot& from = slots[size_t(_from)];
	inventorySlot& to = slots[size_t(_to)];
	if (from.empty() || !to.empty() || from.kg <= 2.0 * tiny)
		return false;
	to.material = from.material;
	to.kg = from.kg * 0.5;
	from.kg -= to.kg;
	return true;
}

bool inventory::setSlot(int _index, const std::string& _material, double _kg)
{
	if (_index < 0 || _index >= slotCount)
		return false;
	if (_material.empty() || !(_kg > tiny))
	{
		slots[size_t(_index)] = inventorySlot();
		return true;
	}
	if (!isSolid(_material))
		return false;
	slots[size_t(_index)] = { _material, std::min(_kg, slotKg) };
	return true;
}

void inventory::clear()
{
	for (inventorySlot& s : slots)
		s = inventorySlot();
}

namespace carrying
{
	double take(tileObject& _store, inventory& _carried, const std::string& _material, double _kg)
	{
		tileObject& store = _store.machine();
		const double wanted = std::min({ _kg, _carried.room(_material), storage::amountOf(store, _material) });
		if (!(wanted > tiny))
			return 0.0;
		const double out = storage::take(store, _material, wanted);
		const double in = _carried.add(_material, out);
		if (out - in > tiny)
		{
			//(it can't happen, but nothing is lost if it does)
			if (const materialInfo* m = findMaterial(_material))
				storage::put(store, *m, out - in);
		}
		return in;
	}

	double put(tileObject& _store, inventory& _carried, const std::string& _material, double _kg)
	{
		tileObject& store = _store.machine();
		const materialInfo* m = findMaterial(_material);
		const double wanted = std::min(_kg, _carried.amountOf(_material));
		if (!m || !(wanted > tiny))
			return 0.0;
		const double in = storage::put(store, *m, wanted);
		return _carried.remove(_material, in);
	}
}

//---------------------------------------------------------------- walking ----------------------------------------------------------------

namespace
{
	const tile* tileAt(const isometricLevel& _level, sf::Vector2i _tile)
	{
		if (!_level.isInLevel(_tile))
			return nullptr;
		return &_level.levelTiles[size_t(_level.coords2TileIndex(_tile.x, _tile.y))];
	}

	//the closest point of a segment to a point, squared distance
	float segmentDistance2(sf::Vector2f _p, sf::Vector2f _a, sf::Vector2f _b)
	{
		const sf::Vector2f ab = _b - _a, ap = _p - _a;
		const float length2 = ab.x * ab.x + ab.y * ab.y;
		const float t = length2 > 0.f ? std::clamp((ap.x * ab.x + ap.y * ab.y) / length2, 0.f, 1.f) : 0.f;
		const sf::Vector2f d = _p - (_a + ab * t);
		return d.x * d.x + d.y * d.y;
	}

	//a tile's edge as a segment on the grid (0 UL -x, 1 UR -y, 2 LL +y, 3 LR +x)
	void edgeOf(sf::Vector2i _tile, int _side, sf::Vector2f& _a, sf::Vector2f& _b)
	{
		const float x = float(_tile.x), y = float(_tile.y);
		switch (_side & 3)
		{
		case 0: _a = { x - 0.5f, y - 0.5f }; _b = { x - 0.5f, y + 0.5f }; break;
		case 1: _a = { x - 0.5f, y - 0.5f }; _b = { x + 0.5f, y - 0.5f }; break;
		case 2: _a = { x - 0.5f, y + 0.5f }; _b = { x + 0.5f, y + 0.5f }; break;
		default: _a = { x + 0.5f, y - 0.5f }; _b = { x + 0.5f, y + 0.5f }; break;
		}
	}

	sf::Vector2i nearestTile(sf::Vector2f _at)
	{
		return sf::Vector2i(int(std::floor(_at.x + 0.5f)), int(std::floor(_at.y + 0.5f)));
	}
}

namespace
{
	//one deck's own answers
	bool walkableOn(const isometricLevel& _level, sf::Vector2i _tile)
	{
		const tile* t = tileAt(_level, _tile);
		if (!t || !_level.inArea(_tile))
			return false;
		//a floor or a frame to stand on; or out in the open, a walkway: something mounted outside that the player can pass
		//(a docking jetty, a docking collar)
		bool walkway = false;
		if (!t->hasFloor() && !t->hasFrame())
			t->forEachObject([&](tileObject* _o) {
				const tileObject& thing = _o->machine();
				if (_o->layer == tileLayer::fixture && thing.type && thing.type->outside && thing.type->passable && !thing.broken())
					walkway = true;
			});
		if (!t->hasFloor() && !t->hasFrame() && !walkway)
			return false;
		bool clear = true;
		t->forEachObject([&](tileObject* _o) {
			if (_o->layer == tileLayer::fixture && passing::stops(*_o))
				clear = false;
		});
		return clear;
	}
	//on a body with terrain: a floor at a point of the tile within a step of the height it is at (terrain::floorNear),
	//with nothing on this deck that stops it
	//a terrain beside it has a floor within a step of the player's height at a point of the tile (in its own heights)
	int landBesideAt(const walking::ground& _ground, sf::Vector2i _tile, sf::Vector2f _at)
	{
		for (size_t i = 0; i < _ground.besideLand.size(); i++)
		{
			const walking::ground::landBeside& l = _ground.besideLand[i];
			const sf::Vector2i t = _tile - l.offset;
			const sf::Vector2f at = _at - sf::Vector2f(l.offset);
			double floor = 0.0;
			if (l.land && l.land->floorNear(t.x, t.y, at.x, at.y, _ground.height + l.heightOffset, floor))
				return int(i);
		}
		return -1;
	}
	//(walking on terrain) a deck beside it it can step onto here: standing level with its own deck's floor (decks beside
	//it are given at its deck), and the deck beside walkable there
	bool deckBesideFromLand(const walking::ground& _ground, sf::Vector2i _tile)
	{
		const double deckFloor = std::floor(_ground.height / terrainTuning::stepsPerDeck + 1e-9) * terrainTuning::stepsPerDeck;
		return std::abs(_ground.height - deckFloor) <= terrainTuning::stepUp + 1e-9;
	}
	bool walkableLand(const walking::ground& _ground, sf::Vector2i _tile, sf::Vector2f _at)
	{
		double floor = 0.0;
		if (!_ground.land->floorNear(_tile.x, _tile.y, _at.x, _at.y, _ground.height, floor) || !_ground.own->inArea(_tile))
			return false;
		const tile* t = tileAt(*_ground.own, _tile);
		if (!t)
			return false;
		bool clear = true;
		t->forEachObject([&](tileObject* _o) {
			if (_o->layer == tileLayer::fixture && passing::stops(*_o))
				clear = false;
		});
		return clear;
	}
	//the deck has something on the tile (so a deck beside it can't be walked on there)
	bool takenOn(const isometricLevel& _level, sf::Vector2i _tile)
	{
		const tile* t = tileAt(_level, _tile);
		return t && _level.inArea(_tile) && t->hasAnything();
	}
	bool wallOnLevel(const isometricLevel& _level, sf::Vector2i _tile, int _side)
	{
		const tile* t = tileAt(_level, _tile);
		if (!t)
			return false;
		bool stops = false;
		t->forEachObject([&](tileObject* _o) {
			if (_o->layer == tileLayer::wall && _o->wallEdge == (_side & 3) && passing::stops(*_o))
				stops = true;
		});
		return stops;
	}
}

namespace
{
	//what a body turned from this one makes of a point of this deck: it has something there that can be walked on (1) or
	//can't (-1), or nothing (0)
	int turnedAt(const walking::ground& _ground, const walking::ground::turnedBeside& _body, sf::Vector2f _at)
	{
		const sf::Vector2f at = _body.toOther(_at);
		const sf::Vector2i t = nearestTile(at);
		if (_body.land)
		{
			double floor = 0.0;
			return _body.land->floorNear(t.x, t.y, at.x, at.y, _ground.height + _body.heightOffset, floor) ? 1 : 0;
		}
		if (walkableOn(*_body.deck, t))
			return !_ground.land || deckBesideFromLand(_ground, t) ? 1 : -1;
		return takenOn(*_body.deck, t) ? -1 : 0;
	}
	//a point can be stood on, whichever body has it
	bool standableAt(const walking::ground& _ground, sf::Vector2f _at)
	{
		const sf::Vector2i t = nearestTile(_at);
		//(on terrain, what stands on it decides first; else this deck does)
		if (!_ground.land && walking::walkableAt(_ground, t, _at))
			return true;
		if (!_ground.land && takenOn(*_ground.own, t))
			return false;
		for (const walking::ground::turnedBeside& b : _ground.turned)
			if (const int there = turnedAt(_ground, b, _at))
				return there > 0;
		return _ground.land && walking::walkableAt(_ground, t, _at);
	}
	//a wall on a deck within reach of a point of it
	bool wallNear(const isometricLevel& _level, sf::Vector2f _at, float _reach2)
	{
		const sf::Vector2i centre = nearestTile(_at);
		for (int dy = -1; dy <= 1; dy++)
			for (int dx = -1; dx <= 1; dx++)
				for (int side = 0; side < 4; side++)
				{
					const sf::Vector2i t(centre.x + dx, centre.y + dy);
					sf::Vector2f a, b;
					edgeOf(t, side, a, b);
					if (segmentDistance2(_at, a, b) < _reach2 && wallOnLevel(_level, t, side))
						return true;
				}
		return false;
	}
}

namespace walking
{
	double heightAt(const ground& _ground, sf::Vector2f _at)
	{
		if (!_ground.land)
			return 0.0;
		const sf::Vector2i t = nearestTile(_at);
		double floor = _ground.height;
		_ground.land->floorNear(t.x, t.y, _at.x, _at.y, _ground.height, floor);
		return floor;
	}

	sf::Vector2i startOnLand(const ground& _ground)
	{
		if (!_ground.land)
			return sf::Vector2i();
		const int w = _ground.land->width(), d = _ground.land->depth();
		const sf::Vector2f middle((w + 1) * 0.5f, (d + 1) * 0.5f);
		sf::Vector2i best;
		float bestDistance = std::numeric_limits<float>::max();
		for (int y = 1; y <= d; y++)
			for (int x = 1; x <= w; x++)
			{
				//on its surface
				if (!_ground.land->standable(x, y))
					continue;
				ground on = _ground;
				on.height = _ground.land->surfaceAt(x, y);
				if (!walkable(on, { x, y }) || !fits(on, sf::Vector2f(float(x), float(y)), player::radius))
					continue;
				const float dx = x - middle.x, dy = y - middle.y;
				if (dx * dx + dy * dy < bestDistance)
				{
					bestDistance = dx * dx + dy * dy;
					best = { x, y };
				}
			}
		return best;
	}

	bool walkable(const ground& _ground, sf::Vector2i _tile)
	{
		return walkableAt(_ground, _tile, sf::Vector2f(_tile));
	}

	bool walkableAt(const ground& _ground, sf::Vector2i _tile, sf::Vector2f _at)
	{
		if (_ground.land)
		{
			//where a deck beside it has something (a landed ship standing on the ground), that deck decides: onto it,
			//level with its floor, where it can be walked on
			for (const auto& [level, offset] : _ground.beside)
				if (takenOn(*level, _tile - offset))
					return deckBesideFromLand(_ground, _tile) && walkableOn(*level, _tile - offset);
			return walkableLand(_ground, _tile, _at);
		}
		if (walkableOn(*_ground.own, _tile))
			return true;
		if (takenOn(*_ground.own, _tile))
			return false;
		for (const auto& [level, offset] : _ground.beside)
			if (walkableOn(*level, _tile - offset))
				return true;
		//onto the terrain of a body beside it (out of a landed ship onto the ground)
		return landBesideAt(_ground, _tile, _at) >= 0;
	}

	bool wallOn(const ground& _ground, sf::Vector2i _tile, int _side)
	{
		if (wallOnLevel(*_ground.own, _tile, _side))
			return true;
		for (const auto& [level, offset] : _ground.beside)
			if (wallOnLevel(*level, _tile - offset, _side))
				return true;
		return false;
	}

	bool wallBetween(const ground& _ground, sf::Vector2i _tile, int _side)
	{
		return wallOn(_ground, _tile, _side) || wallOn(_ground, _tile + footprint::step(_side), connections::opposite(_side));
	}

	namespace
	{
		int turnedUnder(const ground& _ground, sf::Vector2f _at)
		{
			for (size_t i = 0; i < _ground.turned.size(); i++)
				if (const int there = turnedAt(_ground, _ground.turned[i], _at))
					return there > 0 ? int(_ground.beside.size() + _ground.besideLand.size() + i) : -1;
			return -1;
		}
	}

	int deckUnder(const ground& _ground, sf::Vector2f _at)
	{
		const sf::Vector2i t = nearestTile(_at);
		if (_ground.land)
		{
			//on terrain: a deck beside it it has stepped onto (one with something there), else its own ground
			for (size_t i = 0; i < _ground.beside.size(); i++)
				if (takenOn(*_ground.beside[i].first, t - _ground.beside[i].second))
					return deckBesideFromLand(_ground, t) && walkableOn(*_ground.beside[i].first, t - _ground.beside[i].second) ? int(i) : -1;
			return turnedUnder(_ground, _at);
		}
		if (walkableOn(*_ground.own, t) || takenOn(*_ground.own, t))
			return -1;
		for (size_t i = 0; i < _ground.beside.size(); i++)
			if (walkableOn(*_ground.beside[i].first, t - _ground.beside[i].second))
				return int(i);
		const int land = landBesideAt(_ground, t, _at);
		return land >= 0 ? int(_ground.beside.size()) + land : turnedUnder(_ground, _at);
	}

	bool fits(const ground& _ground, sf::Vector2f _at, float _radius)
	{
		const sf::Vector2i centre = nearestTile(_at);
		const float r2 = _radius * _radius - 1e-6f;
		//by a body turned another way the tiles don't meet edge to edge: points round the circle instead, each on whichever
		//body has it
		if (!_ground.turned.empty())
		{
			if (!standableAt(_ground, _at))
				return false;
			for (int k = 0; k < 24; k++)
			{
				const float way = float(k) * 0.26179939f;
				if (!standableAt(_ground, _at + sf::Vector2f(std::cos(way), std::sin(way)) * (_radius - 0.001f)))
					return false;
			}
			for (const ground::turnedBeside& b : _ground.turned)
				if (b.deck && wallNear(*b.deck, b.toOther(_at), r2))
					return false;
		}
		for (int dy = -1; dy <= 1; dy++)
			for (int dx = -1; dx <= 1; dx++)
			{
				const sf::Vector2i t(centre.x + dx, centre.y + dy);
				//over a tile it can't be on: the nearest point of that tile within reach
				const float nx = std::clamp(_at.x, t.x - 0.5f, t.x + 0.5f), ny = std::clamp(_at.y, t.y - 0.5f, t.y + 0.5f);
				const float near2 = (_at.x - nx) * (_at.x - nx) + (_at.y - ny) * (_at.y - ny);
				//(on terrain, a floor near its height where it would be over the tile)
				if (near2 < r2 && _ground.turned.empty() && !walkableAt(_ground, t, sf::Vector2f(nx, ny)))
					return false;
				//a wall on one of its edges within reach
				for (int side = 0; side < 4; side++)
				{
					sf::Vector2f a, b;
					edgeOf(t, side, a, b);
					if (segmentDistance2(_at, a, b) < r2 && wallOn(_ground, t, side))
						return false;
				}
			}
		return true;
	}

	std::vector<sf::Vector2i> tilesUnder(const isometricLevel& _level, sf::Vector2f _at, float _radius)
	{
		std::vector<sf::Vector2i> under;
		const sf::Vector2i centre = nearestTile(_at);
		const float r2 = _radius * _radius;
		for (int dy = -1; dy <= 1; dy++)
			for (int dx = -1; dx <= 1; dx++)
			{
				const sf::Vector2i t(centre.x + dx, centre.y + dy);
				const float nx = std::clamp(_at.x, t.x - 0.5f, t.x + 0.5f), ny = std::clamp(_at.y, t.y - 0.5f, t.y + 0.5f);
				if ((dx == 0 && dy == 0) || (_at.x - nx) * (_at.x - nx) + (_at.y - ny) * (_at.y - ny) < r2)
					if (_level.isInLevel(t))
						under.push_back(t);
			}
		//(the loops go row by row, as the tiles are drawn on a deck that isn't turned)
		if (const int heading = _level.getHeading())
			std::sort(under.begin(), under.end(), [&](sf::Vector2i _a, sf::Vector2i _b) { return turning::before(_a, _b, heading); });
		return under;
	}

	sf::Vector2i startTile(const isometricLevel& _level, const sf::Vector2i* _near)
	{
		const int w = int(_level.getSizeW()), h = int(_level.getSizeH());
		//what to be near: the containers, else the middle of the floors
		std::vector<sf::Vector2f> near;
		sf::Vector2f floorSum;
		int floors = 0;
		for (int y = 1; y <= h; y++)
			for (int x = 1; x <= w; x++)
			{
				const tile& t = _level.levelTiles[size_t(_level.coords2TileIndex(x, y))];
				if (t.hasFloor())
				{
					floorSum += sf::Vector2f(float(x), float(y));
					floors++;
				}
				t.forEachObject([&](tileObject* _o) {
					if (_o->type && !_o->isPart() && storage::isStore(*_o))
						near.push_back(sf::Vector2f(float(x), float(y)));
				});
			}
		if (_near)
			near.assign(1, sf::Vector2f(*_near));
		else if (near.empty() && floors > 0)
			near.push_back(floorSum / float(floors));
		sf::Vector2i best;
		float bestDistance = std::numeric_limits<float>::max();
		for (int y = 1; y <= h; y++)
			for (int x = 1; x <= w; x++)
			{
				//a tile with room to stand: the player fits on its middle
				if (!walkable(_level, { x, y }) || !fits(_level, sf::Vector2f(float(x), float(y)), player::radius))
					continue;
				for (const sf::Vector2f& n : near)
				{
					const float d = (n.x - x) * (n.x - x) + (n.y - y) * (n.y - y);
					if (d < bestDistance)
					{
						bestDistance = d;
						best = { x, y };
					}
				}
				if (near.empty() && bestDistance == std::numeric_limits<float>::max())
				{
					best = { x, y };
					bestDistance = 0.f;
				}
			}
		return best;
	}

	sf::Vector2f screenToGrid(sf::Vector2f _screen, int _heading)
	{
		//screen right is the grid's (1, -1), screen down its (1, 1): the tiles are twice as wide as they are tall
		const float k = 0.70710678f;
		const sf::Vector2f way((_screen.x + _screen.y) * k, (_screen.y - _screen.x) * k);
		return _heading == 0 ? way : turning::unturned(way, _heading);
	}
}

//---------------------------------------------------------------- the player ----------------------------------------------------------------

bool player::placeAtStart(int _vessel, int _deck, const isometricLevel& _level, const sf::Vector2i* _near)
{
	const sf::Vector2i start = walking::startTile(_level, _near);
	if (start == sf::Vector2i())
		return false;
	vessel = _vessel;
	deck = _deck;
	position = sf::Vector2f(start);
	placed = true;
	return true;
}

bool player::placeOnLand(int _vessel, const walking::ground& _ground)
{
	const sf::Vector2i start = walking::startOnLand(_ground);
	if (start == sf::Vector2i())
		return false;
	vessel = _vessel;
	position = sf::Vector2f(start);
	height = _ground.land->surfaceAt(position.x, position.y);
	deck = deckAt(_ground);
	placed = true;
	return true;
}

int player::deckAt(const walking::ground& _ground) const
{
	//the deck whose floor is at or below its height: each deck is terrainTuning::stepsPerDeck half steps high
	const int top = std::max(_ground.decks - 1, 0);
	return std::clamp(int(std::floor(height / terrainTuning::stepsPerDeck + 1e-9)), 0, top);
}

bool player::walk(const walking::ground& _level, sf::Vector2f _screenWay, float _seconds)
{
	sf::Vector2f way = walking::screenToGrid(_screenWay, _level.own ? _level.own->getHeading() : 0);
	const float length = std::sqrt(way.x * way.x + way.y * way.y);
	if (length < 1e-4f || !(_seconds > 0.f))
		return false;
	facing = way / length;
	const float distance = speed * std::min(_seconds, 0.1f) * std::min(length, 1.f);
	const int steps = std::max(1, int(std::ceil(distance / 0.05f)));
	const sf::Vector2f step = facing * (distance / float(steps));
	const sf::Vector2f from = position;
	//on terrain, each step goes onto the floor nearest the height it is at (so it keeps to a cave, or to the ground over it)
	walking::ground on = _level;
	on.height = height;
	for (int i = 0; i < steps; i++)
	{
		//stuck where it doesn't fit (built on): free to move until it does
		const bool stuck = !walking::fits(on, position, radius);
		const sf::Vector2f tries[3] = { position + step, position + sf::Vector2f(step.x, 0.f), position + sf::Vector2f(0.f, step.y) };
		bool moved = false;
		for (const sf::Vector2f& to : tries)
		{
			if (to == position)
				continue;
			if (stuck || walking::fits(on, to, radius))
			{
				position = to;
				moved = true;
				if (on.land)
					on.height = walking::heightAt(on, position);
				break;
			}
		}
		if (!moved)
			break;
	}
	//on terrain, the deck goes with the height it is standing at
	if (_level.land)
	{
		height = on.height;
		deck = deckAt(_level);
	}
	return position != from;
}

sf::Vector2i player::tile() const
{
	return nearestTile(position);
}

bool player::reaches(int _vessel, int _deck, sf::Vector2i _tile) const
{
	if (!placed || _vessel != vessel || _deck != deck)
		return false;
	const sf::Vector2i here = tile();
	return std::abs(here.x - _tile.x) <= 1 && std::abs(here.y - _tile.y) <= 1;
}

bool player::reaches(int _vessel, int _deck, const std::vector<sf::Vector2i>& _tiles) const
{
	for (const sf::Vector2i& t : _tiles)
		if (reaches(_vessel, _deck, t))
			return true;
	return false;
}

//---------------------------------------------------------------- its pictures ----------------------------------------------------------------

int playerArt::frameFor(sf::Vector2f _facing)
{
	//its way round the upright, seen from the screen: 0 towards you, then clockwise as seen from above (towards the right)
	const float right = (_facing.x - _facing.y) * 0.70710678f, towards = (_facing.x + _facing.y) * 0.70710678f;
	const float angle = std::atan2(right, towards);
	int frame = int(std::lround(angle / (3.14159265f / 4.f)));
	return ((frame % frames) + frames) % frames;
}

bool playerArt::make()
{
	const unsigned w = unsigned(frameWidth * frames), h = unsigned(frameHeight);
	sf::Image colourImage, normalImage, litImage, darkImage;
	colourImage.create(w, h, sf::Color::Transparent);
	normalImage.create(w, h, sf::Color(128, 238, 191, 0));
	litImage.create(w, h, sf::Color::Transparent);
	darkImage.create(w, h, sf::Color::Transparent);
	const float R = bodyRadius, H = bodyHeight, pi = 3.14159265f;
	auto normalColour = [](float _x, float _y, float _z, float _height) {
		auto byte = [](float _v) { return sf::Uint8(std::clamp(int(std::lround((_v * 0.5f + 0.5f) * 255.f)), 0, 255)); };
		return sf::Color(byte(_x), byte(_y), byte(_z), sf::Uint8(std::clamp(int(std::lround(_height)), 0, 255)));
	};
	auto shade = [](sf::Color _c, float _k) {
		auto m = [&](sf::Uint8 _v) { return sf::Uint8(std::clamp(int(_v * _k), 0, 255)); };
		return sf::Color(m(_c.r), m(_c.g), m(_c.b), _c.a);
	};
	const sf::Color steel(168, 172, 180), skirt(62, 64, 70), band(222, 152, 44), cap(204, 208, 214), rim(128, 132, 140);
	const sf::Color glass(28, 32, 40), lensCore(236, 214, 160), status(255, 178, 60), beam(255, 236, 190);
	for (int f = 0; f < frames; f++)
	{
		//the lens's way round, as frameFor counts it
		const float lensAngle = float(f) * pi / 4.f;
		const float ox = float(f * frameWidth);
		for (unsigned py = 0; py < h; py++)
			for (unsigned px = 0; px < unsigned(frameWidth); px++)
			{
				const float x = (float(px) + 0.5f - baseX) / R;
				const float y = float(py) + 0.5f;
				const unsigned ix = unsigned(ox) + px;
				//the top: an ellipse at its full height
				const float topY = (y - (baseY - H)) / (R * 0.5f);
				if (x * x + topY * topY <= 1.f)
				{
					const float edge = x * x + topY * topY;
					sf::Color c = edge > 0.72f ? rim : cap;
					const bool led = std::abs(x) < 0.2f && std::abs(topY) < 0.35f;
					if (led)
					{
						c = status;
						litImage.setPixel(ix, py, status);
						darkImage.setPixel(ix, py, status);
					}
					colourImage.setPixel(ix, py, c);
					normalImage.setPixel(ix, py, normalColour(0.f, 0.866f, 0.5f, H));
					continue;
				}
				//the side: its front half, each column a way round it
				if (std::abs(x) > 1.f)
					continue;
				const float around = std::asin(x);            //0 facing you, + to the right
				const float cosA = std::cos(around);
				const float frontBase = baseY + R * 0.5f * cosA;
				const float height = frontBase - y;
				if (height < 0.f || height > H)
					continue;
				//lit from the upper left, as the art is
				const float light = 0.62f + 0.38f * std::max(0.f, std::sin(around) * -0.55f + cosA * 0.83f);
				sf::Color c = height < 3.f ? skirt : (height > H - 6.f && height < H - 3.f) ? band : steel;
				float d = std::remainder(around - lensAngle, 2.f * pi);
				const bool lens = std::abs(d) < 0.46f && height > lensHeight - 4.f && height < lensHeight + 3.f;
				if (lens)
				{
					const bool core = std::abs(d) < 0.24f && height > lensHeight - 2.f && height < lensHeight + 1.5f;
					c = core ? lensCore : glass;
					if (core)
						litImage.setPixel(ix, py, beam);
				}
				colourImage.setPixel(ix, py, lens ? c : shade(c, light));
				normalImage.setPixel(ix, py, normalColour(std::sin(around), -0.5f * cosA, 0.866f * cosA, height));
			}
	}
	made = colours.loadFromImage(colourImage) && normals.loadFromImage(normalImage) && glowLit.loadFromImage(litImage) &&
		glowDark.loadFromImage(darkImage);
	return made;
}
