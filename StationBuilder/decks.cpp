#include "decks.h"
#include "station.h"
#include "tileCatalogue.h"
#include <imgui.h>
#include "uiTheme.h"
#include <algorithm>
#include <cmath>
#include <set>

namespace
{
	const ImVec4 amber = uiTheme::warning;
	const ImVec4 green = uiTheme::good;

	ImVec2 pixel(const sf::RenderWindow& _window, sf::Vector2f _world)
	{
		const sf::Vector2i p = _window.mapCoordsToPixel(_world);
		return ImVec2(float(p.x), float(p.y));
	}
	//the ends of a tile's side, in world units: the corners between tiles sit half a tile from their centres
	void sideEnds(const isometricLevel& _level, sf::Vector2i _tile, int _side, sf::Vector2f& _a, sf::Vector2f& _b)
	{
		const float x = float(_tile.x), y = float(_tile.y);
		static const float ends[4][4] = { { -0.5f, -0.5f, -0.5f, 0.5f }, { -0.5f, -0.5f, 0.5f, -0.5f }, { -0.5f, 0.5f, 0.5f, 0.5f }, { 0.5f, -0.5f, 0.5f, 0.5f } };
		const float* e = ends[_side & 3];
		_a = _level.tileCentreWorld(sf::Vector2f(x + e[0], y + e[1]));
		_b = _level.tileCentreWorld(sf::Vector2f(x + e[2], y + e[3]));
	}
	bool builtOn(isometricLevel& _level, sf::Vector2i _tile)
	{
		return _level.isInLevel(_tile) && _level.levelTiles[_level.coords2TileIndex(_tile.x, _tile.y)].hasAnything();
	}
}

namespace decks
{
	const char* shapeName(shape _shape)
	{
		switch (_shape)
		{
		case shape::octagon: return "Octagon";
		case shape::cross: return "Cross";
		case shape::ellipse: return "Round";
		default: return "Rectangle";
		}
	}

	std::vector<sf::Vector2i> shapeTiles(shape _shape, sf::Vector2i _size, sf::Vector2i _centre)
	{
		std::vector<sf::Vector2i> tiles;
		const int w = std::max(_size.x, 1), h = std::max(_size.y, 1);
		const sf::Vector2i corner = _centre - sf::Vector2i(w / 2, h / 2);
		const int cut = std::max(1, std::min(w, h) / 3);   //an octagon's corners
		for (int j = 0; j < h; j++)
		{
			for (int i = 0; i < w; i++)
			{
				bool in = true;
				switch (_shape)
				{
				case shape::octagon:
					in = i + j >= cut && (w - 1 - i) + j >= cut && i + (h - 1 - j) >= cut && (w - 1 - i) + (h - 1 - j) >= cut;
					break;
				case shape::cross:
					in = (j >= h / 4 && j < h - h / 4) || (i >= w / 4 && i < w - w / 4);
					break;
				case shape::ellipse:
				{
					const double dx = (i + 0.5 - w / 2.0) / (w / 2.0), dy = (j + 0.5 - h / 2.0) / (h / 2.0);
					in = dx * dx + dy * dy <= 1.0;
					break;
				}
				default:
					break;
				}
				if (in)
					tiles.push_back(corner + sf::Vector2i(i, j));
			}
		}
		return tiles;
	}

	int setArea(isometricLevel& _level, const std::vector<sf::Vector2i>& _tiles)
	{
		std::set<std::pair<int, int>> wanted;
		for (const sf::Vector2i& t : _tiles)
			wanted.insert({ t.x, t.y });
		int kept = 0;
		for (int y = 1; y <= int(_level.getSizeH()); y++)
		{
			for (int x = 1; x <= int(_level.getSizeW()); x++)
			{
				const bool in = wanted.count({ x, y }) > 0;
				const bool built = builtOn(_level, sf::Vector2i(x, y));
				kept += !in && built;
				_level.setArea(sf::Vector2i(x, y), in || built);
			}
		}
		return kept;
	}

