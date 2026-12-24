#include "mining.h"
#include "electricalNetwork.h"
#include "limpets.h"
#include "station.h"
#include "terrain.h"
#include "tileCatalogue.h"
#include <SFML/Graphics.hpp>
#include <algorithm>
#include <cmath>
#include <map>

namespace
{
	void addKg(std::vector<std::pair<std::string, double>>& _list, const std::string& _material, double _kg)
	{
		for (auto& [material, kg] : _list)
			if (material == _material)
			{
				kg += _kg;
				return;
			}
		_list.push_back({ _material, _kg });
	}

	//cuts into a copy of the ground, noting what it changes
	struct cutter
	{
		terrain ground;
		std::map<std::pair<int, int>, int> corners;
		miningCut cut;

		void clearCell(int _x, int _y, int _z)
		{
			const std::uint8_t g = ground.cell(_x, _y, _z);
			if (g == 0)
				return;
			ground.setCell(_x, _y, _z, 0);
			cut.cells.push_back({ _x, _y, _z });
			if (const groundInfo* info = findGround(ground.groundKey(g)))
			{
				cut.kg += info->kg;
				if (!info->yields.empty())
					addKg(cut.yields, info->yields, info->kg);
			}
		}

		//a corner brought down, and the rock of the tiles round it that stands over their tops now taken off
		void lower(int _i, int _j, int _height)
		{
			ground.setCorner(_i, _j, _height);
			corners[{ _i, _j }] = _height;
			for (int y = _j; y <= _j + 1; y++)
				for (int x = _i; x <= _i + 1; x++)
					settle(x, y);
		}

		void settle(int _x, int _y)
		{
			if (!ground.inside(_x, _y) || !ground.hasGround(_x, _y))
				return;
			//down to its foot: the last of the column goes
			if (ground.baseOf(_x, _y) <= ground.bottomOf(_x, _y))
			{
				for (int z = ground.columnTop(_x, _y) - 1; z >= 0; z--)
					clearCell(_x, _y, z);
				return;
			}
			const std::array<int, 4> drawn = ground.topOf(_x, _y);
			const int top = *std::max_element(drawn.begin(), drawn.end());
			for (int z = ground.columnTop(_x, _y) - 1; z >= top; z--)
				clearCell(_x, _y, z);
			//a cave opened from above: its floor is the surface now
			const int left = ground.columnTop(_x, _y);
			if (left > 0 && left < top)
				for (int j = _y - 1; j <= _y; j++)
					for (int i = _x - 1; i <= _x; i++)
						if (ground.corner(i, j) > left)
							lower(i, j, left);
		}
	};
}

const char* miningStatusName(miningStatus _status)
{
	switch (_status)
	{
	case miningStatus::broken: return "broken";
	case miningStatus::notParked: return "it works on a ship parked beside an asteroid";
	case miningStatus::nothingInReach: return "no asteroid within its reach";
	case miningStatus::starting: return "starting";
	case miningStatus::noPower: return "no power";
	case miningStatus::cutting: return "cutting";
	case miningStatus::piledUp: return "waiting: too many loose pieces, a limpet needs to fetch some";
	default: return "off";
	}
}

miningCut miningSystem::planCut(const terrain& _ground, sf::Vector2i _tile)
{
	const int x = _tile.x, y = _tile.y;
	if (!_ground.inside(x, y) || !_ground.hasGround(x, y))
		return {};
	cutter c;
	c.ground = _ground;
	//its highest corner down a half step at a time, until that takes some rock with it
	const sf::Vector2i own[4] = { { x - 1, y - 1 }, { x, y - 1 }, { x, y }, { x - 1, y } };
	while (c.cut.cells.empty())
	{
		sf::Vector2i highest = own[0];
		for (const sf::Vector2i& k : own)
			if (c.ground.corner(k.x, k.y) > c.ground.corner(highest.x, highest.y))
				highest = k;
		const int height = c.ground.corner(highest.x, highest.y);
		if (height <= 0)
			break;
		c.lower(highest.x, highest.y, height - 1);
	}
	for (const auto& [at, height] : c.corners)
		c.cut.corners.push_back({ at.first, at.second, height });
	return c.cut;
}

void miningSystem::apply(terrain& _ground, const miningCut& _cut)
{
	for (const miningCut::cornerChange& k : _cut.corners)
		_ground.setCorner(k.i, k.j, k.height);
	for (const miningCut::cell& c : _cut.cells)
		_ground.setCell(c.x, c.y, c.z, 0);
	//(nor does anything lie where it was cut)
	for (const miningCut::cornerChange& k : _cut.corners)
		for (int y = k.j; y <= k.j + 1; y++)
			for (int x = k.i; x <= k.i + 1; x++)
				_ground.clearDetail(x, y);
	for (const miningCut::cell& c : _cut.cells)
		_ground.clearDetail(c.x, c.y);
	_ground.changed();
}

