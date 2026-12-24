#include "isometricLevel.h"
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include "tileCatalogue.h"
#include "terrainView.h"
#include "lineArt.h"
#include "turning.h"
#include <imgui.h>
#include <cmath>

isometricLevel::isometricLevel()
{
	levelSizeH = 0;
	levelSizeW = 0;
	tileSize = 0;
	textureMaster = nullptr;
}
isometricLevel::isometricLevel(textureManager* _textureMaster, float _levelSizeW, float _levelSizeH, float _tileSize)
{	
	levelSizeW = _levelSizeW;
	levelSizeH = _levelSizeH;
	tileSize = _tileSize;
	textureMaster = _textureMaster;
	//std::cout << "Levelsize calc" << levelSizeH * levelSizeW << std::endl;
	//levelTiles.resize(levelSizeH * levelSizeW);
}

isometricLevel::~isometricLevel()
{
	levelTiles.clear();
}

int isometricLevel::coords2TileIndex(sf::Vector2f _tileCoords) const
{
	return (int(_tileCoords.x) - 1) + (levelSizeW * (int(_tileCoords.y) - 1));
}
int isometricLevel::coords2TileIndex(int _tileX, int _tileY) const
{
	return (_tileX - 1) + (levelSizeW * (_tileY - 1));
}
void isometricLevel::addFloor(sf::Vector2f _atWorldPosition)
{
	levelTiles.push_back(tile(_atWorldPosition,EMPTY));

}
void isometricLevel::clearAll()
{
	levelTiles.clear();
	markChanged();
}

std::uint64_t isometricLevel::newRevision()
{
	static std::uint64_t lastRevision = 0;
	return ++lastRevision;
}

std::uint64_t isometricLevel::getRevision() const
{
	return revision;
}

void isometricLevel::markChanged()
{
	revision = newRevision();
}

const std::vector<int>& isometricLevel::builtTiles() const
{
	if (builtListRevision == revision)
		return builtList;
	builtListRevision = revision;
	builtList.clear();
	const tile* tiles = levelTiles.data();
	for (int i = 0, n = int(levelTiles.size()); i < n; i++)
		if (tiles[i].hasAnything())
			builtList.push_back(i);
	return builtList;
}

bool isometricLevel::changeObjectSetting(tileObject* _object, const std::string& _key, double _value)
{
	if (!_object)
		return false;
	const double before = _object->getSetting(_key);
	if (!_object->setSetting(_key, _value) || _object->getSetting(_key) == before)
		return false;
	markChanged();
	return true;
}
bool isometricLevel::setDamage(tileObject* _object, double _damage)
{
	if (!_object)
		return false;
	auto step = [](double _d) { return _d >= 1.0 ? 11 : _d <= 0.0 ? -1 : int(_d * 10.0); };
	const int before = step(_object->damage());
	_object->setDamage(_damage);
	if (step(_object->damage()) == before)
		return false;
	markChanged();
	return true;
}
void isometricLevel::addFloor(float _worldX, float _worldY){}
void isometricLevel::addWall(sf::Vector2f _atWorldPosition, char _direction){}
void isometricLevel::addWall(float _worldX, float _worldY, char _direction){}

sf::Vector2f isometricLevel::isoToCart(sf::Vector2f _cart)
{
	sf::Vector2f iso(0.f, 0.f);
	iso.x = (2 * _cart.y + _cart.x) / 2;
	iso.y = (2 * _cart.y - _cart.x) / 2;
	return iso;
}

sf::Vector2f isometricLevel::cartToIso(sf::Vector2f _iso)
{
	sf::Vector2f cart(0.f, 0.f);
	cart.x = _iso.x - _iso.y;
	cart.y = (_iso.x + _iso.y) / 2;
	return cart;
}
void isometricLevel::fillFloors()
{
	for (int y = 0; y < levelSizeH; y++)
	{
		//std::cout<<std::endl;
		//std::cout << "At Y:" << y << std::endl;
		for(int x = 0; x <levelSizeW;x++)
		{
			//std::cout << "At X:" << tileSize/2 * x;
			
			//levelTiles.push_back(tile(sf::Vector2f(tileSize *x,tileSize*y), textureMaster, EMPTY));
			levelTiles.push_back(tile(cartToIso(sf::Vector2f(tileSize/2 * x, tileSize/2 * y)), textureMaster, "empty"));
		}

	}
	markChanged();
}

namespace
{
	//the turn ("r=N") in a settings text, 0 if it says none
	int turnsIn(const std::string& _settings)
	{
		const std::string key = std::string(footprint::rotationKey) + "=";
		size_t at = 0;
		while ((at = _settings.find(key, at)) != std::string::npos)
		{
			if (at == 0 || _settings[at - 1] == ';')
				return ((std::atoi(_settings.c_str() + at + key.size()) % 4) + 4) % 4;
			at += key.size();
		}
		return 0;
	}
}