	void addArea(isometricLevel& _level, sf::Vector2i _from, sf::Vector2i _to)
	{
		for (int y = std::min(_from.y, _to.y); y <= std::max(_from.y, _to.y); y++)
			for (int x = std::min(_from.x, _to.x); x <= std::max(_from.x, _to.x); x++)
				_level.setArea(sf::Vector2i(x, y), true);
	}

	int removeArea(isometricLevel& _level, sf::Vector2i _from, sf::Vector2i _to)
	{
		int kept = 0;
		for (int y = std::min(_from.y, _to.y); y <= std::max(_from.y, _to.y); y++)
		{
			for (int x = std::min(_from.x, _to.x); x <= std::max(_from.x, _to.x); x++)
			{
				if (!_level.inArea(sf::Vector2i(x, y)))
					continue;
				if (builtOn(_level, sf::Vector2i(x, y)))
					kept++;
				else
					_level.setArea(sf::Vector2i(x, y), false);
			}
		}
		return kept;
	}

	sf::Vector2i areaCentre(const isometricLevel& _level)
	{
		long long sx = 0, sy = 0, n = 0;
		for (int y = 1; y <= int(const_cast<isometricLevel&>(_level).getSizeH()); y++)
			for (int x = 1; x <= int(const_cast<isometricLevel&>(_level).getSizeW()); x++)
				if (_level.inArea(sf::Vector2i(x, y)))
				{
					sx += x;
					sy += y;
					n++;
				}
		if (n == 0)
			return sf::Vector2i(int(const_cast<isometricLevel&>(_level).getSizeW()) / 2, int(const_cast<isometricLevel&>(_level).getSizeH()) / 2);
		return sf::Vector2i(int(std::lround(double(sx) / double(n))), int(std::lround(double(sy) / double(n))));
	}

	int hullCount(const isometricLevel& _level)
	{
		int count = 0;
		for (const tile& t : _level.levelTiles)
			count += t.hasFloor();
		return count;
	}

	bool isEmpty(const isometricLevel& _level)
	{
		for (const tile& t : _level.levelTiles)
			if (t.hasAnything())
				return false;
		return true;
	}

	void startingStation(station& _station)
	{
		const sf::Vector2i centre(gridSize / 2, gridSize / 2);
		//the lowest deck: room to grow round a walled 12 x 8 room
		_station.appendNewIsoLevel(float(gridSize), float(gridSize), 64.f);
		isometricLevel& lowest = *_station.getIsoLevel(0.f);
		setArea(lowest, shapeTiles(shape::rectangle, sf::Vector2i(24, 18), centre));
		const sf::Vector2i from = centre - sf::Vector2i(6, 4), to = centre + sf::Vector2i(5, 3);
		for (int y = from.y; y <= to.y; y++)
			for (int x = from.x; x <= to.x; x++)
				lowest.addObjectToTile(sf::Vector2f(float(x), float(y)), "floor");
		for (int x = from.x; x <= to.x; x++)
		{
			lowest.addObjectToTile(sf::Vector2f(float(x), float(from.y)), "wallUR");
			lowest.addObjectToTile(sf::Vector2f(float(x), float(to.y)), "wallLL");
		}
		for (int y = from.y; y <= to.y; y++)
		{
			lowest.addObjectToTile(sf::Vector2f(float(from.x), float(y)), "wallUL");
			lowest.addObjectToTile(sf::Vector2f(float(to.x), float(y)), "wallLR");
		}
		//the deck above: an octagon to build on
		_station.appendNewIsoLevel(float(gridSize), float(gridSize), 64.f);
		setArea(*_station.getIsoLevel(1.f), shapeTiles(shape::octagon, sf::Vector2i(18, 14), centre));
		_station.setCurrentLevel(0);
	}