miningSystem::miningSystem(station& _station, electricalNetwork* _power)
	: stationRef(&_station), power(_power)
{
}

const miningLaser* miningSystem::laserOf(const tileObject& _object) const
{
	for (const miningLaser& l : list)
		if (l.object == &_object)
			return &l;
	return nullptr;
}

void miningSystem::update()
{
	if (built && seenRevision == stationRef->getRevision())
		return;
	built = true;
	seenRevision = stationRef->getRevision();
	std::vector<miningLaser> before;
	before.swap(list);
	for (int lv = 0; lv < stationRef->getLayerListSize(); lv++)
	{
		isometricLevel& level = *stationRef->getIsoLevel(float(lv));
		const int w = int(level.getSizeW());
		for (int i : level.builtTiles())
			level.levelTiles[size_t(i)].forEachObject([&](tileObject* _o) {
				if (!_o->type || _o->isPart() || !_o->type->mining.isLaser())
					return;
				miningLaser l;
				const sf::Vector2i at(i % w + 1, i / w + 1);
				//the one that was there goes on with what it was doing
				for (const miningLaser& old : before)
					if (old.level == lv && old.tile == at)
						l = old;
				l.object = _o;
				l.level = lv;
				l.tile = at;
				list.push_back(l);
			});
	}
}

bool miningSystem::aim(miningLaser& _laser, double _reach, const std::vector<miningTarget>& _targets, const miningTarget*& _at) const
{
	double nearest = _reach * _reach + 1e-6;
	int highest = 0;
	_at = nullptr;
	const int r = int(std::ceil(_reach)) + 1;
	for (const miningTarget& t : _targets)
	{
		const sf::Vector2<double> at = t.fromShip(sf::Vector2<double>(_laser.tile.x, _laser.tile.y));
		const sf::Vector2i from(int(std::lround(at.x)), int(std::lround(at.y)));
		for (int dy = -r; dy <= r; dy++)
			for (int dx = -r; dx <= r; dx++)
			{
				const int x = from.x + dx, y = from.y + dy;
				const double d = (x - at.x) * (x - at.x) + (y - at.y) * (y - at.y);
				if (d > nearest || !t.ground->inside(x, y))
					continue;
				const int top = t.ground->columnTop(x, y);
				if (top == 0 || (_at && d == nearest && top <= highest))
					continue;
				nearest = d;
				highest = top;
				_at = &t;
				_laser.target = { x, y };
			}
	}
	return _at != nullptr;
}

void miningSystem::tick(double _dt)
{
	update();
	if (list.empty() || _dt <= 0.0)
		return;
	std::vector<miningTarget> targets;
	const bool parked = findTargets && findTargets(targets);
	for (miningLaser& l : list)
	{
		const tileTypeInfo& type = *l.object->type;
		const int device = power ? power->loadOf(*l.object, l.level, l.tile) : -1;
		const double rated = electrical::ratedLoadWatts(type.electrical);
		l.powerShare = 0.0;
		const miningTarget* at = nullptr;
		if (l.object->broken())
			l.status = miningStatus::broken;
		else if (findSetting(type, "on") && l.object->getSetting("on") == 0.0)
			l.status = miningStatus::off;
		else if (!parked)
			l.status = miningStatus::notParked;
		else if (!aim(l, type.mining.reach, targets, at))
			l.status = miningStatus::nothingInReach;
		else if (looseNear && looseNear(*at, l.target) >= limpetTuning::pileLimit)
			l.status = miningStatus::piledUp;
		else
		{
			//its cut, worked out again when the rock has changed (another laser's cut) or it is another asteroid's
			if (l.plannedOn != at->ground || l.plannedRevision != at->ground->revision() || l.plannedTile != l.target || l.cut.empty())
			{
				if (l.plannedOn != at->ground)
					l.cutKg = 0.0;
				l.cut = planCut(*at->ground, l.target);
				l.plannedOn = at->ground;
				l.plannedRevision = at->ground->revision();
				l.plannedTile = l.target;
			}
			l.asteroid = at->name;
			l.targetTop = at->ground->columnTop(l.target.x, l.target.y);
			l.targetAt = at->toShip(sf::Vector2<double>(l.target.x, l.target.y));
			l.targetDeckOffset = at->deckOffset;
			if (rated > 0.0 && power)
				l.powerShare = device >= 0 ? std::clamp(power->devices()[size_t(device)].power.real() / rated, 0.0, 1.0) : 0.0;
			else
				l.powerShare = 1.0;
			if (l.idle && rated > 0.0 && power && device >= 0)
				l.status = miningStatus::starting;   //its power comes back on from the next tick
			else if (l.powerShare < miningTuning::minimumPower)
				l.status = miningStatus::noPower;
			else
			{
				l.status = miningStatus::cutting;
				//(a damaged one cuts slower)
				l.cutKg += type.mining.kgPerSecond * l.powerShare * l.object->condition() * _dt;
				if (l.cutKg >= l.cut.kg)
				{
					apply(*at->ground, l.cut);
					l.cutKg = 0.0;
					if (throwOff)
						throwOff(*at, l.target, l.targetTop, l.cut.yields);
					l.cut = miningCut();
				}
			}
		}
		//nothing to cut: its power goes off until there is
		l.idle = l.status != miningStatus::cutting && l.status != miningStatus::starting && l.status != miningStatus::noPower;
		if (power && device >= 0)
			power->setLoadIdle(power->devices()[size_t(device)].key, l.idle);
	}
}