bool isometricLevel::canAddToTile(sf::Vector2f _tileCoords, const std::string& _textureKey, const std::string& _settings)
{
	std::string aliasSettings;
	const tileTypeInfo* type = findTileType(resolveAlias(_textureKey, aliasSettings));
	if (!type)
		return false;
	if (!footprint::isMachine(*type))
	{
		const sf::Vector2i at(int(_tileCoords.x), int(_tileCoords.y));
		return isInLevel(at) && inArea(at) && levelTiles[coords2TileIndex(_tileCoords)].canPlace(*type, subfloor::inSettings(_settings)) &&
			(!type->outside || mountedOutside({ at }, type->hull));
	}
	//a machine: every tile of its footprint, turned as the settings say
	const sf::Vector2i size = footprint::turnedSize(*type, _settings.empty() ? turnsIn(aliasSettings) : turnsIn(_settings));
	const sf::Vector2i origin = footprint::originFor(sf::Vector2i(int(_tileCoords.x), int(_tileCoords.y)), size);
	std::vector<sf::Vector2i> covers;
	for (int y = 0; y < size.y; y++)
	{
		for (int x = 0; x < size.x; x++)
		{
			const sf::Vector2i at = origin + sf::Vector2i(x, y);
			if (!isInLevel(at) || !inArea(at) || !levelTiles[coords2TileIndex(at.x, at.y)].canPlace(*type))
				return false;
			covers.push_back(at);
		}
	}
	return !type->outside || mountedOutside(covers, type->hull);
}

bool isometricLevel::canReplaceOnTile(sf::Vector2f _tileCoords, const tileObject* _old, const std::string& _textureKey)
{
	const tileTypeInfo* type = findTileType(_textureKey);
	return type && type->layer == tileLayer::fixture && levelTiles[coords2TileIndex(_tileCoords)].canPlaceInstead(*type, _old);
}

bool isometricLevel::replaceObjectOnTile(sf::Vector2f _tileCoords, tileObject* _old, const std::string& _textureKey, const std::string& _settings)
{
	tile& target = levelTiles[coords2TileIndex(_tileCoords)];
	tileObject* newObject = new tileObject(textureMaster, _textureKey, target.getRootObjectCoords());
	if (!_settings.empty())
		newObject->applySettingsText(_settings);
	if (!target.replaceFixture(_old, newObject))
	{
		delete newObject;
		return false;
	}
	if (heading != 0)
		fit(*newObject, sf::Vector2i(int(_tileCoords.x), int(_tileCoords.y)));
	markChanged();
	return true;
}

bool isometricLevel::addObjectToTile(sf::Vector2f _tileCoords, std::string _textureKey, const std::string& _settings)
{
	tile& target = levelTiles[coords2TileIndex(_tileCoords)];
	sf::Vector2f currentTileScreenPosition = target.getRootObjectCoords();
	tileObject* newObject = new tileObject(textureMaster, _textureKey, currentTileScreenPosition);
	if (!_settings.empty())
		newObject->applySettingsText(_settings);
	if (newObject->type && footprint::isMachine(*newObject->type))
	{
		//a machine: over every tile of its footprint (turned), with the pointed tile at its middle
		const tileTypeInfo& type = *newObject->type;
		const sf::Vector2i size = footprint::turnedSize(type, newObject->turns());
		const sf::Vector2i origin = footprint::originFor(sf::Vector2i(int(_tileCoords.x), int(_tileCoords.y)), size);
		const sf::Vector2i front = origin + size - sf::Vector2i(1, 1);
		bool fits = true;
		std::vector<sf::Vector2i> covers;
		for (int y = 0; y < size.y && fits; y++)
		{
			for (int x = 0; x < size.x && fits; x++)
			{
				const sf::Vector2i at = origin + sf::Vector2i(x, y);
				fits = isInLevel(at) && inArea(at) && !rockIn(at) && !waterUnder(at) && levelTiles[coords2TileIndex(at.x, at.y)].canPlace(type);
				covers.push_back(at);
			}
		}
		fits = fits && (!type.outside || mountedOutside(covers, type.hull));
		newObject->origin = origin;
		newObject->cell = size - sf::Vector2i(1, 1);
		tile& frontTile = fits ? levelTiles[coords2TileIndex(front.x, front.y)] : target;
		if (!fits || !frontTile.placeObject(newObject))
		{
			delete newObject;
			return false;
		}
		for (int y = 0; y < size.y; y++)
		{
			for (int x = 0; x < size.x; x++)
			{
				if (sf::Vector2i(x, y) != newObject->cell)
					levelTiles[coords2TileIndex(origin.x + x, origin.y + y)].placeObject(tileObject::makePart(newObject, sf::Vector2i(x, y)));
			}
		}
		fit(*newObject, front);
		markChanged();
		return true;
	}
	//one tile: in the deck's area, and something outside held on by the hull
	const sf::Vector2i at(int(_tileCoords.x), int(_tileCoords.y));
	if (!inArea(at) || rockIn(at) || waterUnder(at) || (newObject->type && newObject->type->outside && !mountedOutside({ at }, newObject->type->hull)) || !target.placeObject(newObject))
	{
		delete newObject;
		return false;
	}
	if (heading != 0)
		fit(*newObject, at);
	markChanged();
	return true;
}

std::vector<sf::Vector2i> isometricLevel::machineTiles(const tileObject& _machine) const
{
	const tileObject& machine = _machine.machine();
	if (!machine.type || !footprint::isMachine(*machine.type))
		return { machine.origin };
	std::vector<sf::Vector2i> tiles;
	const sf::Vector2i size = footprint::turnedSize(*machine.type, machine.turns());
	for (int y = 0; y < size.y; y++)
		for (int x = 0; x < size.x; x++)
			tiles.push_back(machine.origin + sf::Vector2i(x, y));
	return tiles;
}