	namespace
	{
		//0..1 from a tile and a seed
		double hashed(int _x, int _y, int _seed)
		{
			const double v = std::sin(_x * 127.1 + _y * 311.7 + _seed * 74.7) * 43758.5453;
			return v - std::floor(v);
		}
		//smooth patches over the tiles, 0..1, changing over about _scale tiles
		double patches(int _x, int _y, double _scale, int _seed)
		{
			const double gx = _x / _scale, gy = _y / _scale;
			const int ix = int(std::floor(gx)), iy = int(std::floor(gy));
			double fx = gx - ix, fy = gy - iy;
			fx = fx * fx * (3.0 - 2.0 * fx);
			fy = fy * fy * (3.0 - 2.0 * fy);
			auto at = [&](int _i, int _j) { return hashed(ix + _i, iy + _j, _seed); };
			return (at(0, 0) * (1.0 - fx) + at(1, 0) * fx) * (1.0 - fy) + (at(0, 1) * (1.0 - fx) + at(1, 1) * fx) * fy;
		}
		//places something and gives it back (nullptr if the tile refused it)
		tileObject* place(isometricLevel& _level, int _x, int _y, const char* _key, const std::string& _settings = "")
		{
			if (!_level.addObjectToTile(sf::Vector2f(float(_x), float(_y)), _key, _settings))
				return nullptr;
			tileObject* placed = nullptr;
			_level.levelTiles[size_t(_level.coords2TileIndex(_x, _y))].forEachObject([&](tileObject* _o) {
				if (_o->tileTextureKey == _key || (_o->type && _o->type->key == _key))
					placed = _o;
			});
			return placed;
		}
		void damage(isometricLevel& _level, tileObject* _object, double _damage)
		{
			if (_object)
				_level.setDamage(_object, std::clamp(_damage, 0.0, 1.0));
		}
		//every floor and wall on a level within a rectangle, damaged by patches: _base at least, up to _base + _spread;
		//where the hole patches run high, broken through
		void wear(isometricLevel& _level, sf::Vector2i _from, sf::Vector2i _to, double _base, double _spread, double _holes, int _seed)
		{
			for (int y = _from.y; y <= _to.y; y++)
				for (int x = _from.x; x <= _to.x; x++)
				{
					if (!_level.isInLevel(sf::Vector2i(x, y)))
						continue;
					_level.levelTiles[size_t(_level.coords2TileIndex(x, y))].forEachObject([&](tileObject* _o) {
						if (!_o->type || (_o->layer != tileLayer::floor && _o->layer != tileLayer::wall))
							return;
						double d = _base + _spread * patches(x, y, 4.0, _seed) + 0.12 * hashed(x, y, _seed + 1);
						if (_o->layer == tileLayer::floor && patches(x, y, 2.5, _seed + 2) > 1.0 - _holes)
							d = 1.0;
						damage(_level, _o, d);
					});
				}
		}
	}

	void weather(isometricLevel& _level, double _least, double _most, int _seed)
	{
		_least = std::clamp(_least, 0.0, 1.0);
		_most = std::clamp(_most, _least, 1.0);
		//how much breaks outright: none below about half worn, a fair share of the floors near the worst
		const double holes = std::clamp((_most - 0.45) * 0.5, 0.0, 0.3);
		const int width = int(_level.getSizeW()), height = int(_level.getSizeH());
		auto tileOf = [&](int _x, int _y) -> tile& { return _level.levelTiles[size_t(_level.coords2TileIndex(_x, _y))]; };
		//the docks' tiles: no holes within two tiles of them
		std::vector<sf::Vector2i> docks;
		for (int y = 1; y <= height; y++)
			for (int x = 1; x <= width; x++)
				tileOf(x, y).forEachObject([&](tileObject* _o) {
					const tileObject& thing = _o->machine();
					if (thing.type && thing.type->dock.isDock)
						docks.push_back({ x, y });
				});
		auto nearDock = [&](int _x, int _y) {
			return std::any_of(docks.begin(), docks.end(), [&](sf::Vector2i _d) { return std::max(std::abs(_d.x - _x), std::abs(_d.y - _y)) <= 2; });
		};
		std::set<const tileObject*> done;
		for (int y = 1; y <= height; y++)
			for (int x = 1; x <= width; x++)
			{
				std::vector<tileObject*> things;
				tileOf(x, y).forEachObject([&](tileObject* _o) {
					tileObject& thing = _o->machine();
					if (thing.type && (thing.layer == tileLayer::floor || thing.layer == tileLayer::wall || thing.layer == tileLayer::fixture) &&
						done.insert(&thing).second)
						things.push_back(&thing);
				});
				for (tileObject* thing : things)
				{
					const tileTypeInfo& type = *thing->type;
					const int which = thing->layer == tileLayer::wall ? thing->wallEdge : int(thing->layer) * 7;
					double d = std::clamp(_least + (_most - _least) * patches(x, y, 4.0, _seed) + 0.1 * (hashed(x, y, _seed + 1 + which) - 0.5), _least, _most);
					if (type.dock.isDock)
						d = std::min(d, 0.45);
					else if (thing->layer == tileLayer::floor && !type.frame && !type.solid && !nearDock(x, y) && patches(x, y, 2.5, _seed + 2) > 1.0 - holes)
						d = 1.0;
					else if (thing->layer == tileLayer::wall && !nearDock(x, y) && hashed(x * 4 + which, y, _seed + 3) < holes * 0.35)
						d = 1.0;
					else if (thing->layer == tileLayer::fixture && hashed(x, y * 3 + 1, _seed + 4) < holes * 0.8)
						d = 1.0;
					damage(_level, thing, d);
				}
			}
	}

