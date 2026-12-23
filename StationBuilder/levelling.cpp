#include "levelling.h"
#include "station.h"
#include "terrain.h"
#include "tileCatalogue.h"
#include <algorithm>
#include <cmath>

namespace
{
	//a tile's highest corner as drawn (each corner at most maxRise over its lowest), with its corners read by _corner
	template <typename cornerRead>
	int drawnTop(int _x, int _y, cornerRead _corner)
	{
		const int c[4] = { _corner(_x - 1, _y - 1), _corner(_x, _y - 1), _corner(_x, _y), _corner(_x - 1, _y) };
		const int base = std::min(std::min(c[0], c[1]), std::min(c[2], c[3]));
		int top = base;
		for (int v : c)
			top = std::max(top, base + std::min(v - base, terrainTuning::maxRise));
		return top;
	}

	void addMove(levelPlan& _plan, const std::string& _material, double _kg, bool _cut)
	{
		for (levelPlan::move& m : _plan.moves)
			if (m.material == _material && m.cut == _cut)
			{
				m.kg += _kg;
				return;
			}
		_plan.moves.push_back({ _material, _kg, _cut });
	}
}

double levelPlan::cutKg() const
{
	double kg = 0.0;
	for (const move& m : moves)
		kg += m.cut ? m.kg : 0.0;
	return kg;
}

double levelPlan::fillKg() const
{
	double kg = 0.0;
	for (const move& m : moves)
		kg += m.cut ? 0.0 : m.kg;
	return kg;
}

double levelJob::progress() const
{
	double total = 0.0, done = 0.0;
	for (size_t k = 0; k < plan.moves.size(); k++)
	{
		total += plan.moves[k].kg;
		done += k < moved.size() ? moved[k] : 0.0;
	}
	return total > 0.0 ? std::clamp(done / total, 0.0, 1.0) : 0.0;
}

levellingSystem::levellingSystem(station& _station)
	: stationRef(&_station)
{
}

bool levellingSystem::level(sf::Vector2i _t) const
{
	if (!ground || !ground->inside(_t.x, _t.y) || !ground->hasGround(_t.x, _t.y))
		return false;
	const std::array<int, 4> c = ground->cornersOf(_t.x, _t.y);
	return c[0] == c[1] && c[1] == c[2] && c[2] == c[3] && c[0] % terrainTuning::stepsPerDeck == 0;
}