void isometricLevel::removeMachine(tileObject* _machine)
{
	tileObject* machine = &_machine->machine();
	for (const sf::Vector2i& at : machineTiles(*machine))
	{
		if (!isInLevel(at))
			continue;
		tile& t = levelTiles[coords2TileIndex(at.x, at.y)];
		for (tileObject* object : t.allObjects())
		{
			if (object->owner == machine)
			{
				t.removeTileObject(object);
				delete object;
			}
			else if (object == machine)
				t.removeTileObject(object);
		}
	}
	delete machine;
	markChanged();
}

void isometricLevel::attachMachines()
{
	const int width = int(levelSizeW);
	for (int i = 0; width > 0 && i < int(levelTiles.size()); i++)
	{
		const sf::Vector2i front(i % width + 1, i / width + 1);
		for (tileObject* object : levelTiles[i].allObjects())
		{
			if (object->isPart() || !object->type || !footprint::isMachine(*object->type))
				continue;
			const sf::Vector2i size = footprint::turnedSize(*object->type, object->turns());
			object->origin = front - size + sf::Vector2i(1, 1);
			object->cell = size - sf::Vector2i(1, 1);
			//its other tiles: each has to be in the level and free for it
			bool fits = true;
			for (int y = 0; y < size.y && fits; y++)
			{
				for (int x = 0; x < size.x && fits; x++)
				{
					const sf::Vector2i at = object->origin + sf::Vector2i(x, y);
					fits = at == front || (isInLevel(at) && levelTiles[coords2TileIndex(at.x, at.y)].canPlace(*object->type));
				}
			}
			if (!fits)
			{
				std::cout << "[WARN] " << object->tileTextureKey << " at " << front.x << "," << front.y << ": its footprint no longer fits, removed\n";
				levelTiles[i].removeTileObject(object);
				delete object;
				continue;
			}
			for (int y = 0; y < size.y; y++)
			{
				for (int x = 0; x < size.x; x++)
				{
					const sf::Vector2i at = object->origin + sf::Vector2i(x, y);
					if (at != front)
						levelTiles[coords2TileIndex(at.x, at.y)].placeObject(tileObject::makePart(object, sf::Vector2i(x, y)));
				}
			}
			fit(*object, front);
		}
	}
}

void isometricLevel::refreshSprites()
{
	const int width = int(levelSizeW);
	for (int i = 0; width > 0 && i < int(levelTiles.size()); i++)
		levelTiles[size_t(i)].forEachObject([&](tileObject* _object) { fit(*_object, sf::Vector2i(i % width + 1, i / width + 1)); });
}

bool isometricLevel::removeTopObjectFromTile(sf::Vector2f _tileCoords, bool _underFloor)
{
	//a machine on top: the whole of it goes, from every tile it covers
	tile& target = levelTiles[coords2TileIndex(_tileCoords)];
	const std::vector<tileObject*> objects = target.allObjects();
	if (!_underFloor && !objects.empty() && objects.back()->layer == tileLayer::fixture && objects.back()->type && footprint::isMultiTile(*objects.back()->type))
	{
		removeMachine(objects.back());
		return true;
	}
	if (!target.removeTopObject(_underFloor))
		return false;
	markChanged();
	return true;
}

sf::Vector2f isometricLevel::tileWorldPosition(sf::Vector2f _tileCoords)
{
	return levelTiles[coords2TileIndex(_tileCoords)].getRootObjectCoords();
}

namespace
{
	//a tile's diamond is tileSize wide and half that tall, so neighbouring tiles are half a width across
	//and a quarter of a width down from each other (tile x + 1 is down-right, tile y + 1 is down-left)
	float halfDiamondWidth(float _tileSize) { return (_tileSize > 0.f ? _tileSize : 64.f) / 2.f; }
	float halfDiamondHeight(float _tileSize) { return (_tileSize > 0.f ? _tileSize : 64.f) / 4.f; }
}

sf::Vector2f isometricLevel::tileCentreWorld(sf::Vector2f _tileCoords) const
{
	//the same layout every level is built with: tile x,y (0-based) has its sprite at cartToIso(32x, 32y)
	const float hw = halfDiamondWidth(tileSize), hh = halfDiamondHeight(tileSize);
	const float x = _tileCoords.x - 1.f, y = _tileCoords.y - 1.f;
	const sf::Vector2f at = heading == 0 ? sf::Vector2f(x, y) : turning::turned(sf::Vector2f(x, y), heading);
	return sf::Vector2f(hw * (at.x - at.y) + diamondCentreX, hh * (at.x + at.y) + diamondCentreY);
}

sf::Vector2f isometricLevel::gridAtWorld(sf::Vector2f _world) const
{
	//undo tileCentreWorld: relative to tile 1,1's centre, d = (hw (x - y), hh (x + y)), so
	//x = (d.x/hw + d.y/hh) / 2 and y = (d.y/hh - d.x/hw) / 2 (tile 1,1 at 1,1 here)
	const float hw = halfDiamondWidth(tileSize), hh = halfDiamondHeight(tileSize);
	const sf::Vector2f d = _world - sf::Vector2f(diamondCentreX, diamondCentreY);
	const float x = (d.x / hw + d.y / hh) / 2.f;
	const float y = (d.y / hh - d.x / hw) / 2.f;
	const sf::Vector2f at = heading == 0 ? sf::Vector2f(x, y) : turning::unturned(sf::Vector2f(x, y), heading);
	return sf::Vector2f(at.x + 1.f, at.y + 1.f);
}

bool isometricLevel::isBig(const tileObject& _object)
{
	return _object.type && footprint::isMultiTile(*_object.type);
}

