#include "tile.h"
#include "tileCatalogue.h"
#include "damageLook.h"
#include <algorithm>

namespace
{
	bool isPlainPipe(const tileTypeInfo& _type)
	{
		const fluidProperties& f = _type.fluid;
		return f.carriesLiquid && !f.pump && !f.tank && f.exchange == 0.0;
	}

	//cables and pipes lie on the floor, under the other fixtures on the tile
	bool isUtilityLine(const tileObject* _object)
	{
		return _object->type && (_object->type->electrical.conductor || _object->type->items.tube || isPlainPipe(*_object->type));
	}

	//what can go on a frame, out in the open: cables, pipes, item tubes and their risers, and pumps (things mounted
	//outside go there too: see canPlaceInstead). not what needs air or a deck under it
	bool goesOnFrame(const tileTypeInfo& _type)
	{
		return _type.electrical.conductor || isPlainPipe(_type) || _type.items.tube || _type.fluid.pump;
	}
}

bool tile::hasFloor() const
{
	return floorSlot != nullptr && !(floorSlot->type && (floorSlot->type->frame || floorSlot->type->solid));
}

bool tile::hasSolid() const
{
	return floorSlot != nullptr && floorSlot->type && floorSlot->type->solid;
}

bool tile::hasFrame() const
{
	return floorSlot != nullptr && floorSlot->type && floorSlot->type->frame;
}

tile::tile(sf::Vector2f _worldPosition, textureManager* _textureMaster, std::string _tileObjectCSVList)
{	//the blank background sprite (unless the tile is bare: see tile.h), then each comma separated key in
	//_tileObjectCSVList is placed in its slot in the order it was saved (background, floor, walls, fixtures), using the
	//normal rules.
	root = _worldPosition;
	if (!_tileObjectCSVList.empty())
		backgroundSlot = new tileObject(_textureMaster, "empty", _worldPosition);
	//keys are normally comma separated, but saves made before the save fix put the commas in the wrong
	//places (e.g. "emptywallUR,floor,"). so rather than splitting on commas, read the string as a run of
	//registered texture keys, always taking the longest key that matches at the current position.
	//a key can be followed by the object's own settings in braces: "generator{on=0;v=240}"
	size_t pos = 0;
	while (pos < _tileObjectCSVList.size())
	{
		if (_tileObjectCSVList[pos] == ',' || _tileObjectCSVList[pos] == ' ')
		{
			pos++;
			continue;
		}
		std::string key;
		for (int i = 1; i <= _textureMaster->getTextureMapSize(); i++)
		{
			std::string candidate = _textureMaster->getTextureKey(i);
			if (candidate.size() > key.size() && _tileObjectCSVList.compare(pos, candidate.size(), candidate) == 0)
				key = candidate;
		}
		if (key.empty())
		{
			std::cout << "[ERROR] saved tile has unknown texture data '" << _tileObjectCSVList.substr(pos) << "', rest of tile skipped\n";
			break;
		}
		pos += key.size();
		std::string settingsText;
		bool malformed = false;
		if (pos < _tileObjectCSVList.size() && _tileObjectCSVList[pos] == '{')
		{
			const size_t close = _tileObjectCSVList.find('}', pos);
			if (close == std::string::npos)
			{
				std::cout << "[ERROR] saved " << key << " has settings with no closing '}', defaults used and rest of tile skipped\n";
				malformed = true;
				pos = _tileObjectCSVList.size();
			}
			else
			{
				settingsText = _tileObjectCSVList.substr(pos + 1, close - pos - 1);
				pos = close + 1;
			}
		}
		if (key == "empty")
			continue;
		tileObject* object = new tileObject(_textureMaster, key, _worldPosition);
		if (!malformed && !settingsText.empty())
			object->applySettingsText(settingsText);
		if (!placeObject(object))
		{
			std::cout << "[ERROR] saved tile stack refused " << key << ", skipped\n";
			delete object;
		}
	}
}
tile::tile()
{

}
tile::~tile() {}

bool tile::hasAnyWall() const
{
	for (tileObject* wall : wallSlots)
	{
		if (wall)
			return true;
	}
	return false;
}

bool tile::canPlace(tileLayer _layer, int _wallEdge) const
{
	switch (_layer)
	{
	case tileLayer::floor:
		return floorSlot == nullptr;

	case tileLayer::wall:
		return _wallEdge >= 0 && _wallEdge <= 3 && wallSlots[_wallEdge] == nullptr;

	case tileLayer::fixture:
		//fixtures need something to sit on, and any number of them can share it
		return floorSlot != nullptr || hasAnyWall();

	default:
		//the background and unknown keys can't be placed by the player
		return false;
	}
}