levelPlan levellingSystem::plan(sf::Vector2i _t) const
{
	levelPlan p;
	const int x = _t.x, y = _t.y, per = terrainTuning::stepsPerDeck;
	if (!ground || !ground->inside(x, y) || !ground->hasGround(x, y))
	{
		p.problem = "there is no ground here";
		return p;
	}
	//the whole deck nearest its corners, with rock under it (over a floating body's foot)
	const std::array<int, 4> c = ground->cornersOf(x, y);
	int height = int(std::lround(double(c[0] + c[1] + c[2] + c[3]) / (4.0 * per))) * per;
	height = std::clamp(height, 0, (ground->height() / per) * per);
	const int foot = ground->bottomOf(x, y);
	if (height <= foot)
		height = (foot / per + 1) * per;
	if (height > ground->height())
	{
		p.problem = "it is too near the top of the terrain";
		return p;
	}
	if (ground->underWater(x, y) || double(height) < ground->waterLevel())
	{
		p.problem = ground->underWater(x, y) ? "it is under water" : "water would come in: it is too low";
		return p;
	}
	p.height = height;

	//its corners go to that height; one it shares with a levelled tile higher up stays there (the higher terrace stays
	//flat, and this tile slopes up to it)
	const sf::Vector2i own[4] = { { x - 1, y - 1 }, { x, y - 1 }, { x, y }, { x - 1, y } };
	for (const sf::Vector2i& k : own)
	{
		int v = height;
		for (int ty = k.y; ty <= k.y + 1; ty++)
			for (int tx = k.x; tx <= k.x + 1; tx++)
				if (sf::Vector2i(tx, ty) != _t && level({ tx, ty }))
					v = std::max(v, ground->corner(tx - 1, ty - 1));
		if (v != ground->corner(k.x, k.y))
			p.corners.push_back({ k.x, k.y, v });
	}
	auto newCorner = [&](int _i, int _j) {
		for (const levelPlan::cornerChange& k : p.corners)
			if (k.i == std::clamp(_i, 0, ground->width()) && k.j == std::clamp(_j, 0, ground->depth()))
				return k.height;
		return ground->corner(_i, _j);
	};
	auto oldCorner = [&](int _i, int _j) { return ground->corner(_i, _j); };

	//the columns whose corners move (its own and its neighbours'): rock over their new tops cut, and under them filled
	const std::uint8_t centreTop = ground->cell(x, y, ground->columnTop(x, y) - 1);
	//what is in storage, looked up once a material (less what this plan has already filled with)
	std::vector<std::pair<std::string, double>> stored;
	auto storedKg = [&](const std::string& _material) -> double& {
		for (auto& [m, kg] : stored)
			if (m == _material)
				return kg;
		stored.push_back({ _material, inStore(_material) });
		return stored.back().second;
	};
	//the ground _cells cells of a column are filled with: its top ground, the levelled tile's, then any of the terrain's
	//that yields something; the first with enough of its yield in storage (none: the first, which waits for it)
	auto fillWith = [&](std::uint8_t _top, int _cells) {
		std::vector<std::uint8_t> choices = { _top, centreTop };
		for (size_t n = 1; n < ground->palette().size(); n++)
			choices.push_back(std::uint8_t(n));
		std::uint8_t first = 0;
		for (std::uint8_t g : choices)
		{
			const groundInfo* info = g ? findGround(ground->groundKey(g)) : nullptr;
			if (!info || info->yields.empty())
				continue;
			if (first == 0)
				first = g;
			double& kg = storedKg(info->yields);
			if (kg >= info->kg * _cells - 1e-6)
			{
				kg -= info->kg * _cells;
				return g;
			}
		}
		return first;
	};
	for (int cy = y - 1; cy <= y + 1; cy++)
		for (int cx = x - 1; cx <= x + 1; cx++)
		{
			if (!ground->inside(cx, cy) || !ground->hasGround(cx, cy))
				continue;
			const int oldTop = std::max(drawnTop(cx, cy, oldCorner), ground->columnTop(cx, cy));
			const int newTop = drawnTop(cx, cy, newCorner);
			for (int z = newTop; z < oldTop; z++)
			{
				const std::uint8_t g = ground->cell(cx, cy, z);
				if (g == 0)
					continue;
				const groundInfo* info = findGround(ground->groundKey(g));
				if (!info || info->yields.empty())
				{
					p.problem = (info ? info->name : std::string("this ground")) + " can't be cut";
					return p;
				}
				p.cells.push_back({ cx, cy, z, 0 });
				addMove(p, info->yields, info->kg, true);
			}
			if (newTop > oldTop)
			{
				int cells = 0;
				for (int z = std::max(oldTop, ground->bottomOf(cx, cy)); z < newTop && z < ground->height(); z++)
					cells += ground->cell(cx, cy, z) == 0;
				const std::uint8_t g = fillWith(ground->cell(cx, cy, ground->columnTop(cx, cy) - 1), cells);
				const groundInfo* info = g ? findGround(ground->groundKey(g)) : nullptr;
				if (!info || info->yields.empty())
				{
					p.problem = "none of this ground gives anything to fill with";
					return p;
				}
				for (int z = std::max(oldTop, ground->bottomOf(cx, cy)); z < newTop && z < ground->height(); z++)
				{
					if (ground->cell(cx, cy, z) != 0)
						continue;
					//rock can't be filled into a deck where something is built on that tile
					const int deck = z / per;
					if (deck < stationRef->getLayerListSize())
					{
						isometricLevel& lv = *stationRef->getIsoLevel(float(deck));
						if (lv.isInLevel({ cx, cy }) && lv.levelTiles[size_t(lv.coords2TileIndex(cx, cy))].hasAnything())
						{
							p.problem = "something built is in the way";
							return p;
						}
					}
					p.cells.push_back({ cx, cy, z, g });
					addMove(p, info->yields, info->kg, false);
				}
			}
		}
	return p;
}

bool levellingSystem::marked(sf::Vector2i _tile) const
{
	return std::any_of(list.begin(), list.end(), [&](const levelJob& _job) { return _job.tile == _tile; });
}

bool levellingSystem::mark(sf::Vector2i _tile)
{
	if (!ground || marked(_tile) || level(_tile))
		return false;
	const levelPlan p = plan(_tile);
	if (!p.problem.empty())
	{
		problem = p.problem;
		return false;
	}
	if (p.corners.empty() && p.cells.empty())
		return false;
	levelJob job;
	job.tile = _tile;
	list.push_back(job);
	return true;
}

int levellingSystem::markArea(sf::Vector2i _a, sf::Vector2i _b)
{
	int count = 0;
	for (int y = std::min(_a.y, _b.y); y <= std::max(_a.y, _b.y); y++)
		for (int x = std::min(_a.x, _b.x); x <= std::max(_a.x, _b.x); x++)
			count += mark({ x, y }) ? 1 : 0;
	return count;
}