sf::Vector2i isometricLevel::lastTileOf(const tileObject& _machine) const
{
	const sf::Vector2i size = footprint::turnedSize(*_machine.type, _machine.turns());
	return turning::lastOf(_machine.origin, _machine.origin + size - sf::Vector2i(1, 1), heading);
}

void isometricLevel::fit(tileObject& _object, sf::Vector2i _tile) const
{
	_object.heading = heading;
	_object.cut = cut;
	if (_object.isPart())
		return;
	if (heading == 0)
	{
		_object.fitSprite(textureMaster, levelTiles[size_t(coords2TileIndex(_tile.x, _tile.y))].getRootObjectCoords());
		return;
	}
	sf::Vector2f middle(_tile);
	if (isBig(_object))
	{
		const sf::Vector2i size = footprint::turnedSize(*_object.type, _object.turns());
		middle = sf::Vector2f(_object.origin) + sf::Vector2f(size - sf::Vector2i(1, 1)) * 0.5f;
	}
	_object.fitTurned(textureMaster, tileCentreWorld(middle));
}

void isometricLevel::cutLow(bool _cut)
{
	if (_cut == cut)
		return;
	cut = _cut;
	const int width = int(levelSizeW);
	for (const int i : builtTiles())
		levelTiles[size_t(i)].forEachObject([&](tileObject* _object) {
			if (_object->type && !_object->type->cutArt.empty())
				fit(*_object, sf::Vector2i(i % width + 1, i / width + 1));
		});
}

bool isometricLevel::turnTo(int _heading)
{
	if (turning::wrap(_heading) == heading)
		return false;
	heading = turning::wrap(_heading);
	const int width = int(levelSizeW);
	for (int i = 0; width > 0 && i < int(levelTiles.size()); i++)
	{
		const sf::Vector2i at(i % width + 1, i / width + 1);
		const sf::Vector2f c = tileCentreWorld(sf::Vector2f(at));
		levelTiles[size_t(i)].setRoot(sf::Vector2f(std::floor(c.x + 0.5f) - 32.f, std::floor(c.y) - 46.f));
		levelTiles[size_t(i)].forEachObject([&](tileObject* _object) { fit(*_object, at); });
	}
	return true;
}

void isometricLevel::outline(sf::Vector2i _first, sf::Vector2i _last, sf::Vector2f _corners[4]) const
{
	const float l = float(_first.x) - 0.5f, t = float(_first.y) - 0.5f, r = float(_last.x) + 0.5f, b = float(_last.y) + 0.5f;
	const sf::Vector2f round[4] = { { l, t }, { r, t }, { r, b }, { l, b } };
	const int from = 4 - (heading + 1) / 2;
	for (int i = 0; i < 4; i++)
		_corners[i] = tileCentreWorld(round[(i + from) % 4]);
}

void isometricLevel::sideEnds(sf::Vector2i _tile, int _side, sf::Vector2f& _a, sf::Vector2f& _b) const
{
	//(the corners between tiles sit half a tile from their centres)
	static const float ends[4][4] = { { -0.5f, -0.5f, -0.5f, 0.5f }, { -0.5f, -0.5f, 0.5f, -0.5f }, { -0.5f, 0.5f, 0.5f, 0.5f }, { 0.5f, -0.5f, 0.5f, 0.5f } };
	const float* e = ends[_side & 3];
	_a = tileCentreWorld(sf::Vector2f(_tile) + sf::Vector2f(e[0], e[1]));
	_b = tileCentreWorld(sf::Vector2f(_tile) + sf::Vector2f(e[2], e[3]));
}

tileObject isometricLevel::ghostOf(const std::string& _key, const std::string& _settings, sf::Vector2i _origin) const
{
	tileObject ghost(textureMaster, _key);
	if (!_settings.empty())
		ghost.applySettingsText(_settings);
	ghost.origin = _origin;
	ghost.heading = heading;
	ghost.cut = cut;
	const sf::Vector2i size = ghost.type ? footprint::turnedSize(*ghost.type, ghost.turns()) : sf::Vector2i(1, 1);
	const sf::Vector2i front = _origin + size - sf::Vector2i(1, 1);
	if (heading == 0)
		ghost.fitSprite(textureMaster, tileCentreWorld(sf::Vector2f(front)) - sf::Vector2f(diamondCentreX, diamondCentreY));
	else
		ghost.fitTurned(textureMaster, tileCentreWorld(sf::Vector2f(_origin + front) * 0.5f));
	const std::string picture = lineArt::pictureOf(ghost, *textureMaster);
	if (!picture.empty())
		ghost.setTexture(*textureMaster->getTexture(picture));
	return ghost;
}

void isometricLevel::drawTile(sf::RenderWindow& _window, sf::Vector2i _tile, const sf::RenderStates& _states, bool _builtOnly) const
{
	static std::vector<tileObject*> objects;   //(kept: this runs for every tile, every frame)
	objects.clear();
	eachOnTile(_tile, [&](tileObject* _object) { objects.push_back(_object); });
	tile::drawObjects(_window, objects, _states, !_builtOnly);
}

sf::Vector2i isometricLevel::tileAtWorld(sf::Vector2f _world) const
{
	//a point inside a diamond is within half a tile of its centre in both x and y, so rounding to the nearest whole
	//tile picks exactly that diamond
	const sf::Vector2f g = gridAtWorld(_world);
	return sf::Vector2i(int(std::floor(g.x + 0.5f)), int(std::floor(g.y + 0.5f)));
}

