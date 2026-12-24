#include "exteriorView.h"
#include "station.h"
#include "terrain.h"
#include "tileCatalogue.h"
#include <imgui.h>
#include "uiTheme.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <string>

namespace
{
	//what is outside on a tile with no floor: a frame or a block of rock (an asteroid's), then what is on it or mounted
	//there (a big machine once)
	template <typename F>
	void forEachOutside(isometricLevel& _level, sf::Vector2i _tile, F&& _visit)
	{
		const tile& t = _level.levelTiles[_level.coords2TileIndex(_tile.x, _tile.y)];
		if (t.hasFloor())
			return;
		t.forEachObject([&](tileObject* _o) {
			if (_o->type && ((_o->type->layer == tileLayer::fixture && !_o->isPart()) || _o->type->frame || _o->type->solid))
				_visit(_o);
		});
	}
}

namespace exteriorView
{
	float drop(int _decksBelow)
	{
		return float(_decksBelow) * deckHeight;
	}

	std::vector<stackDeck> stackOf(vessel& _here, int _shown, const std::vector<besideVessel>& _beside, bool _whole, bool _roofs)
	{
		std::vector<stackDeck> stack;
		const auto deckPart = stackDeck::part::deck;
		stack.push_back({ &_here, _shown, sf::Vector2i(), 0, _here.ground != nullptr, deckPart });
		if (_whole)
			for (int k = 0; k < _here.layout.getLayerListSize(); k++)
				if (k != _shown && !_here.layout.getIsoLevel(float(k))->builtTiles().empty())
					stack.push_back({ &_here, k, sf::Vector2i(), _shown - k, false, deckPart });
		int grids = 1;
		for (const besideVessel& b : _beside)
		{
			const int decks = b.other->layout.getLayerListSize();
			const int level = _shown - b.deckOffset;
			const size_t first = stack.size();
			if (!_whole)
			{
				if (level >= 0 && level < decks)
					stack.push_back({ b.other, level, b.offset, 0, b.other->ground != nullptr, deckPart, nullptr, b.nudge });
			}
			else
			{
				//its terrain goes with the deck level with the shown one, or its nearest to that
				const int carries = b.other->ground && decks > 0 ? std::clamp(level, 0, decks - 1) : -1;
				for (int k = 0; k < decks; k++)
					if (k == carries || !b.other->layout.getIsoLevel(float(k))->builtTiles().empty())
						stack.push_back({ b.other, k, b.offset, level - k, k == carries, deckPart, nullptr, b.nudge });
			}
			if (!b.apart)
				continue;
			//(the bodies square to the region's grid share that one; each turned ship has its own)
			const int grid = b.heading == 0 ? 1 : ++grids;
			for (size_t i = first; i < stack.size(); i++)
			{
				stackDeck& s = stack[i];
				s.apart = true;
				s.corner = b.corner;
				s.turn = b.turn;
				s.grid = grid;
				s.offset = b.heading == 0 ? b.gridOffset : sf::Vector2i();
			}
		}
		for (stackDeck& s : stack)
		{
			s.level = s.body->layout.getIsoLevel(float(s.deck));
			s.cut = !_roofs;
			if (!s.apart)
				s.corner = vec2(s.offset);
		}
		if (_roofs)
			for (size_t i = 0, decks = stack.size(); i < decks; i++)
			{
				const stackDeck under = stack[i];
				if (!under.body->art)
					continue;
				under.body->roofs.update(under.body->layout, *under.body->art, under.body->ground != nullptr);
				roofing::deckRoof& roof = under.body->roofs.of(under.deck);
				auto add = [&](stackDeck::part _what, int _below, isometricLevel& _level) {
					stackDeck s = under;
					s.offset += roof.at;
					s.corner += turning::turnedPlace(vec2(roof.at.x, roof.at.y), s.turn);
					s.below = _below;
					s.ground = false;
					s.what = _what;
					s.level = &_level;
					s.cut = false;
					stack.push_back(s);
				};
				if (roof.anyPlates)
					add(stackDeck::part::roof, under.below - 1, roof.plates);
				if (roof.anyEdges)
					add(stackDeck::part::edges, under.below, roof.edges);
			}
		//(level with each other: a roof under what stands on it, the shown deck before those beside it, then the edges)
		std::stable_sort(stack.begin(), stack.end(), [](const stackDeck& _a, const stackDeck& _b) {
			return _a.below != _b.below ? _a.below > _b.below : _a.what < _b.what;
		});
		return stack;
	}