	void derelictStation(station& _station)
	{
		startingStation(_station);
		isometricLevel& lowest = *_station.getIsoLevel(0.f);
		isometricLevel& upper = *_station.getIsoLevel(1.f);
		const sf::Vector2i centre(gridSize / 2, gridSize / 2);
		const sf::Vector2i from = centre - sf::Vector2i(6, 4), to = centre + sf::Vector2i(5, 3);   //the room: 18-29, 20-27

		//the room's power: a generator at the back, a cable along the back wall and one down the middle, three lamps and a
		//heater. (all in tiles from the room's corner)
		auto at = [&](int _dx, int _dy) { return from + sf::Vector2i(_dx, _dy); };
		std::vector<tileObject*> cables;
		for (int dx = 1; dx <= 10; dx++)
			cables.push_back(place(lowest, at(dx, 1).x, at(dx, 1).y, "cable"));
		for (int dy = 2; dy <= 6; dy++)
			cables.push_back(place(lowest, at(6, dy).x, at(6, dy).y, "cable"));
		tileObject* generator = place(lowest, at(1, 1).x, at(1, 1).y, "generator");
		tileObject* heater = place(lowest, at(7, 1).x, at(7, 1).y, "heater");
		tileObject* lamps[3] = { place(lowest, at(3, 1).x, at(3, 1).y, "light"), place(lowest, at(9, 1).x, at(9, 1).y, "light"),
			place(lowest, at(6, 5).x, at(6, 5).y, "light") };
		place(lowest, at(10, 6).x, at(10, 6).y, "crate", "@iron=450");

		//a breached annex outside the room's lower right wall, open to the room where that wall broke
		const sf::Vector2i annexFrom(to.x + 1, from.y + 2), annexTo(to.x + 4, from.y + 5);
		for (int y = annexFrom.y; y <= annexTo.y; y++)
			for (int x = annexFrom.x; x <= annexTo.x; x++)
				place(lowest, x, y, "floor");
		for (int x = annexFrom.x; x <= annexTo.x; x++)
		{
			place(lowest, x, annexFrom.y, "wallUR");
			place(lowest, x, annexTo.y, "wallLL");
		}
		for (int y = annexFrom.y; y <= annexTo.y; y++)
			place(lowest, annexTo.x, y, "wallLR");
		//a door from the room to the annex, in the wall between them (a wall the player can go through)
		{
			tile& t = lowest.levelTiles[size_t(lowest.coords2TileIndex(to.x, annexTo.y))];
			if (tileObject* wall = const_cast<tileObject*>(t.wallAt(3)))
			{
				t.removeTileObject(wall);
				delete wall;
				lowest.markChanged();
			}
			place(lowest, to.x, annexTo.y, "doorLR");
		}

		//the wreck of a room on the deck above
		const sf::Vector2i wreckFrom = centre + sf::Vector2i(-3, -2), wreckTo = centre + sf::Vector2i(2, 1);
		for (int y = wreckFrom.y; y <= wreckTo.y; y++)
			for (int x = wreckFrom.x; x <= wreckTo.x; x++)
				place(upper, x, y, "floor");
		for (int x = wreckFrom.x; x <= wreckTo.x; x++)
			place(upper, x, wreckFrom.y, "wallUR");
		for (int y = wreckFrom.y; y <= wreckTo.y; y++)
			place(upper, wreckFrom.x, y, "wallUL");

		//the damage: the room worn in patches with a few holes, the annex and the wreck worse
		wear(lowest, from, to, 0.15, 0.6, 0.24, 1);
		wear(lowest, annexFrom, annexTo, 0.45, 0.5, 0.4, 7);
		wear(upper, wreckFrom, wreckTo, 0.55, 0.45, 0.45, 13);
		//breaches: the room's wall to the annex, the room's front wall, the annex's far wall
		auto breach = [&](isometricLevel& _level, int _x, int _y, int _edge) {
			_level.levelTiles[size_t(_level.coords2TileIndex(_x, _y))].forEachObject([&](tileObject* _o) {
				if (_o->layer == tileLayer::wall && _o->wallEdge == _edge)
					damage(_level, _o, 1.0);
			});
		};
		breach(lowest, to.x, from.y + 3, 3);
		breach(lowest, from.x + 4, to.y, 2);
		breach(lowest, annexTo.x, annexFrom.y + 2, 3);
		breach(upper, wreckFrom.x + 2, wreckFrom.y, 1);
		//the equipment: the generator broken, two breaks in the cables, the lamps and the heater damaged
		damage(lowest, generator, 1.0);
		damage(lowest, heater, 0.6);
		const double lampDamage[3] = { 0.35, 0.55, 0.25 };
		for (int i = 0; i < 3; i++)
			damage(lowest, lamps[i], lampDamage[i]);
		for (size_t i = 0; i < cables.size(); i++)
			damage(lowest, cables[i], i == 3 || i == 12 ? 1.0 : 0.15 + 0.5 * hashed(int(i), 3, 5));
		_station.setCurrentLevel(0);
	}