bool isometricLevel::isInLevel(sf::Vector2i _tileCoords) const
{
	return _tileCoords.x >= 1 && _tileCoords.y >= 1 && _tileCoords.x <= int(levelSizeW) && _tileCoords.y <= int(levelSizeH);
}

bool isometricLevel::inArea(sf::Vector2i _tile) const
{
	if (!isInLevel(_tile))
		return false;
	const size_t index = size_t(_tile.x - 1) + size_t(levelSizeW) * size_t(_tile.y - 1);
	return area.empty() || (index < area.size() && area[index] != 0);
}

void isometricLevel::setArea(sf::Vector2i _tile, bool _buildable)
{
	if (!isInLevel(_tile))
		return;
	const size_t count = size_t(levelSizeW) * size_t(levelSizeH);
	if (area.size() != count)
		area.assign(count, 1);
	area[size_t(_tile.x - 1) + size_t(levelSizeW) * size_t(_tile.y - 1)] = _buildable ? 1 : 0;
}

int isometricLevel::areaCount() const
{
	if (area.empty())
		return int(levelSizeW) * int(levelSizeH);
	return int(std::count(area.begin(), area.end(), char(1)));
}

std::string isometricLevel::areaText() const
{
	std::string text;
	for (int y = 1; y <= int(levelSizeH); y++)
	{
		for (int x = 1; x <= int(levelSizeW); x++)
			text += inArea(sf::Vector2i(x, y)) ? '#' : '.';
		text += '\n';
	}
	return text;
}

bool isometricLevel::applyAreaText(const std::string& _text)
{
	std::vector<char> read;
	int rowLength = -1, rows = 0, length = 0;
	for (char c : _text)
	{
		if (c == '\r')
			continue;
		if (c == '\n')
		{
			if (length == 0)
				continue;
			if (rowLength >= 0 && length != rowLength)
				return false;
			rowLength = length;
			length = 0;
			rows++;
			continue;
		}
		if (c != '#' && c != '.')
			return false;
		read.push_back(c == '#' ? 1 : 0);
		length++;
	}
	if (length > 0)
	{
		if (rowLength >= 0 && length != rowLength)
			return false;
		rowLength = length;
		rows++;
	}
	if (rowLength != int(levelSizeW) || rows != int(levelSizeH))
		return false;
	area = std::count(read.begin(), read.end(), char(0)) == 0 ? std::vector<char>() : read;
	return true;
}

bool isometricLevel::waterUnder(sf::Vector2i _tile) const
{
	return ground && ground->underWater(_tile.x, _tile.y);
}

bool isometricLevel::rockIn(sf::Vector2i _tile) const
{
	return ground && ground->solidWithin(_tile.x, _tile.y, groundDeck * terrainTuning::stepsPerDeck, (groundDeck + 1) * terrainTuning::stepsPerDeck);
}

bool isometricLevel::hasFloor(sf::Vector2i _tile) const
{
	return isInLevel(_tile) && levelTiles[size_t(_tile.x - 1) + size_t(levelSizeW) * size_t(_tile.y - 1)].hasFloor();
}

bool isometricLevel::mountedOutside(const std::vector<sf::Vector2i>& _tiles, bool _corners) const
{
	for (const sf::Vector2i& at : _tiles)
	{
		if (below && below->hasFloor(at))
			return true;   //on the roof of the deck below
		if (isInLevel(at) && levelTiles[size_t(at.x - 1) + size_t(levelSizeW) * size_t(at.y - 1)].hasFrame())
			return true;   //on a frame
		for (int side = 0; side < 4; side++)
		{
			const sf::Vector2i next = at + footprint::step(side);
			if (std::find(_tiles.begin(), _tiles.end(), next) == _tiles.end() && hasFloor(next))
				return true;   //beside the hull
		}
		for (int k = 0; _corners && k < 4; k++)
			if (hasFloor(at + sf::Vector2i(k & 1 ? 1 : -1, k & 2 ? 1 : -1)))
				return true;
	}
	return false;
}

bool isometricLevel::addEdgeWall(char _direction) { return false; }//only for square levels return 0 if called on nonsquare level
void isometricLevel::draw(sf::RenderWindow& _window, const deckFigure* _figure)
{
	if (levelTiles.empty())
	{
		std::cout << "[ERROR] level has 0 tiles";
		exit(EXIT_FAILURE);
	}
	//std::cout << "levelTiles.size()" << levelTiles.size();
	const turning::order order{ heading, 1, 1, int(levelSizeW), int(levelSizeH) };
	for (int n = 0; n < order.rows() * order.columns(); n++)
	{
		const sf::Vector2i at = order.at(n / order.columns(), n % order.columns());
		const int i = coords2TileIndex(at.x, at.y);
		//tiles outside the deck's area are space: nothing to draw
		if (!area.empty() && (size_t(i) >= area.size() || !area[i]))
			continue;
		drawTile(_window, at, sf::RenderStates::Default, false);
		//the player, after the last tile it is over, and the front walls of the tiles it is over again, in front of it
		if (_figure && _figure->drawable && isInLevel(_figure->after) && i == coords2TileIndex(_figure->after.x, _figure->after.y))
		{
			_window.draw(*_figure->drawable);
			for (const sf::Vector2i& t : _figure->over)
				if (isInLevel(t) && inArea(t))
					levelTiles[size_t(coords2TileIndex(t.x, t.y))].drawFrontWalls(_window, sf::RenderStates::Default, heading);
		}
	}
}