	std::vector<lighting::deck> toDraw(vessel& _here, int _shown, const std::vector<stackDeck>& _stack, bool _whole, bool _uncut)
	{
		std::vector<lighting::deck> decks;
		isometricLevel& shown = *_here.layout.getIsoLevel(float(_shown));
		for (const stackDeck& s : _stack)
		{
			isometricLevel* level = s.level;
			level->cutLow(s.cut);
			const bool isDeck = s.what == stackDeck::part::deck;
			const bool own = isDeck && s.body == &_here && s.deck == _shown;
			lighting::deck d;
			d.level = level;
			d.levelIndex = isDeck ? s.deck : -1;   //(a roof: nothing of its deck's is on it)
			d.offset = s.offset;
			d.roof = !isDeck;
			d.roofed = isDeck && !s.cut;
			d.noHull = s.cut && s.below < 0;
			d.of = &s.body->layout;
			d.lift = -float(s.below) * deckHeight;
			d.grid = s.grid;
			if (!own)
			{
				//(to the nearest pixel: on a turned deck tiles aren't whole pixels apart)
				const sf::Vector2f by = shown.tileCentreWorld(sf::Vector2f(s.corner + turning::turnedPlace(vec2(1.0, 1.0), s.turn))) - level->tileCentreWorld(sf::Vector2f(1.f, 1.f));
				d.moved.translate(std::round(by.x + s.nudge.x), std::round(by.y + s.nudge.y) + drop(s.below));
			}
			//(on terrain never the blank tiles: the ground is there)
			d.builtOnly = !own || _whole || _here.ground != nullptr;
			d.power = isDeck ? &s.body->power : nullptr;
			d.machines = isDeck ? &s.body->machines : nullptr;
			if (s.ground && s.body->ground)
			{
				s.body->groundMesh.update(*s.body->ground, *level, s.deck, _uncut);
				d.ground = &s.body->groundMesh;
			}
			//(the shown deck's colours are the tools' and the power's; the others may have old ones)
			if (!own)
				for (const int i : level->builtTiles())
					level->levelTiles[size_t(i)].forEachObject([](tileObject* _o) { _o->setColor(sf::Color::White); });
			decks.push_back(d);
		}
		return decks;
	}

	hit pick(vessel& _here, int _shown, const std::vector<stackDeck>& _stack, sf::Vector2f _mouseWorld)
	{
		const isometricLevel& shown = *_here.layout.getIsoLevel(float(_shown));
		for (int i = int(_stack.size()) - 1; i >= 0; i--)
		{
			const stackDeck& s = _stack[size_t(i)];
			if (s.what == stackDeck::part::edges)
				continue;
			const isometricLevel& level = *s.level;
			const sf::Vector2f on = _mouseWorld - sf::Vector2f(0.f, drop(s.below));
			//(turned from it: by its own tiles, from where its first one is)
			const sf::Vector2i at = s.apart ? level.tileAtWorld(on + level.tileCentreWorld(sf::Vector2f(1.f, 1.f)) -
				shown.tileCentreWorld(sf::Vector2f(s.corner + turning::turnedPlace(vec2(1.0, 1.0), s.turn)))) : shown.tileAtWorld(on) - s.offset;
			if (level.isInLevel(at) && level.inArea(at) && level.levelTiles[size_t(level.coords2TileIndex(at.x, at.y))].hasAnything())
			{
				if (s.what == stackDeck::part::deck)
					return { s, at };
				//a roof: the tile under it, on its deck
				const sf::Vector2i on = at + s.body->roofs.of(s.deck).at;
				stackDeck under = s;
				under.offset = s.offset - s.body->roofs.of(s.deck).at;
				under.corner = s.corner - turning::turnedPlace(vec2(s.body->roofs.of(s.deck).at), s.turn);
				under.below++;
				under.what = stackDeck::part::deck;
				under.level = s.body->layout.getIsoLevel(float(s.deck));
				return { under, on };
			}
		}
		return {};
	}