bool tile::canPlace(const tileTypeInfo& _type, bool _underFloor) const
{
	return canPlaceInstead(_type, nullptr, _underFloor);
}

bool tile::canPlaceInstead(const tileTypeInfo& _type, const tileObject* _replacing, bool _underFloor) const
{
	//an item whose definition has gone from the content files can't be placed again, or loaded from a save (as an
	//unknown key isn't); the ones already placed stay
	if (_type.removed)
		return false;
	//a solid block (rock) fills its tile: nothing goes on it, beside it or under it
	if (hasSolid())
		return false;
	//under the floor: a run that can go there, under a floor (not a frame: that is open, the runs lie on it)
	if (_underFloor && (!subfloor::can(_type) || !hasFloor()))
		return false;
	//outside the hull: a bare tile (no floor) or a frame. inside: a floor or wall to sit on
	if (!_underFloor && (_type.outside ? (floorSlot != nullptr && !hasFrame()) || _type.layer != tileLayer::fixture : !canPlace(_type.layer, _type.wallEdge)))
		return false;
	//on a frame, only what can be out in the open
	if (!_underFloor && !_type.outside && _type.layer == tileLayer::fixture && hasFrame() && !goesOnFrame(_type))
		return false;
	//nor a floor under something mounted outside (it would be inside then). a frame is fine: it holds it up
	if (_type.layer == tileLayer::floor && !_type.frame)
	{
		for (const tileObject* fixture : fixtureSlots)
			if (fixture->type && fixture->type->outside)
				return false;
	}
	//a machine bigger than one tile has its tiles to itself: it needs them free of fixtures, and nothing joins it (what
	//runs under the floor is out of its way)
	if (_type.layer == tileLayer::fixture && !_underFloor)
	{
		for (const tileObject* fixture : fixtureSlots)
		{
			if (fixture == _replacing || !fixture->type || subfloor::under(*fixture))
				continue;
			if (footprint::isMultiTile(_type) || footprint::isMultiTile(*fixture->type))
				return false;
		}
	}
	//one cable (or cable riser), one plain pipe (or pipe riser), one item tube (or tube riser) and one air duct riser per tile
	const bool cable = _type.electrical.conductor;
	const bool pipe = isPlainPipe(_type);
	const bool duct = _type.thermal.ductConductance > 0.0;
	const bool tube = _type.items.tube;
	if (!cable && !pipe && !duct && !tube)
		return true;
	for (const tileObject* fixture : fixtureSlots)
	{
		if (!fixture->type || fixture == _replacing)
			continue;
		if (cable && fixture->type->electrical.conductor)
			return false;
		if (pipe && isPlainPipe(*fixture->type))
			return false;
		if (duct && fixture->type->thermal.ductConductance > 0.0)
			return false;
		if (tube && fixture->type->items.tube)
			return false;
	}
	return true;
}

bool tile::replaceFixture(tileObject* _old, tileObject* _replacement)
{
	const auto at = std::find(fixtureSlots.begin(), fixtureSlots.end(), _old);
	if (at == fixtureSlots.end() || _replacement->layer != tileLayer::fixture)
		return false;
	if (_replacement->type ? !canPlaceInstead(*_replacement->type, _old, subfloor::under(*_replacement)) : false)
		return false;
	*at = _replacement;
	delete _old;
	return true;
}

bool tile::placeObject(tileObject* _object)
{
	if (_object->type ? !canPlace(*_object->type, subfloor::under(*_object)) : !canPlace(_object->layer, _object->wallEdge))
		return false;

	switch (_object->layer)
	{
	case tileLayer::floor:
		floorSlot = _object;
		return true;
	case tileLayer::wall:
		wallSlots[_object->wallEdge] = _object;
		return true;
	case tileLayer::fixture:
		//fixtures draw in list order, so lines go in before the first fixture that isn't a line
		if (isUtilityLine(_object))
			fixtureSlots.insert(std::find_if(fixtureSlots.begin(), fixtureSlots.end(),
				[](const tileObject* _other) { return !isUtilityLine(_other); }), _object);
		else
			fixtureSlots.push_back(_object);
		return true;
	default:
		return false;
	}
}

void tile::removeTileObject(tileObject* _object)
{
	if (floorSlot == _object)
		floorSlot = nullptr;
	for (tileObject*& wall : wallSlots)
	{
		if (wall == _object)
			wall = nullptr;
	}
	fixtureSlots.remove(_object);
}