void tilesSeen(const isometricLevel& _level, const sf::Transform& _moved, sf::Vector2i _offset, sf::FloatRect _rect, float _margin, int& _left,
	int& _top, int& _right, int& _bottom)
{
	//a point on the deck's own picture -> its tile, fractional: undoing tileCentreWorld's two steps along x and y
	const sf::Transform back = _moved.getInverse();
	const sf::Vector2f c0 = _level.tileCentreWorld(sf::Vector2f(1.f, 1.f));
	const sf::Vector2f ex = _level.tileCentreWorld(sf::Vector2f(2.f, 1.f)) - c0, ey = _level.tileCentreWorld(sf::Vector2f(1.f, 2.f)) - c0;
	const float det = ex.x * ey.y - ex.y * ey.x;
	float u0 = 1e9f, v0 = 1e9f, u1 = -1e9f, v1 = -1e9f;
	const float l = _rect.left - _margin, t = _rect.top - _margin, r = _rect.left + _rect.width + _margin, b = _rect.top + _rect.height + _margin;
	for (const sf::Vector2f corner : { sf::Vector2f(l, t), sf::Vector2f(r, t), sf::Vector2f(l, b), sf::Vector2f(r, b) })
	{
		const sf::Vector2f d = back.transformPoint(corner) - c0;
		const float u = (d.x * ey.y - d.y * ey.x) / det, v = (ex.x * d.y - ex.y * d.x) / det;
		u0 = std::min(u0, u);
		u1 = std::max(u1, u);
		v0 = std::min(v0, v);
		v1 = std::max(v1, v);
	}
	_left = 1 + int(std::floor(u0)) - 1 + _offset.x;
	_right = 1 + int(std::ceil(u1)) + 1 + _offset.x;
	_top = 1 + int(std::floor(v0)) - 1 + _offset.y;
	_bottom = 1 + int(std::ceil(v1)) + 1 + _offset.y;
}

float paintParts::line::at(float _x, bool _nearEdge) const
{
	//its near edge, or halfway between that and the far one; past its ends, as at them
	const float x = std::clamp(_x, left + 0.5f, std::max(right - 0.5f, left + 0.5f));
	float top = 1e9f, bottom = -1e9f;
	for (int i = 0; i < 4; i++)
	{
		const sf::Vector2f a = corners[i], b = corners[(i + 1) % 4];
		if (std::abs(b.x - a.x) < 1e-3f || x < std::min(a.x, b.x) || x > std::max(a.x, b.x))
			continue;
		const float y = a.y + (b.y - a.y) * (x - a.x) / (b.x - a.x);
		top = std::min(top, y);
		bottom = std::max(bottom, y);
	}
	return bottom < top ? middle : _nearEdge ? bottom : (top + bottom) * 0.5f;
}

paintParts::paintParts(const std::vector<item>& _decks)
{
	std::vector<int> grids;
	for (const item& d : _decks)
		if (std::find(grids.begin(), grids.end(), d.grid) == grids.end())
			grids.push_back(d.grid);
	auto decksOf = [&](int _grid) {
		std::vector<size_t> list;
		for (size_t k = 0; k < _decks.size(); k++)
			if (_decks[k].grid == _grid)
				list.push_back(k);
		return list;
	};
	if (grids.size() < 2)
	{
		if (!grids.empty())
			parts.push_back({ decksOf(grids.front()), -1 });
		return;
	}
	//a place on a deck's grid, on the screen, at the shown deck's floor
	auto onScreen = [](const item& _d, sf::Vector2f _at) {
		return _d.moved->transformPoint(_d.level->tileCentreWorld(_at - sf::Vector2f(_d.offset))) + sf::Vector2f(0.f, _d.lift);
	};
	std::vector<size_t> square;
	std::vector<std::pair<line, std::vector<size_t>>> turned;
	for (const int grid : grids)
	{
		const std::vector<size_t> decks = decksOf(grid);
		const item& any = _decks[decks.front()];
		if (any.level->getHeading() == 0)
		{
			square = decks;
			corner = onScreen(any, sf::Vector2f(0.f, 0.f));
			continue;
		}
		//the box round what is built of it
		sf::Vector2i first(1 << 20, 1 << 20), last(-(1 << 20), -(1 << 20));
		for (const size_t k : decks)
		{
			const int wide = int(_decks[k].level->getSizeW());
			for (const int i : _decks[k].level->builtTiles())
			{
				const sf::Vector2i t = sf::Vector2i(i % wide + 1, i / wide + 1) + _decks[k].offset;
				first = sf::Vector2i(std::min(first.x, t.x), std::min(first.y, t.y));
				last = sf::Vector2i(std::max(last.x, t.x), std::max(last.y, t.y));
			}
		}
		if (last.x < first.x)
			first = last = any.offset + sf::Vector2i(1, 1);
		const float l = float(first.x) - 0.5f, t = float(first.y) - 0.5f, r = float(last.x) + 0.5f, b = float(last.y) + 0.5f;
		const sf::Vector2f round[4] = { { l, t }, { r, t }, { r, b }, { l, b } };
		line ship;
		for (int i = 0; i < 4; i++)
		{
			ship.corners[i] = onScreen(any, round[i]);
			ship.left = i == 0 ? ship.corners[i].x : std::min(ship.left, ship.corners[i].x);
			ship.right = i == 0 ? ship.corners[i].x : std::max(ship.right, ship.corners[i].x);
			ship.middle += ship.corners[i].y * 0.25f;
		}
		turned.push_back({ ship, decks });
	}
	std::stable_sort(turned.begin(), turned.end(), [](const auto& _a, const auto& _b) { return _a.first.middle < _b.first.middle; });
	for (const auto& [ship, decks] : turned)
	{
		if (!square.empty())
			parts.push_back({ square, int(ships.size()) });
		parts.push_back({ decks, -1 });
		ships.push_back(ship);
	}
	if (!square.empty())
		parts.push_back({ square, int(ships.size()) });
}