	void drawGuides(const sf::RenderWindow& _window, station& _station, bool _wholeGrid)
	{
		const int current = _station.getCurrentLevel();
		isometricLevel& level = *_station.getIsoLevel(float(current));
		ImDrawList* list = ImGui::GetBackgroundDrawList();
		const int w = int(level.getSizeW()), h = int(level.getSizeH());
		sf::Vector2f a, b;
		//the whole grid, faintly, while the area is being grown
		if (_wholeGrid)
		{
			for (int j = 0; j <= h; j++)
				list->AddLine(pixel(_window, level.tileCentreWorld(sf::Vector2f(0.5f, j + 0.5f))), pixel(_window, level.tileCentreWorld(sf::Vector2f(w + 0.5f, j + 0.5f))),
					IM_COL32(120, 200, 255, 45), 1.f);
			for (int i = 0; i <= w; i++)
				list->AddLine(pixel(_window, level.tileCentreWorld(sf::Vector2f(i + 0.5f, 0.5f))), pixel(_window, level.tileCentreWorld(sf::Vector2f(i + 0.5f, h + 0.5f))),
					IM_COL32(120, 200, 255, 45), 1.f);
		}
		//the hull of the deck below: where floors on this deck would sit over it
		if (current > 0)
		{
			isometricLevel& lower = *_station.getIsoLevel(float(current - 1));
			for (int y = 1; y <= h; y++)
				for (int x = 1; x <= w; x++)
				{
					if (!lower.hasFloor(sf::Vector2i(x, y)))
						continue;
					for (int side = 0; side < 4; side++)
					{
						if (lower.hasFloor(sf::Vector2i(x, y) + footprint::step(side)))
							continue;
						sideEnds(level, sf::Vector2i(x, y), side, a, b);
						list->AddLine(pixel(_window, a), pixel(_window, b), IM_COL32(90, 220, 255, 120), 2.f);
					}
				}
		}
		//the edge of this deck's area
		if (level.hasWholeArea())
			return;
		for (int y = 1; y <= h; y++)
			for (int x = 1; x <= w; x++)
			{
				if (!level.inArea(sf::Vector2i(x, y)))
					continue;
				for (int side = 0; side < 4; side++)
				{
					if (level.inArea(sf::Vector2i(x, y) + footprint::step(side)))
						continue;
					sideEnds(level, sf::Vector2i(x, y), side, a, b);
					list->AddLine(pixel(_window, a), pixel(_window, b), IM_COL32(255, 200, 80, 190), 2.5f);
				}
			}
	}
}