bool tile::removeTopObject(bool _underFloor)
{
	auto lastWhere = [&](bool _under) {
		for (auto it = fixtureSlots.rbegin(); it != fixtureSlots.rend(); ++it)
			if (subfloor::under(**it) == _under)
				return std::prev(it.base());
		return fixtureSlots.end();
	};
	//under the floor: the last run placed there
	if (_underFloor)
	{
		const auto run = lastWhere(true);
		if (run == fixtureSlots.end())
			return false;
		delete *run;
		fixtureSlots.erase(run);
		return true;
	}
	//fixtures always go first, so nothing is left floating when a wall or floor under it is removed
	const auto top = lastWhere(false);
	if (top != fixtureSlots.end())
	{
		delete *top;
		fixtureSlots.erase(top);
		return true;
	}
	for (int edge = 3; edge >= 0; edge--)
	{
		if (wallSlots[edge])
		{
			delete wallSlots[edge];
			wallSlots[edge] = nullptr;
			return true;
		}
	}
	if (floorSlot)
	{
		//taking up a floor takes up what runs under it
		for (tileObject* run : fixtureSlots)
			delete run;
		fixtureSlots.clear();
		delete floorSlot;
		floorSlot = nullptr;
		return true;
	}
	return false;
}

void tile::clearTile()
{
	floorSlot = nullptr;
	for (tileObject*& wall : wallSlots)
		wall = nullptr;
	fixtureSlots.clear();
}

std::vector<tileObject*> tile::allObjects() const
{
	std::vector<tileObject*> objects;
	if (backgroundSlot)
		objects.push_back(backgroundSlot);
	if (floorSlot)
		objects.push_back(floorSlot);
	for (tileObject* wall : wallSlots)
	{
		if (wall)
			objects.push_back(wall);
	}
	for (tileObject* fixture : fixtureSlots)
		objects.push_back(fixture);
	return objects;
}

namespace
{
	//an object drawn see-through (the subfloor view's faint deck), with its damage look
	void drawFaint(sf::RenderWindow& _window, const tileObject& _object, const sf::RenderStates& _states, sf::Uint8 _alpha)
	{
		sf::Sprite faint = _object;
		sf::Color c = faint.getColor();
		c.a = sf::Uint8(int(c.a) * _alpha / 255);
		faint.setColor(c);
		_window.draw(faint, damageLook::statesFor(_object, _states));
	}
}

void tile::drawAllObjects(sf::RenderWindow& _window, const sf::RenderStates& _states)
{	//draw every object on this tile in slot order (damaged ones with the damage look)
	if (subfloor::shown)
	{
		if (backgroundSlot)
			drawFaint(_window, *backgroundSlot, _states, 50);   //the blank grid faint, so the runs stand out
		drawBuiltObjects(_window, _states);
		return;
	}
	for (tileObject* object : allObjects())
	{
		if (!subfloor::under(*object))
			_window.draw(*object, damageLook::statesFor(*object, _states));
	}
}
void tile::drawBuiltObjects(sf::RenderWindow& _window, const sf::RenderStates& _states) const
{
	//the subfloor view: the floor faint, what runs under it as it is, walls and fixtures fainter
	if (subfloor::shown)
	{
		if (floorSlot)
			drawFaint(_window, *floorSlot, _states, 70);
		for (tileObject* fixture : fixtureSlots)
			if (subfloor::under(*fixture))
				_window.draw(*fixture, damageLook::statesFor(*fixture, _states));
		for (tileObject* wall : wallSlots)
			if (wall)
				drawFaint(_window, *wall, _states, 55);
		for (tileObject* fixture : fixtureSlots)
			if (!subfloor::under(*fixture))
				drawFaint(_window, *fixture, _states, 45);
		return;
	}
	forEachObject([&](tileObject* _object) {
		if (_object != backgroundSlot && !subfloor::under(*_object))
			_window.draw(*_object, damageLook::statesFor(*_object, _states));
	});
}

void tile::drawFrontWalls(sf::RenderWindow& _window, const sf::RenderStates& _states) const
{
	for (int edge : { 2, 3 })
	{
		const tileObject* wall = wallSlots[edge];
		if (!wall)
			continue;
		if (subfloor::shown)
			drawFaint(_window, *wall, _states, 55);
		else
			_window.draw(*wall, damageLook::statesFor(*wall, _states));
	}
}

void tile::printAllObjectsInTile()
{
	std::vector<tileObject*> objects = allObjects();
	for (tileObject* object : objects)
	{
		std::cout << " has " << objects.size() << " objects at: " << std::endl;
		std::cout << object->GetWorldPosition().x << "," << object->GetWorldPosition().y << std::endl;
	}

}

sf::Vector2f tile::getRootObjectCoords()
{
	return backgroundSlot ? backgroundSlot->getPosition() : root;
}

void tile::setTileObjectColour(sf::Color _colour)
{
	//(no list made: this runs over every tile of a deck each frame, and a site's decks are big and mostly bare)
	forEachObject([&](tileObject* _object) { _object->setColor(_colour); });
}