int paintParts::sliceOf(int _x, int _y, bool _ground) const
{
	return sliceAt(corner + sf::Vector2f(float(_x - _y) * 32.f, float(_x + _y) * 16.f), _ground);
}

int paintParts::sliceAt(sf::Vector2f _at, bool _ground) const
{
	//(a tile of the ground is clear of a ship when all of its diamond is past the near edge)
	for (int i = int(ships.size()); i > 0; i--)
		if (_at.y - (_ground ? 15.f : 0.f) > ships[size_t(i - 1)].at(_at.x, _ground))
			return i;
	return 0;
}

void paintParts::rowOf(int _slice, int _y, int _left, int _right, int& _from, int& _to, bool _ground) const
{
	//the first tile of the row in that slice or a later one
	auto firstFrom = [&](int _s) {
		int low = _left, high = _right + 1;
		while (low < high)
		{
			const int middle = low + (high - low) / 2;
			if (sliceOf(middle, _y, _ground) >= _s)
				high = middle;
			else
				low = middle + 1;
		}
		return low;
	};
	_from = _slice < 0 ? _left : firstFrom(_slice);
	_to = _slice < 0 ? _right : firstFrom(_slice + 1) - 1;
}

static void drawOnePart(sf::RenderWindow& _window, const std::vector<gridDeck>& _decks, const paintParts& _parts, int _slice)
{
	int left = 0, top = 0, right = -1, bottom = -1;
	for (size_t k = 0; k < _decks.size(); k++)
	{
		const gridDeck& d = _decks[k];
		const int l = 1 + d.offset.x, t = 1 + d.offset.y, r = int(d.level->getSizeW()) + d.offset.x, b = int(d.level->getSizeH()) + d.offset.y;
		left = k == 0 ? l : std::min(left, l);
		top = k == 0 ? t : std::min(top, t);
		right = k == 0 ? r : std::max(right, r);
		bottom = k == 0 ? b : std::max(bottom, b);
	}
	//only what can be on screen (a big site's grid is mostly off it)
	{
		const sf::View& view = _window.getView();
		const sf::FloatRect screen(view.getCenter() - view.getSize() * 0.5f, view.getSize());
		int sl = 0, st = 0, sr = -1, sb = -1;
		for (size_t k = 0; k < _decks.size(); k++)
		{
			int l, t, r, b;
			tilesSeen(*_decks[k].level, _decks[k].moved, _decks[k].offset, screen, drawMargin + (_decks[k].ground ? _decks[k].ground->reachPx() : 0.f), l, t, r, b);
			sl = k == 0 ? l : std::min(sl, l);
			st = k == 0 ? t : std::min(st, t);
			sr = k == 0 ? r : std::max(sr, r);
			sb = k == 0 ? b : std::max(sb, b);
		}
		left = std::max(left, sl);
		top = std::max(top, st);
		right = std::min(right, sr);
		bottom = std::min(bottom, sb);
	}
	//each deck's terrain drawn so far along the row (its own x)
	std::vector<int> groundDone(_decks.size(), 0);
	//(decks drawn together are all turned the same way; one with terrain never is, so there a row is one of the grid's)
	const turning::order order{ _decks.front().level->getHeading(), left, top, right, bottom };
	for (int row = 0; left <= right && row < order.rows(); row++)
	{
		const int gy = top + row;
		int first = left, last = right;
		_parts.rowOf(_slice, gy, left, right, first, last);
		int groundFirst = left, groundLast = right;
		_parts.rowOf(_slice, gy, left, right, groundFirst, groundLast, true);
		for (size_t k = 0; k < _decks.size(); k++)
			groundDone[k] = groundFirst - 1 - _decks[k].offset.x;
		//every deck's terrain in this row up to the grid's column _gx (each tile's before anything on that tile)
		auto groundUpTo = [&](int _gx) {
			for (size_t k = 0; k < _decks.size(); k++)
			{
				const gridDeck& d = _decks[k];
				if (!d.ground)
					continue;
				const int y = gy - d.offset.y, x1 = std::min(std::min(_gx, groundLast) - d.offset.x, d.ground->width());
				if (y < 1 || y > d.ground->depth() || x1 <= groundDone[k])
					continue;
				d.ground->draw(_window, sf::RenderStates(d.moved), terrainMesh::set::colours, y, groundDone[k] + 1, x1);
				groundDone[k] = x1;
			}
		};
		for (int column = 0; column < order.columns(); column++)
			for (const gridDeck& d : _decks)
			{
				isometricLevel& level = *d.level;
				const sf::Vector2i onGrid = order.at(row, column), at = onGrid - d.offset;
				const int gx = onGrid.x;
				if (!level.isInLevel(at) || !level.inArea(at))
					continue;
				const bool shows = _slice < 0 || (gx >= first && gx <= last);
				tile& t = level.levelTiles[size_t(level.coords2TileIndex(at.x, at.y))];
				const sf::RenderStates states(d.moved);
				if (d.builtOnly || !shows)
				{
					if (shows && t.hasAnything())
					{
						groundUpTo(gx);
						level.drawTile(_window, at, states, true);
					}
				}
				else
				{
					groundUpTo(gx);
					level.drawTile(_window, at, states, false);
				}
				//the player, after the last tile it is over, and the front walls of the tiles it is over again, in front of it
				const deckFigure* f = d.figure;
				if (f && f->drawable && f->after == at && (_slice < 0 || (f->footKnown ?
					_parts.sliceAt(d.moved.transformPoint(f->foot) + sf::Vector2f(0.f, d.lift)) == _slice : shows)))
				{
					groundUpTo(gx);
					_window.draw(*f->drawable, states);
					for (const sf::Vector2i& o : f->over)
						if (level.isInLevel(o) && level.inArea(o))
							level.levelTiles[size_t(level.coords2TileIndex(o.x, o.y))].drawFrontWalls(_window, states, level.getHeading());
				}
			}
		groundUpTo(right);
	}
}