	bool outInSpace(vessel& _body, int _deck, sf::Vector2i _tile)
	{
		if (_body.ground || _deck < 0 || _deck >= _body.layout.getLayerListSize())
			return false;
		if (_body.layout.getIsoLevel(float(_deck))->hasFloor(_tile))
			return false;
		return _deck + 1 >= _body.layout.getLayerListSize() || !_body.layout.getIsoLevel(float(_deck + 1))->hasFloor(_tile);
	}

	float drawLegend(station& _station, const stackDeck* _hovered, const uiTheme::pin& _at, float _scale, ImFont* _font)
	{
		const float s = _scale;
		const ImVec2 display = ImGui::GetIO().DisplaySize;
		//the station's numbers: hull tiles, open edges, what is outside (by name)
		int hull = 0, open = 0, frames = 0;
		std::map<std::string, int> outside;
		for (int deck = 0; deck < _station.getLayerListSize(); deck++)
		{
			isometricLevel& level = *_station.getIsoLevel(float(deck));
			for (int y = 1; y <= int(level.getSizeH()); y++)
				for (int x = 1; x <= int(level.getSizeW()); x++)
				{
					const sf::Vector2i at(x, y);
					if (!level.hasFloor(at))
					{
						//what is mounted outside (not the frames, nor the cables, pipes and tubes along them)
						forEachOutside(level, at, [&](const tileObject* _o) {
							if (_o->type->outside)
								outside[_o->type->name]++;
							else if (_o->type->frame)
								frames++;
						});
						continue;
					}
					hull++;
					for (int side = 0; side < 4; side++)
						open += !level.hasFloor(at + footprint::step(side)) && !wallOnSide(level, at, side);
				}
		}
		if (_font)
			ImGui::PushFont(_font);
		uiTheme::pinRight(_at, s);
		ImGui::PushStyleColor(ImGuiCol_WindowBg, uiTheme::panel());
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.f * s, 8.f * s));
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.f * s, 4.f * s));
		ImGui::Begin("exteriorLegend", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
			ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_AlwaysAutoResize);
		ImGui::TextUnformatted("EXTERIOR VIEW");
		ImGui::Separator();
		ImGui::Text("%d decks, %d hull tiles", _station.getLayerListSize(), hull);
		if (frames > 0)
			ImGui::Text("%d frame tiles", frames);
		if (open > 0)
			ImGui::TextColored(ImVec4(1.f, 0.4f, 0.4f, 1.f), "%d edges open to space (no wall)", open);
		if (outside.empty())
			ImGui::TextDisabled("nothing mounted outside");
		for (const auto& [name, count] : outside)
			ImGui::Text("%d x %s", count, name.c_str());
		if (_hovered)
		{
			isometricLevel& level = *_hovered->body->layout.getIsoLevel(float(_hovered->deck));
			int floors = 0;
			for (const tile& t : level.levelTiles)
				floors += t.hasFloor();
			ImGui::Separator();
			ImGui::Text("%s, deck %d: %d hull tiles", _hovered->body->name.c_str(), _hovered->deck, floors);
		}
		const float edge = uiTheme::freeEdge(_at);
		ImGui::End();
		ImGui::PopStyleVar(2);
		ImGui::PopStyleColor();
		if (_font)
			ImGui::PopFont();
		return edge;
	}
}
