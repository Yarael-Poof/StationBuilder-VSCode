#include "tileObject.h"
#include "tileCatalogue.h"
#include "turning.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <locale>
#include <sstream>

tileObject::tileObject()
{

}
tileObject::tileObject(textureManager* _textureMaster, std::string _key, const sf::Vector2f& _screenPosition,
	 const sf::Vector2f& _scale, float _rotation, const sf::Color& _colour)
{
	//an old key from an older save loads as the item it became ("pumpLR" -> a pump turned twice)
	std::string aliasSettings;
	const std::string key = resolveAlias(_key, aliasSettings);
	worldPosition = _screenPosition;
	setPosition(_screenPosition);//this will needed to be converted to screen coords
	tileTextureKey = key;
	setTypeFromKey(key);
	if (!aliasSettings.empty())
		applySettingsText(aliasSettings);
	//its picture: for its turn, else its own, else whatever was registered under the key it was asked for (none: it draws
	//nothing, rather than stopping the game)
	for (const std::string& art : { artKey(), key, _key })
	{
		if (_textureMaster->hasTexture(art))
		{
			setTexture(*(_textureMaster->getTexture(art)));
			break;
		}
	}
	//(art taller than a tile's 64 px, such as a roof edge's, stands on the same place)
	if (type && getTexture() && !footprint::isMachine(*type))
		setPosition(_screenPosition + sf::Vector2f(0.f, 64.f - float(getTexture()->getSize().y)));
	setColor(_colour);
	setRotation(_rotation);
	setScale(_scale);
}

int tileObject::turns() const
{
	const tileObject& m = machine();
	if (!m.type || !footprint::isMachine(*m.type))
		return 0;
	return ((int(m.getSetting(footprint::rotationKey)) % 4) + 4) % 4;
}

void tileObject::setDamage(double _damage)
{
	(owner ? owner->wear : wear) = std::clamp(_damage, 0.0, 1.0);
}

tileObject* tileObject::makePart(tileObject* _machine, sf::Vector2i _cell)
{
	tileObject* part = new tileObject();
	part->owner = _machine;
	part->type = _machine->type;
	part->layer = _machine->layer;
	part->tileTextureKey = _machine->tileTextureKey;
	part->cell = _cell;
	part->origin = _machine->origin;
	return part;
}

std::string tileObject::artKey() const
{
	if (cut && type && type->cutArt.size() == size_t(turning::count))
		return footprint::cutKey(*type, turning::picture(turns(), heading));
	return type ? footprint::pictureKey(*type, turning::picture(turns(), heading)) : tileTextureKey;
}

void tileObject::fitSprite(textureManager* _textures, sf::Vector2f _frontRoot)
{
	if (isPart() || !type)
		return;
	const std::string art = _textures->hasTexture(artKey()) ? artKey() : tileTextureKey;
	if (!_textures->hasTexture(art))
		return;
	const sf::Texture* texture = _textures->getTexture(art);
	setTexture(*texture, true);
	//the art's lower corner (the footprint's, at 32 x its turned width from the art's left, at its bottom) sits on the
	//front tile's lower corner: (32, 62.5) in a tile's 64 x 64 sprite
	const sf::Vector2i size = footprint::turnedSize(*type, turns());
	const sf::Vector2u pixels = texture->getSize();
	setPosition(_frontRoot + sf::Vector2f(32.f - 32.f * float(size.x), 64.f - float(pixels.y)));
	//no art of its own for a quarter turn of a non-square footprint: its art mirrored left to right fits it
	const bool mirrored = (turns() & 1) && type->footprint.x != type->footprint.y && art == tileTextureKey && type->diagonalArt.empty();
	setOrigin(mirrored ? float(pixels.x) : 0.f, 0.f);
	setScale(mirrored ? -1.f : 1.f, 1.f);
}

void tileObject::fitTurned(textureManager* _textures, sf::Vector2f _middle)
{
	if (isPart() || !type)
		return;
	const std::string art = _textures->hasTexture(artKey()) ? artKey() : tileTextureKey;
	if (!_textures->hasTexture(art))
		return;
	const sf::Texture* texture = _textures->getTexture(art);
	setTexture(*texture, true);
	//the middle of its tiles is on the art's middle column, and so far above its bottom: half the diamond's height, or
	//(turned an odd eighth) half the depth of its tiles down the screen
	const sf::Vector2f pixels(texture->getSize());
	const int shown = turning::picture(turns(), heading);
	const bool diagonal = (shown & 1) != 0 && (type->diagonalArt.size() == 4 || footprint::slanted(*type));
	const int depth = shown == 1 || shown == 5 ? type->footprint.x : type->footprint.y;
	const float foot = diagonal ? 17.5f + std::ceil(float(depth - 1) * 11.31f) : 1.5f + 8.f * float(type->footprint.x + type->footprint.y);
	setPosition(std::floor(_middle.x + 0.5f) - std::floor(pixels.x * 0.5f), std::floor(_middle.y) - std::round(pixels.y - foot - 0.5f));
	//(no art of its own for a quarter turn: mirrored, as in fitSprite)
	const bool mirrored = ((shown / 2) & 1) && type->footprint.x != type->footprint.y && type->turnArt.empty();
	setOrigin(mirrored ? pixels.x : 0.f, 0.f);
	setScale(mirrored ? -1.f : 1.f, 1.f);
}