void drawDecksTogether(sf::RenderWindow& _window, const std::vector<gridDeck>& _decks)
{
	std::vector<paintParts::item> items;
	for (const gridDeck& d : _decks)
		items.push_back({ d.level, d.offset, &d.moved, d.grid, d.lift });
	const paintParts order(items);
	for (const paintParts::part& p : order.list())
	{
		std::vector<gridDeck> own;
		for (const size_t k : p.decks)
			own.push_back(_decks[k]);
		drawOnePart(_window, own, order, p.slice);
	}
}
void isometricLevel::drawBuilt(sf::RenderWindow& _window, const sf::RenderStates& _states)
{
	for (int i = 0; i < int(levelTiles.size()); i++)
	{
		if (!area.empty() && (size_t(i) >= area.size() || !area[i]))
			continue;
		if (levelTiles[i].hasAnything())
			drawTile(_window, sf::Vector2i(i % int(levelSizeW) + 1, i / int(levelSizeW) + 1), _states, true);
	}
}

void isometricLevel::printTileInfos()
{
	std::cout << "\nThis level has: " << levelTiles.size()<<" "<< std::endl;
	for (int i = 0; i < levelTiles.size(); i++)
	{	
		std::cout << "tile #:" << i;
		levelTiles[i].printAllObjectsInTile();
	}
}
void isometricLevel::printTileInfo(sf::Vector2f _tileCoords)
{
	
	std::cout << "Tile #:" << coords2TileIndex(_tileCoords) << std::endl;
		levelTiles[coords2TileIndex(_tileCoords)].printAllObjectsInTile();
}

void isometricLevel::drawTilePositionDebug(const sf::RenderWindow& _window)
{
	//draws each tile's index and world position as text over the level, using ImGui's
	//background draw list so it sits under the toolbar but over the SFML scene
	ImDrawList* drawList = ImGui::GetBackgroundDrawList();
	const float lineHeight = ImGui::GetTextLineHeight();
	for (int i = 0; i < levelTiles.size(); i++)
	{
		sf::Vector2f tilePosition = levelTiles[i].getRootObjectCoords();
		sf::Vector2i screenPos = _window.mapCoordsToPixel(tilePosition);
		std::string tileNumberString = std::to_string(i);
		std::string tileCoordsString = std::to_string((int)tilePosition.x) + "," + std::to_string((int)tilePosition.y);
		ImVec2 pos((float)screenPos.x, (float)screenPos.y);
		drawList->AddText(pos, IM_COL32(255, 255, 255, 255), tileNumberString.c_str());
		drawList->AddText(ImVec2(pos.x, pos.y + lineHeight), IM_COL32(255, 255, 0, 255), tileCoordsString.c_str());
	}
}


void isometricLevel::setTextureManager(textureManager* _textureMaster)
{
	textureMaster = _textureMaster;
}

float isometricLevel::getSizeW() const
{
	return levelSizeW;
}
float isometricLevel::getSizeH() const
{
	return levelSizeH;
}
float isometricLevel::getTileSize() const
{
	return tileSize;
}


void isometricLevel::setSizeW(float _sizeW)
{
	levelSizeW = _sizeW;
}
void isometricLevel::setSizeH(float _sizeH)
{
	levelSizeH = _sizeH;
}
void isometricLevel::setTileSize(float _tileSize) {

	tileSize = _tileSize;
}

void isometricLevel::setLevelOpacity(int _alphaAmount)
{
	for (int i = 0; i < levelTiles.size(); i++)
	{
		for (tileObject* object : levelTiles[i].allObjects())
		{
			object->setColor(sf::Color(255, 255, 255, _alphaAmount));
		}
	}
}

void isometricLevel::setZOffset(float _zOffset)
{
	for (int i = 0; i < levelTiles.size(); i++)
	{
		for (tileObject* object : levelTiles[i].allObjects())
		{
			object->SetWorldZ(_zOffset);
		}
	}
}

void isometricLevel::setTileColour(sf::Vector2f _tileCoords, sf::Color _colour)
{
	int currentTile = int(_tileCoords.x - 1) + (levelSizeW*(int(_tileCoords.y - 1)));
	levelTiles[currentTile].setTileObjectColour(_colour);
		
}

void isometricLevel::clearTileColour()
{
	for (int i = 0; i < levelTiles.size(); i++)
	{
		levelTiles[i].setTileObjectColour(sf::Color::White);
	}
	return;
}