void deckPanel::say(const std::string& _text, bool _problem)
{
	message = _text;
	messageProblem = _problem;
	messageTime = ImGui::GetCurrentContext() ? ImGui::GetTime() : 0.0;
}

void deckPanel::stopTool()
{
	state = tool::none;
	dragging = false;
}

bool deckPanel::escape()
{
	if (dragging)
	{
		dragging = false;
		return true;
	}
	if (state != tool::none)
	{
		stopTool();
		return true;
	}
	return false;
}

void deckPanel::update(station& _station, sf::Vector2i _hovered, bool _inLevel, bool _leftPressed, bool _leftDown, bool _guiWantsMouse)
{
	if (state == tool::none)
		return;
	if (_leftPressed && !_guiWantsMouse && _inLevel)
	{
		dragging = true;
		dragFrom = dragTo = _hovered;
	}
	if (!dragging)
		return;
	if (_inLevel)
		dragTo = _hovered;
	if (_leftDown)
		return;
	dragging = false;
	isometricLevel& level = *_station.getCurrentIsoLevel();
	if (state == tool::grow)
		decks::addArea(level, dragFrom, dragTo);
	else
	{
		const int kept = decks::removeArea(level, dragFrom, dragTo);
		if (kept > 0)
			say(std::to_string(kept) + (kept == 1 ? " tile has" : " tiles have") + " something built on it: left in the area", true);
	}
}

void deckPanel::highlight(station& _station, sf::Vector2i _hovered, bool _inLevel)
{
	if (state == tool::none)
		return;
	const sf::Color tint = state == tool::grow ? sf::Color(150, 255, 150) : sf::Color(255, 140, 140);
	if (!dragging)
	{
		if (_inLevel)
			_station.highlightTile(sf::Vector2f(_hovered), tint);
		return;
	}
	for (int y = std::min(dragFrom.y, dragTo.y); y <= std::max(dragFrom.y, dragTo.y); y++)
		for (int x = std::min(dragFrom.x, dragTo.x); x <= std::max(dragFrom.x, dragTo.x); x++)
			_station.highlightTile(sf::Vector2f(float(x), float(y)), tint);
}