//the slot and wall edge come from the catalogue (tileCatalogue.cpp). an unknown key has no layer,
//so it can't be placed on a tile.
void tileObject::setTypeFromKey(const std::string& _key)
{
	type = findTileType(_key);
	layer = type ? type->layer : tileLayer::none;
	wallEdge = type ? type->wallEdge : -1;
	settingValues.clear();
	if (type)
	{
		for (const itemSetting& setting : type->settings)
			settingValues.push_back(setting.defaultValue);
	}
	held = defaultContents();
	acceptsOnly.clear();
	produced.clear();
	progress = 0.0;
}

bool tileObject::holdsContents() const
{
	return type && (type->fluid.tank || type->storage.isStore() || !type->recipes.empty()) && !isPart();   //a part's contents are its machine's
}

std::vector<tileObject::heldMaterial> tileObject::defaultContents() const
{
	//a tank is placed full of its liquid or gas (unless its item says empty)
	const materialInfo* filling = holdsContents() && type->fluid.placedFull ? findMaterial(type->fluid.liquid) : nullptr;
	if (filling && fluid::tankTakes(type->fluid, *filling) && type->fluid.capacity > 0.0)
		return { heldMaterial{ type->fluid.liquid, fluid::fullAmount(type->fluid, *filling) } };
	return {};
}

double tileObject::amountOf(const std::string& _material) const
{
	for (const heldMaterial& h : contents())
	{
		if (h.material == _material)
			return h.amount;
	}
	return 0.0;
}

void tileObject::setContents(const std::string& _material, double _amount)
{
	held.clear();
	if (_amount > 0.0 && std::isfinite(_amount) && !_material.empty())
		held.push_back(heldMaterial{ _material, _amount });
}

namespace
{
	//the index of a setting in the type's list, or -1
	int settingIndex(const tileTypeInfo* _type, const std::string& _key)
	{
		if (!_type)
			return -1;
		for (int i = 0; i < int(_type->settings.size()); i++)
		{
			if (_type->settings[i].key == _key)
				return i;
		}
		return -1;
	}

	double clampToSetting(const itemSetting& _setting, double _value)
	{
		if (_setting.type == itemSetting::kind::toggle)
			return _value != 0.0 ? 1.0 : 0.0;
		return std::clamp(_value, _setting.minimum, _setting.maximum);
	}
}

double tileObject::getSetting(const std::string& _key) const
{
	if (owner)
		return owner->getSetting(_key);   //a part reads its machine's settings
	const int i = settingIndex(type, _key);
	return i >= 0 && i < int(settingValues.size()) ? settingValues[i] : 0.0;
}

bool tileObject::setSetting(const std::string& _key, double _value)
{
	const int i = settingIndex(type, _key);
	if (i < 0 || i >= int(settingValues.size()) || !std::isfinite(_value))
		return false;
	settingValues[i] = clampToSetting(type->settings[i], _value);
	return true;
}

std::string tileObject::settingsText(bool _withContents) const
{
	std::string text;
	if (!type)
		return text;
	for (int i = 0; i < int(type->settings.size()) && i < int(settingValues.size()); i++)
	{
		if (settingValues[i] == type->settings[i].defaultValue)
			continue;
		std::ostringstream value;   //"C" formatting (always a '.'), up to 15 digits: 240, 232.5
		value.imbue(std::locale::classic());
		value << std::setprecision(15) << settingValues[i];
		if (!text.empty())
			text += ";";
		text += type->settings[i].key + "=" + value.str();
	}
	//what it holds, when that isn't what a new one starts with: "@water=850", or "@empty"
	if (_withContents && holdsContents() && held != defaultContents())
	{
		if (held.empty())
			text += std::string(text.empty() ? "" : ";") + "@empty";
		for (const heldMaterial& h : held)
		{
			std::ostringstream value;
			value.imbue(std::locale::classic());
			value << std::setprecision(15) << h.amount;
			text += std::string(text.empty() ? "" : ";") + "@" + h.material + "=" + value.str();
		}
	}
	//a machine's output buffer: "@>iron=6"
	for (const heldMaterial& h : (_withContents && holdsContents() ? produced : std::vector<heldMaterial>()))
	{
		std::ostringstream value;
		value.imbue(std::locale::classic());
		value << std::setprecision(15) << h.amount;
		text += std::string(text.empty() ? "" : ";") + "@>" + h.material + "=" + value.str();
	}
	//a container's filter: the one solid it takes from the tubes
	if (holdsContents() && type->storage.isStore() && !acceptsOnly.empty())
		text += std::string(text.empty() ? "" : ";") + "accept=" + acceptsOnly;
	//its damage (a copy is made new: left out with the contents)
	if (_withContents && !owner && wear > 0.0)
	{
		std::ostringstream value;
		value.imbue(std::locale::classic());
		value << std::setprecision(4) << wear;
		text += std::string(text.empty() ? "" : ";") + "damage=" + value.str();
	}
	return text;
}

