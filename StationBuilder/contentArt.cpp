#include "content.h"
#include "tileCatalogue.h"
#include "textureManager.h"
#include "lineArt.h"
#include "station.h"
#include <algorithm>
#include <map>

namespace
{
	//calls _visit(tileObject*) for every object on every tile of every level
	template <typename F>
	void forEachPlaced(station& _station, F&& _visit)
	{
		for (int lv = 0; lv < _station.getLayerListSize(); lv++)
		{
			for (tile& t : _station.getIsoLevel(float(lv))->levelTiles)
				t.forEachObject(_visit);
		}
	}
}

namespace
{
	//a flat floor's art as it lies on a deck turned an eighth: its diamond as an upright rectangle, 46 x 23 px
	sf::Image slantedArt(const sf::Image& _art, bool _outline)
	{
		sf::Image made;
		made.create(64, 64, sf::Color::Transparent);
		if (_art.getSize().x < 64 || _art.getSize().y < 64)
			return made;
		for (unsigned y = 35; y < 58; y++)
			for (unsigned x = 9; x < 55; x++)
			{
				//(the blank grid tile is only a thin line round: drawn again, as it would come out broken)
				if (_outline)
				{
					if (x == 9 || x == 54 || y == 35 || y == 57)
						made.setPixel(x, y, _art.getPixel(0, 46));
					continue;
				}
				//its place in the diamond: turned back an eighth, with the height undone
				const float k = 0.70710678f, dx = (float(x) + 0.5f - 32.f) * 0.98f, dy = (float(y) + 0.5f - 46.5f) * 2.f * 0.98f;
				const float sx = 32.f + (dx + dy) * k, sy = 46.5f + (dy - dx) * k * 0.5f;
				if (sx >= 0.f && sx < 64.f && sy >= 0.f && sy < 64.f)
					made.setPixel(x, y, _art.getPixel(unsigned(sx), unsigned(sy)));
			}
		return made;
	}
}

namespace content
{
	void loadArt(textureManager& _textures)
	{
		//each item's art under its key, its art for each quarter turn (if it has its own) as "key@1".."key@3", and for the
		//eighths between as "key@0d".."key@3d" (footprint::pictureKey)
		struct picture { std::string key, file; int eighths; };
		auto pictures = [](const tileTypeInfo& _type) {
			std::vector<picture> list{ { _type.key, _type.art, 0 } };
			for (size_t t = 0; t < _type.turnArt.size(); t++)
				list.push_back({ _type.key + "@" + std::to_string(t + 1), _type.turnArt[t], int(t + 1) * 2 });
			for (size_t t = 0; t < _type.diagonalArt.size(); t++)
				list.push_back({ _type.key + "@" + std::to_string(t) + "d", _type.diagonalArt[t], int(t) * 2 + 1 });
			return list;
		};
		for (const tileTypeInfo& type : tileCatalogue())
		{
			if (type.removed)
				continue;
			for (const auto& [key, file, eighths] : pictures(type))
			{
				if (!_textures.addTexture(key, file))
					addMessage({ true, type.origin, "art: can't load \"" + file + "\" (paths are from the game folder, e.g. \"tiles/cable.png\")" });
			}
			for (size_t e = 0; e < type.cutArt.size(); e++)
				if (!_textures.addTexture(footprint::cutKey(type, int(e)), type.cutArt[e]))
					addMessage({ true, type.origin, "cut_art: can't load \"" + type.cutArt[e] + "\"" });
			sf::Image flat;
			if (footprint::slanted(type) && flat.loadFromFile(type.art))
				_textures.addTexture(type.key + "@0d", slantedArt(flat, type.layer == tileLayer::background));
		}
		//the materials' icons, without the empty edges round them
		for (materialInfo& material : catalogueStore::materials())
		{
			material.iconTexture = nullptr;
			if (material.removed || material.icon.empty())
				continue;
			sf::Image icon;
			const std::string key = "material:" + material.key;
			if (!icon.loadFromFile(material.icon) || !_textures.addTexture(key, icon))
			{
				addMessage({ false, material.origin, "icon: can't load \"" + material.icon + "\" (its colour is shown)" });
				continue;
			}
			const sf::Vector2i size(icon.getSize());
			sf::Vector2i first = size, last(-1, -1);
			for (int y = 0; y < size.y; y++)
				for (int x = 0; x < size.x; x++)
					if (icon.getPixel(x, y).a > 0)
					{
						first = sf::Vector2i(std::min(first.x, x), std::min(first.y, y));
						last = sf::Vector2i(std::max(last.x, x), std::max(last.y, y));
					}
			if (last.x < 0)
				continue;   //(an empty picture)
			material.iconArea = sf::IntRect(first, last - first + sf::Vector2i(1, 1));
			material.iconTexture = _textures.getTexture(key);
		}
		//the versions with only some arms: cut from four-way art, or the item drawn over another item's arms
		for (const tileTypeInfo& type : tileCatalogue())
		{
			if (type.removed || type.drawArms.empty())
				continue;
			for (const auto& [key, file, eighths] : pictures(type))
			{
				if (footprint::pictureKey(type, eighths) != key)
					continue;   //(the same picture as one before it)
				const bool diagonal = (eighths & 1) != 0;
				if (type.drawArms == "cross" || type.drawArms == "cross_upright")
					lineArt::makeVariants(_textures, key, file, type.drawArms == "cross_upright", diagonal);
				else if (const tileTypeInfo* under = findTileType(type.drawArms))
					lineArt::makeDeviceVariants(_textures, key, file, footprint::pictureFile(*under, eighths & 1), diagonal && under->diagonalArt.size() == 4);
			}
		}
	}

	const report& reload(const std::string& _folder, station& _station, textureManager& _textures)
	{
		return reload(_folder, std::vector<station*>{ &_station }, _textures);
	}

	const report& reload(const std::string& _folder, const std::vector<station*>& _stations, textureManager& _textures)
	{
		//every placed object's settings, read while the definitions they were made with are still in place (parts of big
		//machines keep nothing of their own: they read their machine's)
		std::map<tileObject*, std::string> saved;
		for (station* s : _stations)
		{
			forEachPlaced(*s, [&](tileObject* _object) {
				if (!_object->isPart())
					saved[_object] = _object->settingsText();
			});
		}

		load(_folder);
		loadArt(_textures);

		//each object takes its (possibly changed) definition: its settings put back by key (ones the item no longer
		//has are dropped), then every picture is put back (line pieces get their arms back when lineArt::update next runs)
		for (station* s : _stations)
		{
			forEachPlaced(*s, [&](tileObject* _object) {
				if (_object->isPart())
					return;
				_object->setTypeFromKey(_object->tileTextureKey);
				_object->applySettingsText(saved[_object]);
			});
			forEachPlaced(*s, [&](tileObject* _object) {
				if (_object->isPart())
					_object->type = _object->owner->type;
			});
			for (int lv = 0; lv < s->getLayerListSize(); lv++)
			{
				s->getIsoLevel(float(lv))->refreshSprites();
				s->getIsoLevel(float(lv))->markChanged();
			}
		}
		return lastReport();
	}
}