bool deckPanel::draw(station& _station, float _scale, ImFont* _font)
{
	if (!open)
		return false;
	bool changed = false;
	const float s = _scale;
	if (_font)
		ImGui::PushFont(_font);
	const std::pair<ImGuiCol, ImVec4> colours[] = { { ImGuiCol_WindowBg, uiTheme::panel() } };
	for (const auto& [which, colour] : colours)
		ImGui::PushStyleColor(which, colour);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.f * s, 8.f * s));
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.f * s, 5.f * s));
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.f * s, 3.f * s));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.f);
	ImGui::SetNextWindowPos(ImVec2(170.f, 60.f * s), ImGuiCond_Appearing);
	if (ImGui::Begin("Decks (D closes)", &open, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize))
	{
		const int count = _station.getLayerListSize();
		const int current = _station.getCurrentLevel();
		//every deck, the top one first
		for (int deck = count - 1; deck >= 0; deck--)
		{
			isometricLevel& level = *_station.getIsoLevel(float(deck));
			char label[128];
			snprintf(label, sizeof(label), "Deck %d%s", deck, deck == count - 1 ? " (top)" : deck == 0 ? " (bottom)" : "");
			if (ImGui::Selectable(label, deck == current, 0, ImVec2(150.f * s, 0.f)) && deck != current)
			{
				_station.setCurrentLevel(deck);
				stopTool();
			}
			ImGui::SameLine();
			ImGui::TextDisabled("area %d tiles, hull %d", level.areaCount(), decks::hullCount(level));
		}
		ImGui::Separator();

		//the shown deck's area
		isometricLevel& level = *_station.getCurrentIsoLevel();
		ImGui::Text("Deck %d's area", current);
		ImGui::TextDisabled("where it can be built; its floors are the hull you see outside (O)");
		const bool growing = state == tool::grow, shrinking = state == tool::shrink;
		if (growing)
			ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.2f, 0.45f, 0.25f, 1.f));
		if (ImGui::Button("Grow it"))
			state = growing ? tool::none : tool::grow;
		if (growing)
			ImGui::PopStyleColor();
		ImGui::SameLine();
		if (shrinking)
			ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.5f, 0.2f, 0.2f, 1.f));
		if (ImGui::Button("Shrink it"))
			state = shrinking ? tool::none : tool::shrink;
		if (shrinking)
			ImGui::PopStyleColor();
		ImGui::SameLine();
		ImGui::TextDisabled(state == tool::none ? "then drag over tiles" : "drag over tiles (Esc stops)");

		//a shape: for this deck's area, or a new deck's
		std::vector<const char*> names;
		for (int i = 0; i < decks::shapeCount; i++)
			names.push_back(decks::shapeName(decks::shape(i)));
		ImGui::SetNextItemWidth(130.f * s);
		ImGui::Combo("##shape", &shapeIndex, names.data(), int(names.size()));
		ImGui::SameLine();
		int size[2] = { shapeSize.x, shapeSize.y };
		ImGui::SetNextItemWidth(110.f * s);
		if (ImGui::InputInt2("##size", size))
			shapeSize = sf::Vector2i(std::clamp(size[0], 2, int(level.getSizeW())), std::clamp(size[1], 2, int(level.getSizeH())));
		ImGui::SameLine();
		ImGui::TextDisabled("tiles");
		if (ImGui::Button("Make this deck's area that shape"))
		{
			const int kept = decks::setArea(level, decks::shapeTiles(decks::shape(shapeIndex), shapeSize, decks::areaCentre(level)));
			say(kept > 0 ? std::to_string(kept) + " tiles with something built on them stay in it too" : "its area is now that shape", kept > 0);
		}

		ImGui::Separator();
		ImGui::TextUnformatted("A new deck, its area that shape:");
		auto addDeck = [&](int _at) {
			const sf::Vector2i centre = decks::areaCentre(level);
			const int at = _station.insertNewIsoLevel(_at, level.getSizeW(), level.getSizeH(), level.getTileSize());
			decks::setArea(*_station.getIsoLevel(float(at)), decks::shapeTiles(decks::shape(shapeIndex), shapeSize, centre));
			stopTool();
			changed = true;
			say("added deck " + std::to_string(at), false);
		};
		if (ImGui::Button("Add above"))
			addDeck(current + 1);
		ImGui::SameLine();
		if (ImGui::Button("Add below"))
			addDeck(current);
		if (count > 1)
		{
			ImGui::SameLine(0.f, 24.f * s);
			if (!decks::isEmpty(level))
				ImGui::TextDisabled("(only an empty deck can be taken away)");
			else if (!confirmRemove)
			{
				if (ImGui::Button("Take this deck away"))
					confirmRemove = true;
			}
			else
			{
				if (ImGui::Button("Really take it away?"))
				{
					_station.deleteIsoLevel(float(current));
					stopTool();
					changed = true;
					confirmRemove = false;
					say("deck taken away", false);
				}
				ImGui::SameLine();
				if (ImGui::Button("Keep it"))
					confirmRemove = false;
			}
		}
		if (ImGui::GetTime() - messageTime < 5.0 && !message.empty())
			ImGui::TextColored(messageProblem ? amber : green, "%s", message.c_str());
	}
	ImGui::End();
	ImGui::PopStyleVar(4);
	ImGui::PopStyleColor(int(sizeof(colours) / sizeof(colours[0])));
	if (_font)
		ImGui::PopFont();
	return changed;
}