bool tileObject::applySettingsText(const std::string& _text)
{
	bool allGood = true;
	bool contentsGiven = false;   //the first "@" entry replaces what a new one starts with
	std::istringstream entries(_text);
	std::string entry;
	while (std::getline(entries, entry, ';'))
	{
		if (entry.empty())
			continue;
		if (entry[0] == '@')
		{
			//what it holds: "@empty", or "@<material>=<amount>" (a tank takes only liquids); a machine's output buffer "@>..."
			const bool output = entry.size() > 1 && entry[1] == '>';
			if (output)
				entry.erase(1, 1);
			if (!contentsGiven && !output)
				held.clear();
			contentsGiven = contentsGiven || !output;
			if (entry == "@empty")
				continue;
			const size_t equals = entry.find('=');
			const std::string material = entry.substr(1, equals == std::string::npos ? std::string::npos : equals - 1);
			const materialInfo* known = findMaterial(material);
			double amount = 0.0;
			bool parsed = false;
			if (equals != std::string::npos)
			{
				std::istringstream number(entry.substr(equals + 1));
				number.imbue(std::locale::classic());
				parsed = bool(number >> amount) && number.peek() == std::char_traits<char>::eof() && std::isfinite(amount) && amount >= 0.0;
			}
			//a machine's buffers: any material, kg or L
			if (holdsContents() && !type->recipes.empty() && known && parsed)
			{
				if (amount > 0.0)
					(output ? produced : held).push_back(heldMaterial{ material, amount });
				continue;
			}
			//a tank holds one liquid (litres) or gas (kg); storage holds solids (kg)
			const bool tank = holdsContents() && type->fluid.tank;
			const bool store = holdsContents() && type->storage.isStore();
			const bool right = known && (tank ? fluid::tankTakes(type->fluid, *known) : known->state == materialInfo::phase::solid);
			if (!(tank || store) || !right || !parsed)
			{
				std::cout << "[WARN] " << tileTextureKey << ": ignored what it held, '" << entry << "'\n";
				allGood = false;
				continue;
			}
			if (tank && amount > 0.0)
				//(a cold gas packs tighter, so a gas tank may hold more kg than fills it at 20 C)
				held = { heldMaterial{ material, std::min(amount, fluid::fullAmount(type->fluid, *known) * (type->fluid.gas ? 4.0 : 1.0)) } };
			if (store && amount > 0.0 && storage::put(*this, *known, amount) < amount - 1e-9)
			{
				std::cout << "[WARN] " << tileTextureKey << ": not all of '" << entry << "' fits in it any more\n";
				allGood = false;
			}
			continue;
		}
		if (entry.rfind("damage=", 0) == 0)
		{
			//how damaged it is, 0..1
			std::istringstream number(entry.substr(7));
			number.imbue(std::locale::classic());
			double value = 0.0;
			if (number >> value && std::isfinite(value))
				setDamage(value);
			else
			{
				std::cout << "[WARN] " << tileTextureKey << ": ignored '" << entry << "'\n";
				allGood = false;
			}
			continue;
		}
		if (entry.rfind("accept=", 0) == 0)
		{
			//a container's filter: a solid's key
			const materialInfo* known = findMaterial(entry.substr(7));
			if (holdsContents() && type->storage.isStore() && known && known->state == materialInfo::phase::solid)
				acceptsOnly = known->key;
			else
			{
				std::cout << "[WARN] " << tileTextureKey << ": ignored the filter '" << entry << "'\n";
				allGood = false;
			}
			continue;
		}
		const size_t equals = entry.find('=');
		const std::string key = entry.substr(0, equals);
		double value = 0.0;
		bool parsed = false;
		if (equals != std::string::npos)
		{
			std::istringstream number(entry.substr(equals + 1));
			number.imbue(std::locale::classic());
			parsed = bool(number >> value) && number.peek() == std::char_traits<char>::eof();
		}
		if (!parsed || !setSetting(key, value))
		{
			std::cout << "[WARN] " << tileTextureKey << ": ignored setting '" << entry << "'\n";
			allGood = false;
		}
	}
	return allGood;
}

void tileObject::SetWorldPosition(float _x, float _y){}
void tileObject::SetWorldPosition(const sf::Vector2f& _position){}
sf::Vector2f tileObject::GetWorldPosition() { return worldPosition; }

void tileObject::SetWorldZ(float _z)
{
	sf::Vector2f currentPosition = getPosition();
	setPosition(currentPosition.x, currentPosition.y + _z);
	worldZ = _z;
}

void tileObject::resetWorldZ()
{
	sf::Vector2f currentPosition = getPosition();
	setPosition(currentPosition.x, currentPosition.y - worldZ);
	worldZ = 0;
}
float tileObject::GetWorldZ() { return worldZ; }
