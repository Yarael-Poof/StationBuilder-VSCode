#include "repair.h"
#include "station.h"
#include "progression.h"
#include "tileCatalogue.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace
{
	bool holds(isometricLevel& _level, sf::Vector2i _tile, const tileObject* _object)
	{
		if (!_level.isInLevel(_tile))
			return false;
		bool here = false;
		_level.levelTiles[size_t(_level.coords2TileIndex(_tile.x, _tile.y))].forEachObject([&](tileObject* _o) { here = here || _o == _object; });
		return here;
	}

	std::string kgText(double _kg)
	{
		char text[32];
		snprintf(text, sizeof(text), _kg < 10.0 ? "%.1f kg" : "%.0f kg", _kg);
		return text;
	}
}

repairSystem::repairSystem(station& _station)
	: stationRef(&_station)
{
}

bool repairSystem::marked(const tileObject* _object) const
{
	return std::any_of(list.begin(), list.end(), [&](const repairJob& _job) { return _job.object == _object; });
}

int repairSystem::mark(int _level, sf::Vector2i _tile)
{
	if (_level < 0 || _level >= stationRef->getLayerListSize())
		return 0;
	isometricLevel& level = *stationRef->getIsoLevel(float(_level));
	if (!level.isInLevel(_tile))
		return 0;
	std::vector<tileObject*> found;
	level.levelTiles[size_t(level.coords2TileIndex(_tile.x, _tile.y))].forEachObject([&](tileObject* _o) {
		if (!_o->type || _o->layer == tileLayer::background)
			return;
		tileObject* thing = &_o->machine();
		if (thing->damage() > 0.0 && !marked(thing) && std::find(found.begin(), found.end(), thing) == found.end())
			found.push_back(thing);
	});
	for (tileObject* thing : found)
	{
		//a big machine is kept on one of its tiles: find which
		sf::Vector2i own = _tile;
		if (!holds(level, own, thing))
			for (const sf::Vector2i& t : level.machineTiles(*thing))
				if (holds(level, t, thing))
				{
					own = t;
					break;
				}
		list.push_back({ _level, own, thing, "" });
	}
	return int(found.size());
}

int repairSystem::markArea(int _level, sf::Vector2i _a, sf::Vector2i _b)
{
	int marked = 0;
	for (int y = std::min(_a.y, _b.y); y <= std::max(_a.y, _b.y); y++)
		for (int x = std::min(_a.x, _b.x); x <= std::max(_a.x, _b.x); x++)
			marked += mark(_level, { x, y });
	return marked;
}

void repairSystem::cancel(int _level, sf::Vector2i _tile)
{
	if (_level < 0 || _level >= stationRef->getLayerListSize())
		return;
	isometricLevel& level = *stationRef->getIsoLevel(float(_level));
	list.erase(std::remove_if(list.begin(), list.end(), [&](const repairJob& _job) {
		if (_job.level != _level)
			return false;
		if (_job.tile == _tile)
			return true;
		//a big machine: any of its tiles
		const std::vector<sf::Vector2i> tiles = holds(level, _job.tile, _job.object) ? level.machineTiles(*_job.object) : std::vector<sf::Vector2i>();
		return std::find(tiles.begin(), tiles.end(), _tile) != tiles.end();
	}), list.end());
}

bool repairSystem::stillThere(const repairJob& _job) const
{
	if (_job.level < 0 || _job.level >= stationRef->getLayerListSize())
		return false;
	return holds(*stationRef->getIsoLevel(float(_job.level)), _job.tile, _job.object);
}

const std::vector<tileObject*>& repairSystem::stores()
{
	if (storesRevision == stationRef->getRevision())
		return storeList;
	storesRevision = stationRef->getRevision();
	storeList.clear();
	for (int lv = 0; lv < stationRef->getLayerListSize(); lv++)
	{
		isometricLevel& level = *stationRef->getIsoLevel(float(lv));
		for (int i : level.builtTiles())
			level.levelTiles[size_t(i)].forEachObject([&](tileObject* _o) {
				if (_o->type && !_o->isPart() && storage::isStore(*_o))
					storeList.push_back(_o);
			});
	}
	return storeList;
}

double repairSystem::inStore(const std::string& _material)
{
	double kg = 0.0;
	for (const tileObject* store : stores())
		kg += storage::amountOf(*store, _material);
	return kg;
}

void repairSystem::tick(double _dt)
{
	for (size_t i = 0; i < list.size();)
	{
		repairJob& job = list[i];
		if (!stillThere(job) || job.object->damage() <= 0.0)
		{
			list.erase(list.begin() + std::ptrdiff_t(i));
			continue;
		}
		tileObject& thing = *job.object;
		//this tick's share of a full repair, and of what a full repair takes; short of anything, it waits
		const double step = std::min(_dt / repairTuning::fullRepairSeconds, thing.damage());
		job.waitingFor.clear();
		for (const auto& [material, kg] : thing.type->repairCost)
			if (inStore(material) < kg * step - 1e-9)
			{
				job.waitingFor = material;
				break;
			}
		if (!job.waitingFor.empty())
		{
			i++;
			continue;
		}
		for (const auto& [material, kg] : thing.type->repairCost)
		{
			double need = kg * step;
			for (tileObject* store : stores())
			{
				if (need <= 1e-12)
					break;
				need -= storage::take(*store, material, need);
			}
		}
		isometricLevel& level = *stationRef->getIsoLevel(float(job.level));
		const double left = thing.damage() - step;
		level.setDamage(&thing, left <= 1e-9 ? 0.0 : left);
		if (thing.damage() <= 0.0)
		{
			list.erase(list.begin() + std::ptrdiff_t(i));
			continue;
		}
		i++;
	}
}

std::vector<std::pair<std::string, double>> repairSystem::costToRepair(const tileObject& _object)
{
	std::vector<std::pair<std::string, double>> cost;
	if (!_object.type)
		return cost;
	for (const auto& [material, kg] : _object.type->repairCost)
		cost.push_back({ material, kg * _object.damage() });
	return cost;
}

std::string repairSystem::costText(const tileObject& _object, bool _fromWhereItIs)
{
	if (!_object.type || _object.layer == tileLayer::background)
		return "";
	if (_object.type->repairCost.empty())
		return "repairs free";
	std::string text;
	for (const auto& [material, kg] : _object.type->repairCost)
	{
		const materialInfo* m = findMaterial(material);
		text += (text.empty() ? "" : ", ") + kgText(_fromWhereItIs ? kg * _object.damage() : kg) + " of " + (m ? progression::nameOf(*m) : material);
	}
	return (_fromWhereItIs ? "repair takes " : "a full repair takes ") + text;
}