void levellingSystem::cancel(sf::Vector2i _tile)
{
	list.erase(std::remove_if(list.begin(), list.end(), [&](const levelJob& _job) { return _job.tile == _tile; }), list.end());
}

bool levellingSystem::restore(sf::Vector2i _tile, const std::vector<levelPlan::move>& _moved)
{
	if (!ground || marked(_tile))
		return false;
	levelJob job;
	job.tile = _tile;
	if (!_moved.empty())
	{
		job.plan = plan(_tile);
		if (!job.plan.problem.empty() || (job.plan.corners.empty() && job.plan.cells.empty()))
			return false;
		job.started = true;
		job.moved.assign(job.plan.moves.size(), 0.0);
		for (size_t k = 0; k < job.plan.moves.size(); k++)
			for (const levelPlan::move& m : _moved)
				if (m.material == job.plan.moves[k].material && m.cut == job.plan.moves[k].cut)
					job.moved[k] = std::min(m.kg, job.plan.moves[k].kg);
	}
	list.push_back(job);
	return true;
}

std::string levellingSystem::takeProblem()
{
	std::string text;
	text.swap(problem);
	return text;
}

void levellingSystem::storesOn(station& _station, std::vector<tileObject*>& _list)
{
	for (int lv = 0; lv < _station.getLayerListSize(); lv++)
	{
		isometricLevel& level = *_station.getIsoLevel(float(lv));
		for (int i : level.builtTiles())
			level.levelTiles[size_t(i)].forEachObject([&](tileObject* _o) {
				if (_o->type && !_o->isPart() && storage::isStore(*_o))
					_list.push_back(_o);
			});
	}
}

std::vector<tileObject*> levellingSystem::stores() const
{
	std::vector<tileObject*> found;
	storesOn(*stationRef, found);
	if (moreStores)
		moreStores(found);
	return found;
}

double levellingSystem::inStore(const std::string& _material) const
{
	double kg = 0.0;
	for (const tileObject* store : stores())
		kg += storage::amountOf(*store, _material);
	return kg;
}

void levellingSystem::apply(const levelPlan& _plan)
{
	for (const levelPlan::cornerChange& k : _plan.corners)
		ground->setCorner(k.i, k.j, k.height);
	for (const levelPlan::cellChange& c : _plan.cells)
		ground->setCell(c.x, c.y, c.z, c.ground);
	//nothing lies on ground that was moved: the tiles round every corner that did
	for (const levelPlan::cornerChange& k : _plan.corners)
		for (int y = k.j; y <= k.j + 1; y++)
			for (int x = k.i; x <= k.i + 1; x++)
				ground->clearDetail(x, y);
	for (const levelPlan::cellChange& c : _plan.cells)
		ground->clearDetail(c.x, c.y);
	ground->changed();
}

void levellingSystem::tick(double _dt)
{
	if (!ground || list.empty())
		return;
	//one tile at a time, in the order they were marked
	levelJob& job = list.front();
	if (!job.started)
	{
		job.plan = plan(job.tile);
		if (!job.plan.problem.empty() || (job.plan.corners.empty() && job.plan.cells.empty()))
		{
			problem = job.plan.problem;
			list.erase(list.begin());
			return;
		}
		job.started = true;
		job.moved.assign(job.plan.moves.size(), 0.0);
	}
	//this tick's rock moved: what is cut first, into the containers, then what fills, out of them
	double budget = levellingTuning::kgPerSecond * _dt;
	job.waitingFor.clear();
	job.waitingForRoom = false;
	const std::vector<tileObject*> here = stores();
	for (size_t k = 0; k < job.plan.moves.size(); k++)
	{
		const levelPlan::move& m = job.plan.moves[k];
		const double left = m.kg - job.moved[k];
		if (left <= 1e-6)
			continue;
		const double want = std::min(left, budget);
		double got = 0.0;
		const materialInfo* material = findMaterial(m.material);
		for (tileObject* store : here)
		{
			if (got >= want - 1e-9)
				break;
			if (m.cut)
				got += material ? storage::put(*store, *material, want - got) : 0.0;
			else
				got += storage::take(*store, m.material, want - got);
		}
		job.moved[k] += got;
		budget -= got;
		if (got < want - 1e-9)
		{
			job.waitingFor = m.material;
			job.waitingForRoom = m.cut;
			break;
		}
		if (budget <= 1e-9)
			break;
	}
	if (!job.waitingFor.empty())
		return;
	for (size_t k = 0; k < job.plan.moves.size(); k++)
		if (job.moved[k] < job.plan.moves[k].kg - 1e-6)
			return;
	apply(job.plan);
	list.erase(list.begin());
}