namespace miningView
{
	void draw(sf::RenderTarget& _target, const isometricLevel& _shown, int _shownDeck, const miningSystem& _mining, sf::Vector2<double> _corner,
		int _deckOffset, bool _uncut, float _seconds, int _turn)
	{
		auto onShown = [&](sf::Vector2<double> _at) { return _shown.tileCentreWorld(sf::Vector2f(_corner + turning::turnedPlace(_at, _turn))); };
		const float H = terrainTuning::stepPx;
		const float per = float(terrainTuning::stepsPerDeck);
		for (const miningLaser& l : _mining.lasers())
		{
			const int deck = l.level + _deckOffset;
			if (l.status != miningStatus::cutting || (deck > _shownDeck && !_uncut))
				continue;
			//from its lens to the top of the rock (as the cutaway shows it)
			const sf::Vector2f from = onShown(sf::Vector2<double>(l.tile.x, l.tile.y)) - sf::Vector2f(0.f, float(deck - _shownDeck) * per * H + 29.f);
			float top = float(l.targetTop) + float(l.targetDeckOffset + _deckOffset - _shownDeck) * per;
			if (!_uncut)
				top = std::min(top, per);
			const sf::Vector2f to = onShown(l.targetAt) - sf::Vector2f(0.f, top * H);
			const sf::Vector2f along = to - from;
			const float length = std::hypot(along.x, along.y);
			if (length < 1.f)
				continue;
			const sf::Vector2f across(-along.y / length, along.x / length);
			const float flicker = 0.85f + 0.15f * std::sin(_seconds * 41.f + float(l.tile.x)) * std::sin(_seconds * 17.f);
			auto beam = [&](float _half, sf::Color _colour) {
				_colour.a = sf::Uint8(float(_colour.a) * flicker);
				const sf::Color clear(_colour.r, _colour.g, _colour.b, 0);
				for (float side : { -1.f, 1.f })
				{
					const sf::Vector2f edge = across * (_half * side);
					const sf::Vertex quad[4] = { { from, _colour }, { to, _colour }, { to + edge, clear }, { from + edge, clear } };
					_target.draw(quad, 4, sf::Quads, sf::BlendAdd);
				}
			};
			beam(7.f, sf::Color(255, 90, 40, 110));
			beam(2.2f, sf::Color(255, 225, 190, 255));
			//where it bites: a hot spot, and grit thrown up from it
			auto spot = [&](sf::Vector2f _at, float _radius, sf::Color _colour) {
				sf::VertexArray fan(sf::TriangleFan);
				fan.append({ _at, _colour });
				for (int k = 0; k <= 16; k++)
					fan.append({ _at + sf::Vector2f(std::cos(k * 0.3926991f), std::sin(k * 0.3926991f) * 0.6f) * _radius, sf::Color(_colour.r, _colour.g, _colour.b, 0) });
				_target.draw(fan, sf::BlendAdd);
			};
			spot(to, 26.f * flicker, sf::Color(255, 110, 40, 200));
			spot(to, 9.f, sf::Color(255, 235, 200, 255));
			for (int k = 0; k < 9; k++)
			{
				const float t = std::fmod(_seconds * (0.9f + 0.13f * float(k)) + float(k) * 0.37f, 1.f);
				const float way = float(k) * 2.4f;
				const sf::Vector2f at = to + sf::Vector2f(std::cos(way) * 30.f * t, std::sin(way) * 12.f * t - 34.f * t * (1.2f - t));
				spot(at, 2.6f, sf::Color(255, 190, 110, sf::Uint8(255.f * (1.f - t))));
			}
		}
	}
}
