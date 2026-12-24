#include "navView.h"
#include "world.h"
#include "padMenu.h"
#include "uiTheme.h"
#include "tileCatalogue.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>

namespace
{
	const double pi = 3.14159265358979323846;
	const double minPixelsPerMetre = 0.02;
	const double maxPixelsPerMetre = 40.0;
	const float pickRadius = 14.f;      //px: a click this close to a small vessel picks it
	const float symbolBelow = 7.f;      //px: a vessel smaller than this on screen is drawn as a symbol
	const double vectorSeconds = 10.0;  //the velocity line shows where it will be in this long

	ImU32 colour(const ImVec4& _c, float _alpha = 1.f) { return uiTheme::u32(ImVec4(_c.x, _c.y, _c.z, _c.w * _alpha)); }
	double length(vec2 _v) { return std::sqrt(_v.x * _v.x + _v.y * _v.y); }

	std::string metres(double _m)
	{
		char text[32];
		if (std::abs(_m) >= 10000.0)
			std::snprintf(text, sizeof(text), "%.1f km", _m / 1000.0);
		else if (std::abs(_m) >= 1000.0)
			std::snprintf(text, sizeof(text), "%.2f km", _m / 1000.0);
		else
			std::snprintf(text, sizeof(text), "%.0f m", _m);
		return text;
	}
	std::string tonnes(double _kg)
	{
		char text[32];
		std::snprintf(text, sizeof(text), _kg >= 100000.0 ? "%.0f t" : "%.1f t", _kg / 1000.0);
		return text;
	}
	std::string kilonewtons(double _n)
	{
		char text[32];
		std::snprintf(text, sizeof(text), "%.1f kN", _n / 1000.0);
		return text;
	}
	//a round grid step at least _minimum metres
	double gridStep(double _minimum)
	{
		for (double step : { 5.0, 10.0, 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0, 50000.0 })
			if (step >= _minimum)
				return step;
		return 100000.0;
	}
}

ImVec2 navMap::toScreen(vec2 _area) const
{
	const ImVec2 display = ImGui::GetIO().DisplaySize;
	return ImVec2(float(display.x * 0.5 + (_area.x - centre.x) * pixelsPerMetre), float(display.y * 0.5 + (_area.y - centre.y) * pixelsPerMetre));
}

vec2 navMap::toArea(ImVec2 _screen) const
{
	const ImVec2 display = ImGui::GetIO().DisplaySize;
	return vec2(centre.x + (_screen.x - display.x * 0.5) / pixelsPerMetre, centre.y + (_screen.y - display.y * 0.5) / pixelsPerMetre);
}

int navMap::shownRegion(world& _world)
{
	const int region = _world.viewed().region;
	picked = std::clamp(picked, 0, _world.count() - 1);
	if (_world.at(picked).region != region)
		picked = _world.viewedNumber();
	return region;
}

void navMap::fitTo(world& _world)
{
	//the region's bodies on screen, with room round them
	const int region = shownRegion(_world);
	const vec2 middle = _world.regionAt(region).middle;
	double reach = 50.0;
	for (int i : _world.bodiesIn(region))
	{
		const flightSystem& f = _world.at(i).flight;
		reach = std::max(reach, length(f.position - middle) + f.radius());
	}
	const ImVec2 display = ImGui::GetIO().DisplaySize;
	pixelsPerMetre = std::clamp(std::min(display.x, display.y) * 0.4 / reach, minPixelsPerMetre, maxPixelsPerMetre);
	centre = middle;
	fitted = true;
}

//---------------------------------------------------------------- the sector map ----------------------------------------------------------------

namespace
{
	//what a region is, for the sector map: its kind's name ("Asteroid field"), then how many bodies, or "unexplored"
	//(charted, not visited: nothing in it is made yet)
	std::string regionText(world& _world, int _region)
	{
		const region& r = _world.regionAt(_region);
		const regionKindInfo* kind = findRegionKind(r.kind);
		std::string text = kind ? kind->name : r.kind == "home" ? "the station's" : r.kind;
		if (!r.generated)
			return text + ", unexplored";
		const size_t bodies = _world.bodiesIn(_region).size();
		return text + ", " + std::to_string(bodies) + (bodies == 1 ? " body" : " bodies");
	}

	//labels kept off each other: each tries under its mark, then over it, to its right and to its left, and takes the
	//first place clear of the labels already put down (put the one that matters most down first); with none clear, under
	struct labelPlacer
	{
		std::vector<ImVec4> taken;   //x0, y0, x1, y1
		bool clear(ImVec2 _at, ImVec2 _size) const
		{
			for (const ImVec4& t : taken)
				if (_at.x < t.z && _at.x + _size.x > t.x && _at.y < t.w && _at.y + _size.y > t.y)
					return false;
			return true;
		}
		void take(ImVec2 _at, ImVec2 _size) { taken.push_back(ImVec4(_at.x, _at.y, _at.x + _size.x, _at.y + _size.y)); }
		//the top left of a label _size big, for a mark at _mark reaching _gap from its middle. *_centred: whether it went
		//under or over (centred on the mark) rather than to a side
		ImVec2 place(ImVec2 _mark, ImVec2 _size, float _gap, bool* _centred = nullptr)
		{
			const ImVec2 tries[4] = { ImVec2(_mark.x - _size.x * 0.5f, _mark.y + _gap), ImVec2(_mark.x - _size.x * 0.5f, _mark.y - _gap - _size.y),
				ImVec2(_mark.x + _gap, _mark.y - _size.y * 0.5f), ImVec2(_mark.x - _gap - _size.x, _mark.y - _size.y * 0.5f) };
			int pick = 0;
			for (int i = 0; i < 4; i++)
				if (clear(tries[i], _size))
				{
					pick = i;
					break;
				}
			take(tries[pick], _size);
			if (_centred)
				*_centred = pick < 2;
			return tries[pick];
		}
	};

	//"4:05", "1:02:30": game time
	std::string clockText(double _seconds)
	{
		const long long s = (long long)std::ceil(std::max(_seconds, 0.0));
		char text[32];
		if (s >= 3600)
			std::snprintf(text, sizeof(text), "%lld:%02lld:%02lld", s / 3600, (s / 60) % 60, s % 60);
		else
			std::snprintf(text, sizeof(text), "%lld:%02lld", s / 60, s % 60);
		return text;
	}
	//a round step at least _minimum megametres
	double sectorStep(double _minimum)
	{
		for (double step : { 1.0, 2.0, 5.0, 10.0, 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0 })
			if (step >= _minimum)
				return step;
		return 2000.0;
	}
	//the region a ship is in, or travelling from (in transit)
	int regionOfShip(world& _world, int _ship)
	{
		vessel& v = _world.at(_ship);
		return v.region >= 0 ? v.region : v.travel.from;
	}
}

bool navMap::showingSector(world& _world)
{
	return sector || _world.viewed().region < 0;
}

ImVec2 navMap::toSectorScreen(vec2 _mm) const
{
	const ImVec2 display = ImGui::GetIO().DisplaySize;
	return ImVec2(float(display.x * 0.5 + (_mm.x - sectorCentre.x) * pixelsPerMm), float(display.y * 0.5 + (_mm.y - sectorCentre.y) * pixelsPerMm));
}

void navMap::fitSector(world& _world)
{
	vec2 low(0.0, 0.0), high(0.0, 0.0);
	for (int r = 0; r < _world.regionCount(); r++)
	{
		const vec2 at = _world.regionAt(r).sector;
		low.x = std::min(low.x, at.x); low.y = std::min(low.y, at.y);
		high.x = std::max(high.x, at.x); high.y = std::max(high.y, at.y);
	}
	sectorCentre = (low + high) * 0.5;
	const ImVec2 display = ImGui::GetIO().DisplaySize;
	const double span = std::max({ high.x - low.x, high.y - low.y, 10.0 });
	pixelsPerMm = std::clamp(std::min(display.x, display.y) * 0.6 / span, 0.5, 200.0);
	sectorFitted = true;
}

void navMap::drawSector(world& _world, float _scale, ImFont* _font)
{
	if (!sectorFitted)
		fitSector(_world);
	ImDrawList* dl = ImGui::GetBackgroundDrawList();
	const ImVec2 display = ImGui::GetIO().DisplaySize;
	if (_font)
		dl->PushTextureID(_font->ContainerAtlas->TexID);
	ImFont* font = _font ? _font : ImGui::GetFont();
	const float fontSize = font->FontSize;
	dl->AddRectFilled(ImVec2(0.f, 0.f), display, IM_COL32(4, 4, 6, 255));
	//a grid in round megametres, and the scale
	const double step = sectorStep(90.0 / pixelsPerMm);
	const vec2 corner(sectorCentre.x - display.x * 0.5 / pixelsPerMm, sectorCentre.y - display.y * 0.5 / pixelsPerMm);
	for (double x = std::floor(corner.x / step) * step; toSectorScreen(vec2(x, 0.0)).x <= display.x; x += step)
		dl->AddLine(ImVec2(toSectorScreen(vec2(x, 0.0)).x, 0.f), ImVec2(toSectorScreen(vec2(x, 0.0)).x, display.y), colour(uiTheme::faint(), 0.16f));
	for (double y = std::floor(corner.y / step) * step; toSectorScreen(vec2(0.0, y)).y <= display.y; y += step)
		dl->AddLine(ImVec2(0.f, toSectorScreen(vec2(0.0, y)).y), ImVec2(display.x, toSectorScreen(vec2(0.0, y)).y), colour(uiTheme::faint(), 0.16f));
	{
		const float bar = float(step * pixelsPerMm);
		const ImVec2 at(24.f * _scale, display.y - 30.f * _scale);
		dl->AddLine(at, ImVec2(at.x + bar, at.y), colour(uiTheme::text()), 2.f);
		char text[32];
		std::snprintf(text, sizeof(text), "%.0f Mm", step);
		dl->AddText(font, fontSize, ImVec2(at.x, at.y - fontSize - 6.f), colour(uiTheme::text()), text);
	}
	//where the player is
	int youIn = -1;
	if (_world.character.placed && _world.character.vessel >= 0 && _world.character.vessel < _world.count())
		youIn = _world.at(_world.character.vessel).region;
	//ships on their way: a dashed line from where they were to where they go, and a mark for how far they have come
	for (int i = 0; i < _world.count(); i++)
	{
		vessel& v = _world.at(i);
		if (v.travel.phase == 0 || v.travel.from < 0 || v.travel.to < 0)
			continue;
		const vec2 a = _world.regionAt(v.travel.from).sector, b = _world.regionAt(v.travel.to).sector;
		const ImVec2 sa = toSectorScreen(a), sb = toSectorScreen(b);
		const float d = std::sqrt((sb.x - sa.x) * (sb.x - sa.x) + (sb.y - sa.y) * (sb.y - sa.y));
		const ImU32 c = colour(uiTheme::info, 0.8f);
		for (float s = 0.f; s < d; s += 12.f)
		{
			const float e = std::min(s + 6.f, d);
			dl->AddLine(ImVec2(sa.x + (sb.x - sa.x) * s / d, sa.y + (sb.y - sa.y) * s / d), ImVec2(sa.x + (sb.x - sa.x) * e / d, sa.y + (sb.y - sa.y) * e / d), c, 1.5f);
		}
		const double done = v.travel.phase == 2 && v.travel.seconds > 0.0 ? 1.0 - v.travel.secondsLeft / v.travel.seconds : 0.0;
		const ImVec2 at = toSectorScreen(a + (b - a) * done);
		const float r = 6.f * _scale;
		//(pointing along the line, the way it goes)
		const float ax = d > 0.f ? (sb.x - sa.x) / d : 0.f, ay = d > 0.f ? (sb.y - sa.y) / d : -1.f;
		auto corner = [&](float _along, float _across) { return ImVec2(at.x + (ax * _along - ay * _across) * r, at.y + (ay * _along + ax * _across) * r); };
		dl->AddTriangleFilled(corner(1.4f, 0.f), corner(-0.9f, 0.9f), corner(-0.9f, -0.9f), c);
		std::string label = v.name + (v.travel.phase == 2 ? "  " + clockText(v.travel.secondsLeft) : _world.planetIn(v.travel.from) ? "  to orbit" : "  to the edge");
		if (i == _world.character.vessel)
			label += "  (you)";
		dl->AddText(font, fontSize, ImVec2(at.x + r + 4.f, at.y - fontSize * 0.5f), c, label.c_str());
	}
	//the regions: a ring each, filled where something of the player's is (it ticks), the picked one bracketed; then their
	//names and what they are, kept off each other (the picked one's first)
	labelPlacer labels;
	for (int r = 0; r < _world.regionCount(); r++)
		labels.take(ImVec2(toSectorScreen(_world.regionAt(r).sector).x - 9.f * _scale, toSectorScreen(_world.regionAt(r).sector).y - 9.f * _scale),
			ImVec2(18.f * _scale, 18.f * _scale));
	std::vector<int> order;
	order.push_back(regionPick);
	for (int r = 0; r < _world.regionCount(); r++)
		if (r != regionPick)
			order.push_back(r);
	for (int r : order)
	{
		if (r < 0 || r >= _world.regionCount())
			continue;
		const region& here = _world.regionAt(r);
		const ImVec2 at = toSectorScreen(here.sector);
		const float size = 9.f * _scale;
		const bool isPicked = r == regionPick;
		const ImVec4 tint = here.active ? uiTheme::bright() : here.generated ? uiTheme::mid() : uiTheme::dim();
		if (here.active)
			dl->AddCircleFilled(at, size * 0.55f, colour(tint, 0.8f), 24);
		dl->AddCircle(at, size, colour(tint), 24, 1.5f);
		if (isPicked)
		{
			const float k = size + 6.f, a = k * 0.45f;
			for (const ImVec2 sgn : { ImVec2(-1.f, -1.f), ImVec2(1.f, -1.f), ImVec2(1.f, 1.f), ImVec2(-1.f, 1.f) })
			{
				const ImVec2 c(at.x + sgn.x * k, at.y + sgn.y * k);
				dl->AddLine(c, ImVec2(c.x - sgn.x * a, c.y), colour(uiTheme::bright()), 1.5f);
				dl->AddLine(c, ImVec2(c.x, c.y - sgn.y * a), colour(uiTheme::bright()), 1.5f);
			}
		}
		std::string label = here.name;
		if (r == youIn)
			label += "  (you)";
		const ImVec2 textSize = font->CalcTextSizeA(fontSize, FLT_MAX, 0.f, label.c_str());
		const std::string kind = regionText(_world, r);
		const ImVec2 kindSize = font->CalcTextSizeA(fontSize, FLT_MAX, 0.f, kind.c_str());
		const ImVec2 block(std::max(textSize.x, kindSize.x), fontSize * 2.f);
		bool centred = true;
		const ImVec2 top = labels.place(at, block, size + 6.f, &centred);
		//centred on the mark above or below it; to a side, lined up on the side nearer the mark
		auto lineAt = [&](float _width, float _y) {
			const float x = centred ? top.x + (block.x - _width) * 0.5f : top.x < at.x ? top.x + block.x - _width : top.x;
			return ImVec2(x, top.y + _y);
		};
		dl->AddText(font, fontSize, lineAt(textSize.x, 0.f), colour(tint), label.c_str());
		dl->AddText(font, fontSize, lineAt(kindSize.x, fontSize), colour(uiTheme::dim(), 0.8f), kind.c_str());
	}
	if (_font)
		dl->PopTextureID();
}

float navMap::drawSectorPanel(world& _world, const uiTheme::pin& _at, float _scale, ImFont* _font)
{
	const float s = _scale;
	regionPick = std::clamp(regionPick, 0, _world.regionCount() - 1);
	//the ship it sends: one of the player's (the one picked on the nav map, if it is one)
	std::vector<int> ships;
	for (int i = 0; i < _world.count(); i++)
		if (_world.at(i).ship && _world.at(i).owned)
			ships.push_back(i);
	if (std::find(ships.begin(), ships.end(), travelShip) == ships.end())
	{
		const bool pickedShip = picked >= 0 && picked < _world.count() && _world.at(picked).ship && _world.at(picked).owned;
		travelShip = pickedShip ? picked : ships.empty() ? -1 : ships.front();
	}
	if (_font)
		ImGui::PushFont(_font);
	uiTheme::pinRight(_at, s, 346.f * s);
	ImGui::PushStyleColor(ImGuiCol_WindowBg, uiTheme::panel());
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.f * s, 8.f * s));
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.f * s, 4.f * s));
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.f * s, 2.f * s));
	ImGui::Begin("sectorPanel", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
		ImGuiWindowFlags_NoFocusOnAppearing | padMenu::windowFlags() | ImGuiWindowFlags_AlwaysAutoResize);
	//the picked region
	const region& to = _world.regionAt(regionPick);
	ImGui::TextColored(uiTheme::bright(), "%s", to.name.c_str());
	closeButton();
	ImGui::TextDisabled("%s", regionText(_world, regionPick).c_str());
	ImGui::Separator();

	//the ship to send there
	if (ships.empty())
		ImGui::TextDisabled("no ships");
	else
	{
		ImGui::SetNextItemWidth(220.f * s);
		if (ImGui::BeginCombo("ship", _world.at(travelShip).name.c_str()))
		{
			for (int i : ships)
				if (ImGui::Selectable(_world.at(i).name.c_str(), i == travelShip))
					travelShip = i;
			ImGui::EndCombo();
		}
		vessel& ship = _world.at(travelShip);
		const travelPlan& t = ship.travel;
		if (t.phase == 2)
			ImGui::TextColored(uiTheme::info, "in transit to %s: %s left", _world.regionAt(t.to).name.c_str(), clockText(t.secondsLeft).c_str());
		else if (t.phase == 1)
		{
			ImGui::TextColored(uiTheme::info, _world.planetIn(t.from) ? "to %s: going up to orbit round %s" : "to %s: flying to the edge of %s", _world.regionAt(t.to).name.c_str(), _world.regionAt(t.from).name.c_str());
			if (ImGui::Button("Call it off"))
				_world.cancelTravel(ship);
		}
		else
		{
			ImGui::Text("in %s", _world.regionAt(ship.region).name.c_str());
			if (!t.note.empty())
				ImGui::TextColored(uiTheme::warning, "travel %s", t.note.c_str());
		}
	}
	ImGui::Separator();

	//going there
	if (travelShip >= 0)
	{
		vessel& ship = _world.at(travelShip);
		const world::travelQuote q = _world.quoteTravel(ship, regionPick);
		if (q.distance > 0.0)
		{
			ImGui::Text("%.1f Mm: %s in transit", q.distance, clockText(q.seconds).c_str());
			if (q.fuelKg > 0.0)
				ImGui::Text("fuel %.0f kg (it has %.0f kg)", q.fuelKg, ship.flight.status().fuelKg);
			else
				ImGui::Text("no fuel: its engines are electric");
		}
		ImGui::BeginDisabled(!q.possible || ship.travel.phase != 0);
		if (ImGui::Button("Travel here"))
		{
			std::string why;
			const bool going = _world.travelTo(ship, regionPick, &why);
			travelMessage = going ? "" : why;
			if (going)
				sent = travelShip;
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		ImGui::BeginDisabled(regionPick == ship.region);
		if (ImGui::Button("Jump here (debug, free)"))
		{
			_world.jumpTo(ship, regionPick);
			travelMessage.clear();
		}
		ImGui::EndDisabled();
		if (!q.possible && ship.travel.phase == 0 && regionPick != ship.region)
			ImGui::TextColored(uiTheme::warning, "%s", q.whyNot.c_str());
		if (!travelMessage.empty())
			ImGui::TextColored(uiTheme::warning, "%s", travelMessage.c_str());
		ImGui::Separator();
		if (ImGui::Button("Go inside the ship"))
		{
			_world.requestView(travelShip);
			goInside = true;
		}
	}
	//a region with something in it: its map
	const std::vector<int> there = _world.bodiesIn(regionPick);
	ImGui::SameLine();
	ImGui::BeginDisabled(there.empty());
	if (ImGui::Button("Its map"))
	{
		_world.requestView(there.front());
		picked = there.front();
		sector = false;
		fitted = false;
		detail = shows::byMap;
		if (!mapOpen)
			wantMap = true;
	}
	ImGui::EndDisabled();

	const float edge = uiTheme::freeEdge(_at);
	ImGui::End();
	ImGui::PopStyleVar(3);
	ImGui::PopStyleColor();
	if (_font)
		ImGui::PopFont();
	return edge;
}

bool navMap::handleSectorEvent(const sf::Event& _event, world& _world, bool _guiWantsMouse)
{
	switch (_event.type)
	{
	case sf::Event::MouseWheelScrolled:
	{
		if (_guiWantsMouse)
			return false;
		zoomAt(_world, ImVec2(float(_event.mouseWheelScroll.x), float(_event.mouseWheelScroll.y)), double(_event.mouseWheelScroll.delta));
		return true;
	}
	case sf::Event::MouseButtonPressed:
		if (_guiWantsMouse)
			return false;
		if (_event.mouseButton.button == sf::Mouse::Right)
		{
			dragging = true;
			dragLast = sf::Vector2i(_event.mouseButton.x, _event.mouseButton.y);
			return true;
		}
		if (_event.mouseButton.button == sf::Mouse::Left)
		{
			pickAt(_world, ImVec2(float(_event.mouseButton.x), float(_event.mouseButton.y)));
			return true;
		}
		return false;
	case sf::Event::MouseMoved:
		if (!dragging)
			return false;
		sectorCentre.x -= (_event.mouseMove.x - dragLast.x) / pixelsPerMm;
		sectorCentre.y -= (_event.mouseMove.y - dragLast.y) / pixelsPerMm;
		dragLast = sf::Vector2i(_event.mouseMove.x, _event.mouseMove.y);
		return true;
	case sf::Event::MouseButtonReleased:
		if (_event.mouseButton.button != sf::Mouse::Right || !dragging)
			return false;
		dragging = false;
		return true;
	default:
		return false;
	}
}

//---------------------------------------------------------------- the region's map ----------------------------------------------------------------

void navMap::draw(world& _world, float _scale, ImFont* _font)
{
	if (showingSector(_world))
	{
		drawSector(_world, _scale, _font);
		return;
	}
	const int region = shownRegion(_world);
	const std::vector<int> here = _world.bodiesIn(region);
	for (int i : here)
		_world.at(i).flight.update();
	if (!fitted)
		fitTo(_world);
	ImDrawList* dl = ImGui::GetBackgroundDrawList();
	const ImVec2 display = ImGui::GetIO().DisplaySize;
	if (_font)
		dl->PushTextureID(_font->ContainerAtlas->TexID);
	ImFont* font = _font ? _font : ImGui::GetFont();
	const float fontSize = font->FontSize;

	//the screen: dark, with a grid in round numbers of metres, and the scale
	dl->AddRectFilled(ImVec2(0.f, 0.f), display, IM_COL32(6, 5, 3, 255));
	const double step = gridStep(80.0 / pixelsPerMetre);
	const vec2 corner = toArea(ImVec2(0.f, 0.f)), far = toArea(display);
	for (double x = std::floor(corner.x / step) * step; x <= far.x; x += step)
	{
		const float sx = toScreen(vec2(x, 0.0)).x;
		dl->AddLine(ImVec2(sx, 0.f), ImVec2(sx, display.y), colour(uiTheme::faint(), std::abs(x) < 1e-6 ? 0.45f : 0.18f));
	}
	for (double y = std::floor(corner.y / step) * step; y <= far.y; y += step)
	{
		const float sy = toScreen(vec2(0.0, y)).y;
		dl->AddLine(ImVec2(0.f, sy), ImVec2(display.x, sy), colour(uiTheme::faint(), std::abs(y) < 1e-6 ? 0.45f : 0.18f));
	}
	//range rings round the region's middle, and its edge (where travel leaves from)
	const struct region& shown = _world.regionAt(region);
	const ImVec2 home = toScreen(shown.middle);
	for (int ring = 1; ring <= 4; ring++)
		dl->AddCircle(home, float(step * 2.0 * ring * pixelsPerMetre), colour(uiTheme::dim(), 0.25f), 96, 1.f);
	{
		const float edge = float(shown.radius * pixelsPerMetre);
		dl->AddCircle(home, edge, colour(uiTheme::warning, 0.35f), 192, 1.5f);
		const std::string label = "edge of " + shown.name;
		dl->AddText(font, fontSize, ImVec2(home.x - font->CalcTextSizeA(fontSize, FLT_MAX, 0.f, label.c_str()).x * 0.5f, home.y - edge - fontSize - 4.f),
			colour(uiTheme::warning, 0.6f), label.c_str());
	}
	{
		const float barPixels = float(step * pixelsPerMetre);
		const ImVec2 at(24.f * _scale, display.y - 30.f * _scale);
		dl->AddLine(at, ImVec2(at.x + barPixels, at.y), colour(uiTheme::text()), 2.f);
		dl->AddLine(at, ImVec2(at.x, at.y - 6.f), colour(uiTheme::text()), 2.f);
		dl->AddLine(ImVec2(at.x + barPixels, at.y), ImVec2(at.x + barPixels, at.y - 6.f), colour(uiTheme::text()), 2.f);
		dl->AddText(font, fontSize, ImVec2(at.x, at.y - fontSize - 6.f), colour(uiTheme::text()), metres(step).c_str());
	}

	const double T = shipTuning::tileMetres;
	//every docking point: a small open diamond on the face a ship docks against
	for (int i : here)
	{
		vessel& v = _world.at(i);
		for (const dockPoint& d : _world.docksOf(v))
		{
			const sf::Vector2i step = footprint::step(d.face);
			const ImVec2 at = toScreen(v.flight.toArea(v.flight.localOfTile(d.tile) + vec2(step.x, step.y) * (T * 0.5)));
			const float r = 4.f * _scale;
			dl->AddQuad(ImVec2(at.x, at.y - r), ImVec2(at.x + r, at.y), ImVec2(at.x, at.y + r), ImVec2(at.x - r, at.y), uiTheme::u32(uiTheme::info), 1.5f);
		}
	}
	//the bodies' names, put down once every body is drawn, kept off each other
	struct pendingLabel
	{
		std::string text;
		ImVec2 middle;
		float gap = 0.f;
		ImVec4 tint;
		bool big = false;      //drawn big: over its middle
	};
	std::vector<pendingLabel> pending;
	labelPlacer labels;
	for (int i : here)
	{
		vessel& v = _world.at(i);
		const flightSystem& f = v.flight;
		const bool isPicked = i == picked;
		//(one in orbit isn't over any place on the map: it is marked off the top of the landing site)
		const bool aloft = v.aloft();
		const ImVec2 middle = toScreen(aloft ? _world.regionAt(v.region).middle - vec2(0.0, _world.regionAt(v.region).radius * 0.4) : f.position);
		const float size = aloft ? 0.f : float(f.radius() * pixelsPerMetre);
		const ImVec4 tint = v.ship ? (isPicked ? uiTheme::bright() : uiTheme::text()) : uiTheme::mid();

		//its trail and velocity, and the autopilot's target
		if (v.ship)
		{
			for (const vec2& p : f.trail())
				dl->AddCircleFilled(toScreen(p), 1.5f, colour(uiTheme::dim(), isPicked ? 0.8f : 0.4f), 6);
			if (length(f.velocity) > 0.05)
				dl->AddLine(middle, toScreen(f.position + f.velocity * vectorSeconds), uiTheme::u32(uiTheme::info), 1.5f);
			if (!f.manual && f.order == flightOrder::dock)
			{
				//docking: the stand-off point, and the berth beyond it
				const ImU32 c = colour(uiTheme::good, isPicked ? 1.f : 0.45f);
				const ImVec2 standoff = toScreen(f.berth + f.berthOutwards * shipTuning::dockStandoff), berth = toScreen(f.berth);
				dl->AddLine(standoff, berth, c, 1.f);
				dl->AddCircle(standoff, 4.f * _scale, c, 12, 1.5f);
				dl->AddCircleFilled(berth, 3.f * _scale, c, 12);
			}
			if (!f.manual && (f.order == flightOrder::goTo || f.order == flightOrder::hold))
			{
				const ImVec2 t = toScreen(f.target);
				const float x = 6.f * _scale;
				const ImU32 c = colour(uiTheme::good, isPicked ? 1.f : 0.45f);
				dl->AddLine(ImVec2(t.x - x, t.y - x), ImVec2(t.x + x, t.y + x), c, 2.f);
				dl->AddLine(ImVec2(t.x - x, t.y + x), ImVec2(t.x + x, t.y - x), c, 2.f);
				if (isPicked && f.order == flightOrder::goTo)
				{
					//a dashed line to it
					const vec2 to = f.target - f.position;
					const double d = length(to) * pixelsPerMetre;
					for (double s = 0.0; s < d; s += 12.0)
					{
						const vec2 a = f.position + to * (s / d), b = f.position + to * (std::min(s + 6.0, d) / d);
						dl->AddLine(toScreen(a), toScreen(b), c, 1.f);
					}
				}
			}
		}

		if (size < symbolBelow)
		{
			//far off: a symbol, pointing the way it faces
			const vec2 fwd = f.directionToArea(length(f.forwards()) > 0.0 ? f.forwards() : vec2(0.0, -1.0));
			const vec2 side(-fwd.y, fwd.x);
			const float r = 7.f * _scale;
			auto at = [&](double _along, double _across) { return ImVec2(middle.x + float((fwd.x * _along + side.x * _across) * r), middle.y + float((fwd.y * _along + side.y * _across) * r)); };
			//(as the list marks them: a ship an arrow, an asteroid a ring, a derelict a crossed box, the station a box)
			if (v.ship)
				dl->AddTriangle(at(1.2, 0.0), at(-0.8, 0.7), at(-0.8, -0.7), colour(tint), 1.5f);
			else if (v.kind == bodyKind::asteroid)
				dl->AddCircle(middle, r * 0.8f, colour(tint), 12, 1.5f);
			else
			{
				dl->AddRect(ImVec2(middle.x - r, middle.y - r), ImVec2(middle.x + r, middle.y + r), colour(tint), 0.f, 0, 1.5f);
				if (v.kind == bodyKind::derelict)
				{
					dl->AddLine(ImVec2(middle.x - r, middle.y - r), ImVec2(middle.x + r, middle.y + r), colour(tint), 1.f);
					dl->AddLine(ImVec2(middle.x - r, middle.y + r), ImVec2(middle.x + r, middle.y - r), colour(tint), 1.f);
				}
			}
		}
		else
		{
			//its decks from above: each tile a square turned with it. a big body (a planet's surface: 65,000 tiles) in blocks
			//of tiles instead, a few thousand squares at most (an ImGui draw list holds at most 65,535 vertices); and only
			//the squares on screen
			const std::vector<outlineCell>& tiles = f.outline();
			int stride = 1;
			while (tiles.size() / size_t(stride * stride) > 3000)
				stride++;
			std::vector<outlineCell> blocks;
			if (stride > 1)
			{
				std::map<std::pair<int, int>, outlineCell::kind> seen;
				for (const outlineCell& c : tiles)
				{
					const std::pair<int, int> at(int(std::floor(c.local.x / (T * stride))), int(std::floor(c.local.y / (T * stride))));
					auto found = seen.find(at);
					if (found == seen.end() || int(c.what) < int(found->second))
						seen[at] = c.what;
				}
				for (const auto& [at, what] : seen)
				{
					outlineCell c;
					c.local = vec2((at.first + 0.5) * T * stride, (at.second + 0.5) * T * stride);
					c.what = what;
					blocks.push_back(c);
				}
			}
			const double half = T * stride * 0.5;
			for (const outlineCell& c : stride > 1 ? blocks : tiles)
			{
				const ImVec2 a = toScreen(f.toArea(c.local + vec2(-half, -half))), b = toScreen(f.toArea(c.local + vec2(half, -half)));
				const ImVec2 cc = toScreen(f.toArea(c.local + vec2(half, half))), d = toScreen(f.toArea(c.local + vec2(-half, half)));
				if (std::max({ a.x, b.x, cc.x, d.x }) < 0.f || std::min({ a.x, b.x, cc.x, d.x }) > display.x ||
					std::max({ a.y, b.y, cc.y, d.y }) < 0.f || std::min({ a.y, b.y, cc.y, d.y }) > display.y)
					continue;
				switch (c.what)
				{
				case outlineCell::kind::floor:
					dl->AddQuadFilled(a, b, cc, d, colour(tint, 0.28f));
					break;
				case outlineCell::kind::equipment:
					dl->AddQuadFilled(a, b, cc, d, colour(tint, 0.55f));
					break;
				case outlineCell::kind::frame:
					dl->AddQuad(a, b, cc, d, colour(tint, 0.35f), 1.f);
					break;
				case outlineCell::kind::rock:
					dl->AddQuadFilled(a, b, cc, d, colour(tint, 0.42f));
					break;
				}
			}
			//the way it faces, and the engines' flame while they fire
			if (v.ship && length(f.forwards()) > 0.0)
			{
				const vec2 fwd = f.directionToArea(f.forwards());
				dl->AddLine(middle, toScreen(f.position + fwd * (f.radius() + 6.0 / pixelsPerMetre)), colour(tint), 1.5f);
				if (f.status().throttle > 0.01)
					dl->AddLine(toScreen(f.position - fwd * f.radius() * 0.7), toScreen(f.position - fwd * (f.radius() * (0.7 + 0.6 * f.status().throttle))),
						uiTheme::u32(uiTheme::warning), 3.f);
			}
		}
		if (isPicked)
		{
			//brackets round it
			const float r = std::max(size, pickRadius * _scale) + 4.f;
			const float k = r * 0.35f;
			const ImU32 c = colour(uiTheme::bright());
			for (const ImVec2 sgn : { ImVec2(-1.f, -1.f), ImVec2(1.f, -1.f), ImVec2(1.f, 1.f), ImVec2(-1.f, 1.f) })
			{
				const ImVec2 corner(middle.x + sgn.x * r, middle.y + sgn.y * r);
				dl->AddLine(corner, ImVec2(corner.x - sgn.x * k, corner.y), c, 1.5f);
				dl->AddLine(corner, ImVec2(corner.x, corner.y - sgn.y * k), c, 1.5f);
			}
		}
		//its name, and its speed
		char label[96];
		if (aloft)
			std::snprintf(label, sizeof(label), "%s  %s", v.name.c_str(), v.orbiting() ? "in orbit" : v.orbit.phase == orbitPhase::up ? "going up" : "coming down");
		else if (v.ship)
			std::snprintf(label, sizeof(label), "%s  %.1f m/s", v.name.c_str(), length(f.velocity));
		else
			std::snprintf(label, sizeof(label), "%s", v.name.c_str());
		//under it (or beside it, clear of the others); over its middle when it is drawn big (bodies side by side on the
		//region grid would muddle them). the picked one's first
		const float reach = std::max(size, pickRadius * _scale);
		if (size < 50.f)
			labels.take(ImVec2(middle.x - reach, middle.y - reach), ImVec2(reach * 2.f, reach * 2.f));
		pendingLabel l{ label, middle, reach + 6.f, tint, size > 50.f };
		if (isPicked)
			pending.insert(pending.begin(), l);
		else
			pending.push_back(l);
	}
	for (const pendingLabel& l : pending)
	{
		const ImVec2 textSize = font->CalcTextSizeA(fontSize, FLT_MAX, 0.f, l.text.c_str());
		ImVec2 at(l.middle.x - textSize.x * 0.5f, l.middle.y - textSize.y * 0.5f);
		if (l.big)
			labels.take(at, textSize);
		else
			at = labels.place(l.middle, textSize, l.gap);
		dl->AddText(font, fontSize, at, colour(l.tint), l.text.c_str());
	}
	if (_font)
		dl->PopTextureID();
}

void navMap::pick(world& _world, int _body)
{
	if (_body < 0 || _body >= _world.count())
		return;
	const int region = _world.at(_body).region;
	elsewhere = region >= 0 && region == _world.viewed().region ? -1 : _body;
	if (elsewhere < 0)
		picked = _body;
	detail = shows::body;
}

void navMap::pickRegion(world& _world, int _region)
{
	regionPick = std::clamp(_region, 0, _world.regionCount() - 1);
	detail = shows::region;
}

void navMap::showBody(world& _world, int _body)
{
	if (_body < 0 || _body >= _world.count())
		return;
	const vessel& v = _world.at(_body);
	if (v.region >= 0 && v.region == _world.viewed().region)
	{
		sector = false;
		if (!fitted)
			fitTo(_world);
		centre = v.flight.position;
	}
	else
		showRegion(_world, v.region >= 0 ? v.region : v.travel.to);
	pick(_world, _body);
	wantMap = !mapOpen;
}

void navMap::showRegion(world& _world, int _region)
{
	if (!sectorFitted)
		fitSector(_world);
	pickRegion(_world, _region);
	sectorCentre = _world.regionAt(regionPick).sector;
	sector = true;
	wantMap = !mapOpen;
}

void navMap::opened(world& _world, bool _keepPick)
{
	mapOpen = true;
	wantMap = false;
	if (!_keepPick)
	{
		elsewhere = -1;
		picked = _world.viewedNumber();
		detail = shows::byMap;
	}
}

void navMap::toggleSector()
{
	sector = !sector;
	elsewhere = -1;
	detail = shows::byMap;
}

int navMap::pickedBody(world& _world)
{
	return detail == shows::region || (detail == shows::byMap && showingSector(_world)) ? -1 : detailBody();
}

int navMap::pickedRegion(world& _world)
{
	return detail == shows::region || (detail == shows::byMap && showingSector(_world)) ? regionPick : -1;
}

void navMap::closeButton()
{
	if (mapOpen)
		return;
	const float wide = ImGui::CalcTextSize("x").x + 2.f * ImGui::GetStyle().FramePadding.x;
	ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowContentRegionMax().x - wide));
	if (ImGui::SmallButton("x"))
		closed = true;
}

void navMap::drawButtons(world& _world)
{
	ImGui::Separator();
	if (showingSector(_world))
	{
		ImGui::BeginDisabled(_world.viewed().region < 0);
		if (ImGui::Button("Nav map"))
			toggleSector();
		ImGui::EndDisabled();
		ImGui::SameLine();
		if (ImGui::Button("New region (test)"))
			pickRegion(_world, _world.addTestRegion(std::uint32_t(_world.regionCount() * 7907 + 31)));
		return;
	}
	const int region = shownRegion(_world);
	if (ImGui::Button("Sector map"))
		toggleSector();
	ImGui::SameLine();
	if (ImGui::Button("New ship"))
	{
		vessel& made = _world.newShip();
		made.region = region;
		_world.updateActive();
		pick(_world, _world.count() - 1);
	}
	if (ImGui::Button("Add asteroid (test)"))
	{
		_world.addAsteroid(region, std::uint32_t(_world.count() * 7919 + 13));
		pick(_world, _world.count() - 1);
	}
	ImGui::SameLine();
	if (ImGui::Button("Add terrain (test)"))
	{
		_world.addTerrainPatch(region, std::uint32_t(_world.count() * 7919 + 29));
		pick(_world, _world.count() - 1);
	}
}

float navMap::drawPanel(world& _world, const uiTheme::pin& _at, float _scale, ImFont* _font)
{
	if (detail == shows::region || (detail == shows::byMap && showingSector(_world)))
		return drawSectorPanel(_world, _at, _scale, _font);
	const float s = _scale;
	const int body = std::clamp(detailBody(), 0, _world.count() - 1);
	const int region = _world.at(body).region;
	if (_font)
		ImGui::PushFont(_font);
	uiTheme::pinRight(_at, s, 346.f * s);
	ImGui::PushStyleColor(ImGuiCol_WindowBg, uiTheme::panel());
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.f * s, 8.f * s));
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.f * s, 4.f * s));
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.f * s, 2.f * s));
	ImGui::Begin("navPanel", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
		ImGuiWindowFlags_NoFocusOnAppearing | padMenu::windowFlags() | ImGuiWindowFlags_AlwaysAutoResize);

	vessel& v = _world.at(body);
	flightSystem& f = v.flight;
	const flightStatus& st = f.status();
	ImGui::TextColored(uiTheme::bright(), "%s", v.name.c_str());
	closeButton();
	if (region >= 0 && region != _world.viewed().region)
		ImGui::TextDisabled("in %s", _world.regionAt(region).name.c_str());
	if (region < 0)
	{
		//in transit: nothing to order until it is there
		ImGui::TextColored(uiTheme::info, "in transit to %s: %s left", _world.regionAt(std::max(v.travel.to, 0)).name.c_str(), clockText(v.travel.secondsLeft).c_str());
		ImGui::Text("mass %s   fuel %.0f kg", tonnes(st.mass).c_str(), st.fuelKg);
	}
	else if (!v.ship)
	{
		if (v.kind == bodyKind::asteroid)
			ImGui::TextDisabled("an asteroid");
		else if (v.kind == bodyKind::derelict)
			ImGui::TextDisabled("a derelict");
		else if (v.kind == bodyKind::surface)
			ImGui::TextDisabled(&v == _world.surfaceOf(v.region) && v.ground && v.ground->width() > 64 ? "a planet's surface" :
				"terrain");
		else
			ImGui::TextDisabled("your station");
		ImGui::Text("mass %s", tonnes(st.mass).c_str());
		sf::Vector2i place;
		int decks = 0;
		if (_world.gridPlace(v, place, decks))
			ImGui::TextDisabled("at %d,%d", place.x, place.y);
	}
	else
	{
		const double speed = length(f.velocity);
		//how far out: from the station at home, else from the region's middle (and its edge, where travel leaves from)
		const bool home = region == 0;
		const double out = length(f.position - (home ? _world.home().flight.position : _world.regionAt(region).middle));
		if (v.aloft())
			ImGui::Text("%s %s", v.orbiting() ? "in orbit round" : v.orbit.phase == orbitPhase::up ? "going up from" : "coming down to", _world.regionAt(region).name.c_str());
		else
			ImGui::Text("%.1f m/s   %s from %s", speed, metres(out).c_str(), home ? "the station" : "the middle");
		//the way it faces, as a bearing: 0 up the map, clockwise
		const vec2 facing = f.directionToArea(length(f.forwards()) > 0.0 ? f.forwards() : vec2(0.0, -1.0));
		const double bearing = std::fmod(std::atan2(facing.x, -facing.y) * 180.0 / pi + 360.0, 360.0);
		ImGui::Text("heading %03.0f deg   turning %.1f deg/s", bearing, f.spin * 180.0 / pi);
		ImGui::Text("mass %s (dry %s)", tonnes(st.mass).c_str(), tonnes(st.dryMass).c_str());
		if (std::isinf(st.deltaV))
			ImGui::Text("delta-v unlimited (electric engines)");
		else if (st.electricThrust > 0.0)
			ImGui::Text("fuel %.0f kg   delta-v %.0f m/s + electric", st.fuelKg, st.deltaV);
		else
			ImGui::Text("fuel %.0f kg   delta-v %.0f m/s", st.fuelKg, st.deltaV);
		const double m = std::max(st.mass, 1.0);
		ImGui::Text("engines %s (%.2f m/s2)", kilonewtons(st.mainThrust).c_str(), st.mainThrust / m);
		if (st.engineWatts > 0.0)
			ImGui::TextDisabled("  drawing %.1f kW at full thrust", st.engineWatts / 1000.0);
		ImGui::Text("thrusters %s (%.2f m/s2)", kilonewtons(st.thrusterThrust).c_str(), st.thrusterThrust / m);
		ImGui::Text("gyroscopes %.0f kN m", st.gyroTorque / 1000.0);
		//what is missing
		if (st.helms == 0)
			ImGui::TextColored(uiTheme::danger, "no flight console: it can't take orders");
		else if (!st.helmPowered)
			ImGui::TextColored(uiTheme::danger, "the flight console has no power");
		if (st.engines == 0)
			ImGui::TextColored(uiTheme::warning, "no main engine");
		if (st.gyroscopes == 0)
			ImGui::TextColored(uiTheme::warning, "no gyroscope: it can't turn");
		if (st.fuelKg <= 0.0 && st.needsFuel)
			ImGui::TextColored(uiTheme::warning, "no fuel");
		if (st.gyroTorque > 0.0 && std::abs(st.engineTorque) > st.gyroTorque * 0.8)
			ImGui::TextColored(uiTheme::warning, "the engines push off its middle: more turn than the gyroscopes hold");

		ImGui::Separator();
		if (!v.aloft())
			ImGui::Text("now: %s", st.state.c_str());
		if (st.throttle > 0.0 || st.thrusterUse > 0.0 || st.turning != 0.0)
			ImGui::TextDisabled("engines %.0f%%  thrusters %.0f%%  gyros %.0f%%", st.throttle * 100.0, st.thrusterUse * 100.0, std::abs(st.turning) * 100.0);
		//travelling to another region (the sector map sends it)
		if (v.travel.phase == 1)
		{
			ImGui::TextColored(uiTheme::info, _world.planetIn(region) ? "travelling to %s: going up to orbit" : "travelling to %s: flying to the edge", _world.regionAt(v.travel.to).name.c_str());
			if (ImGui::Button("Call it off"))
				_world.cancelTravel(v);
		}
		else if (!v.travel.note.empty())
			ImGui::TextColored(uiTheme::warning, "travel %s", v.travel.note.c_str());
		//a planet: up into orbit round it, or down from there
		auto orbitButton = [&]() {
			if (!_world.planetIn(region))
				return;
			ImGui::SameLine();
			if (ImGui::Button("Go to orbit"))
			{
				std::string why;
				const bool going = _world.goToOrbit(v, &why);
				parkMessage = going ? "" : why;
				if (going)
					sent = body;
			}
		};
		//parked on the region grid: held there, square, beside what else is on it (drawn with it inside)
		if (v.onGrid)
		{
			ImGui::TextColored(uiTheme::good, "parked at %d,%d, facing %03.0f deg", v.gridOffset.x, v.gridOffset.y, bearing);
			if (ImGui::Button("Leave the grid"))
				_world.leaveGrid(v);
			orbitButton();
			if (!parkMessage.empty())
				ImGui::TextColored(uiTheme::warning, "%s", parkMessage.c_str());
		}
		else if (v.aloft())
		{
			ImGui::BeginDisabled(!v.orbiting() || v.travel.phase != 0);
			if (ImGui::Button("Land"))
			{
				std::string why;
				const bool going = _world.parkHere(v, &why);
				parkMessage = going ? "" : why;
				if (going)
					sent = body;
			}
			ImGui::EndDisabled();
			if (!parkMessage.empty())
				ImGui::TextColored(uiTheme::warning, "%s", parkMessage.c_str());
		}
		else if (v.orbit.phase == orbitPhase::lift)
		{
			ImGui::TextColored(uiTheme::info, "lifting off, to orbit");
			if (v.travel.phase == 0 && ImGui::Button("Stay here"))
			{
				v.orbit = orbitPlan();
				f.holdHere();
			}
		}
		else if (v.parking)
		{
			ImGui::TextColored(uiTheme::info, "parking: coming in at %d,%d", v.parkOffset.x, v.parkOffset.y);
			if (ImGui::Button("Cancel parking"))
				f.holdHere();
		}
		else if (!(_world.linkOf(v) && _world.linkOf(v)->docked))
		{
			if (ImGui::Button(_world.surfaceOf(v.region) ? "Land here" : "Park here"))
			{
				std::string why;
				const bool going = _world.parkHere(v, &why);
				parkMessage = going ? "" : why;
				if (going)
					sent = body;
			}
			orbitButton();
			if (!parkMessage.empty() || !v.orbit.note.empty())
				ImGui::TextColored(uiTheme::warning, "%s", (parkMessage.empty() ? "can't land: " + v.orbit.note : parkMessage).c_str());
		}
		//(no flying while docked or parked: Undock or Leave first)
		ImGui::BeginDisabled(f.docked);
		bool manual = f.manual;
		if (ImGui::RadioButton("Autopilot", !manual))
			f.setManual(false);
		ImGui::SameLine();
		if (ImGui::RadioButton("Manual", manual))
			f.setManual(true);
		if (!f.manual)
		{
			if (ImGui::Button("Stop"))
				f.stopHere();
			ImGui::SameLine();
			if (ImGui::Button("Hold here"))
				f.holdHere();
			ImGui::SameLine();
			if (ImGui::Button("Drift"))
				f.order = flightOrder::none;
			float limit = float(f.maxSpeed);
			ImGui::SetNextItemWidth(160.f * s);
			if (ImGui::SliderFloat("max speed", &limit, 2.f, 200.f, "%.0f m/s"))
				f.maxSpeed = limit;
		}
		ImGui::EndDisabled();

		//docking
		ImGui::Separator();
		dockLink* link = _world.linkOf(v);
		if (v.onGrid || v.aloft())
			;   //(parked: it leaves the grid before it docks)
		else if (link && link->docked)
		{
			ImGui::TextColored(uiTheme::good, "docked at %s", link->host->name.c_str());
			//a transfer through the dock: which way, and how it goes
			auto transfer = [&](const char* _what, int& _way, double _rate, const std::string& _note, const char* _unit) {
				ImGui::PushID(_what);
				ImGui::Text("%s", _what);
				ImGui::SameLine(70.f * s);
				const std::string toHost = "to " + link->host->name;
				if (ImGui::RadioButton(toHost.c_str(), _way < 0))
					_way = -1;
				ImGui::SameLine();
				if (ImGui::RadioButton("off", _way == 0))
					_way = 0;
				ImGui::SameLine();
				if (ImGui::RadioButton("to the ship", _way > 0))
					_way = 1;
				if (_way != 0)
				{
					if (std::abs(_rate) > 1e-6)
						ImGui::TextDisabled("  %.1f %s: %s", std::abs(_rate), _unit, _note.c_str());
					else
						ImGui::TextColored(uiTheme::warning, "  %s", _note.empty() ? "nothing moving" : _note.c_str());
				}
				ImGui::PopID();
			};
			transfer("cargo", link->cargo, link->cargoRate, link->cargoNote, "kg/s");
			transfer("pipes", link->liquid, link->liquidRate, link->liquidNote, link->movesGas ? "kg/s" : "L/s");
			if (ImGui::Button("Undock"))
				_world.undock(v);
		}
		else
		{
			const std::vector<world::dockChoice> choices = _world.dockChoices(v);
			if (choices.empty())
				ImGui::TextDisabled("no docks to go to");
			else
			{
				dockPick = std::clamp(dockPick, 0, int(choices.size()) - 1);
				ImGui::SetNextItemWidth(250.f * s);
				if (ImGui::BeginCombo("##dockAt", choices[size_t(dockPick)].label.c_str()))
				{
					for (int i = 0; i < int(choices.size()); i++)
					{
						const std::string text = choices[size_t(i)].label + (choices[size_t(i)].usable ? "" : " (no)");
						if (ImGui::Selectable(text.c_str(), i == dockPick))
							dockPick = i;
					}
					ImGui::EndCombo();
				}
				const world::dockChoice& choice = choices[size_t(dockPick)];
				if (!choice.usable)
					ImGui::TextColored(uiTheme::warning, "%s", choice.whyNot.c_str());
				ImGui::BeginDisabled(!choice.usable);
				if (ImGui::Button(link ? "Docking..." : "Dock"))
				{
					std::string why;
					const bool going = _world.startDocking(v, choice.dock, &why);
					dockMessage = going ? "" : why;
					if (going)
						sent = body;
				}
				ImGui::SameLine();
				if (ImGui::Button("Dock now"))
				{
					std::string why;
					dockMessage = _world.dockNow(v, choice.dock, &why) ? "" : why;
				}
				ImGui::EndDisabled();
				if (link)
				{
					ImGui::SameLine();
					if (ImGui::Button("Cancel"))
						_world.undock(v);
				}
				if (!dockMessage.empty())
					ImGui::TextColored(uiTheme::warning, "%s", dockMessage.c_str());
			}
		}
	}
	ImGui::Separator();
	if (ImGui::Button(v.ship ? "Go inside the ship" : v.kind == bodyKind::asteroid ? "Go to the asteroid" : v.kind == bodyKind::derelict ? "Go to the derelict" : v.kind == bodyKind::surface ? "Go to the terrain" : "Go inside the station"))
	{
		_world.requestView(body);
		goInside = true;
	}
	//terrain: walk on it (the player is put on its surface, its deck follows the height)
	if (v.kind == bodyKind::surface && v.ground)
	{
		ImGui::SameLine();
		if (ImGui::Button("Walk on it"))
		{
			_world.requestView(body);
			walkOn = body;
			goInside = true;
		}
	}
	ImGui::SameLine();
	if (ImGui::Button(mapOpen && !showingSector(_world) && region == _world.viewed().region ? "Centre" : "Show on the map"))
		showBody(_world, body);

	const float edge = uiTheme::freeEdge(_at);
	ImGui::End();
	ImGui::PopStyleVar(3);
	ImGui::PopStyleColor();
	if (_font)
		ImGui::PopFont();
	return edge;
}

bool navMap::handleEvent(const sf::Event& _event, world& _world, bool _guiWantsMouse)
{
	if (showingSector(_world))
		return handleSectorEvent(_event, _world, _guiWantsMouse);
	switch (_event.type)
	{
	case sf::Event::MouseWheelScrolled:
	{
		if (_guiWantsMouse)
			return false;
		zoomAt(_world, ImVec2(float(_event.mouseWheelScroll.x), float(_event.mouseWheelScroll.y)), double(_event.mouseWheelScroll.delta));
		return true;
	}
	case sf::Event::MouseButtonPressed:
		if (_guiWantsMouse)
			return false;
		if (_event.mouseButton.button == sf::Mouse::Right)
		{
			dragging = true;
			dragMoved = false;
			dragStart = dragLast = sf::Vector2i(_event.mouseButton.x, _event.mouseButton.y);
			return true;
		}
		if (_event.mouseButton.button == sf::Mouse::Left)
		{
			pickAt(_world, ImVec2(float(_event.mouseButton.x), float(_event.mouseButton.y)));
			return true;
		}
		return false;
	case sf::Event::MouseMoved:
		if (!dragging)
			return false;
		{
			const sf::Vector2i at(_event.mouseMove.x, _event.mouseMove.y);
			centre.x -= (at.x - dragLast.x) / pixelsPerMetre;
			centre.y -= (at.y - dragLast.y) / pixelsPerMetre;
			dragLast = at;
			if (std::abs(at.x - dragStart.x) + std::abs(at.y - dragStart.y) > 5)
				dragMoved = true;
		}
		return true;
	case sf::Event::MouseButtonReleased:
		if (_event.mouseButton.button != sf::Mouse::Right || !dragging)
			return false;
		dragging = false;
		if (!dragMoved && !_guiWantsMouse)
			sendTo(_world, ImVec2(float(_event.mouseButton.x), float(_event.mouseButton.y)));   //a right click
		return true;
	default:
		return false;
	}
}

void navMap::zoomAt(world& _world, ImVec2 _at, double _notches)
{
	//the point under it stays put
	if (showingSector(_world))
	{
		const ImVec2 display = ImGui::GetIO().DisplaySize;
		auto under = [&]() { return vec2(sectorCentre.x + (_at.x - display.x * 0.5) / pixelsPerMm, sectorCentre.y + (_at.y - display.y * 0.5) / pixelsPerMm); };
		const vec2 before = under();
		pixelsPerMm = std::clamp(pixelsPerMm * std::pow(1.15, _notches), 0.5, 200.0);
		sectorCentre += before - under();
		return;
	}
	const vec2 before = toArea(_at);
	pixelsPerMetre = std::clamp(pixelsPerMetre * std::pow(1.15, _notches), minPixelsPerMetre, maxPixelsPerMetre);
	centre += before - toArea(_at);
}

void navMap::pickAt(world& _world, ImVec2 _at)
{
	auto away = [&](ImVec2 _p) { return std::sqrt((_p.x - _at.x) * (_p.x - _at.x) + (_p.y - _at.y) * (_p.y - _at.y)); };
	if (showingSector(_world))
	{
		//the region there (or nearest it, within a little)
		float best = 24.f;
		for (int r = 0; r < _world.regionCount(); r++)
			if (const float d = away(toSectorScreen(_world.regionAt(r).sector)); d < best)
			{
				best = d;
				regionPick = r;
				detail = shows::byMap;
			}
		return;
	}
	//the vessel there (or nearest it, within a little of a small one)
	int best = -1;
	float bestDistance = 1e9f;
	for (int i : _world.bodiesIn(shownRegion(_world)))
	{
		const flightSystem& f = _world.at(i).flight;
		const float d = away(toScreen(f.position));
		const float reach = std::max(float(f.radius() * pixelsPerMetre), pickRadius);
		if (d <= reach && d < bestDistance)
		{
			best = i;
			bestDistance = d;
		}
	}
	if (best >= 0)
	{
		picked = best;
		elsewhere = -1;
		detail = shows::byMap;
	}
}

void navMap::sendTo(world& _world, ImVec2 _at)
{
	if (showingSector(_world) || elsewhere >= 0 || picked < 0 || picked >= _world.count() || !_world.at(picked).ship || _world.at(picked).flight.docked)
		return;
	_world.at(picked).flight.goTo(toArea(_at));
	sent = picked;
}

void navMap::usePad(world& _world, const gamepad& _pad, double _seconds, bool _picks)
{
	const ImVec2 display = ImGui::GetIO().DisplaySize;
	if (pointer.x < 0.f)
		pointer = ImVec2(display.x * 0.5f, display.y * 0.5f);
	const padState& now = _pad.now();
	//a small push goes slowly, to point at small things
	const float most = display.y * float(_seconds);
	const float push = std::sqrt(now.leftX * now.leftX + now.leftY * now.leftY);
	pointer.x = std::clamp(pointer.x + now.leftX * push * most, 0.f, display.x);
	pointer.y = std::clamp(pointer.y + now.leftY * push * most, 0.f, display.y);
	const bool regions = showingSector(_world);
	(regions ? sectorCentre : centre) += vec2(now.rightX, now.rightY) * double(most) / (regions ? pixelsPerMm : pixelsPerMetre);
	if (now.rightTrigger != now.leftTrigger)
		zoomAt(_world, pointer, double(now.rightTrigger - now.leftTrigger) * 10.0 * _seconds);
	if (_pad.pressed(padButton::lb))
		sector = false;
	else if (_pad.pressed(padButton::rb))
		sector = true;
	else if (_picks && _pad.pressed(padButton::a))
		pickAt(_world, pointer);
	else if (_pad.pressed(padButton::x))
		sendTo(_world, pointer);
}

void navMap::drawPointer() const
{
	if (pointer.x < 0.f)
		return;
	ImDrawList& list = *ImGui::GetForegroundDrawList();
	const ImU32 colour = uiTheme::u32(uiTheme::bright());
	for (const float way : { -1.f, 1.f })
	{
		list.AddLine(ImVec2(pointer.x + way * 5.f, pointer.y), ImVec2(pointer.x + way * 16.f, pointer.y), colour, 2.f);
		list.AddLine(ImVec2(pointer.x, pointer.y + way * 5.f), ImVec2(pointer.x, pointer.y + way * 16.f), colour, 2.f);
	}
}

bool navMap::isFlyingKey(sf::Keyboard::Key _key) const
{
	return _key == sf::Keyboard::W || _key == sf::Keyboard::A || _key == sf::Keyboard::S || _key == sf::Keyboard::D ||
		_key == sf::Keyboard::Q || _key == sf::Keyboard::E;
}

void navMap::readControls(world& _world, bool _keysFree)
{
	if (elsewhere >= 0)
		return;
	if (picked < 0 || picked >= _world.count())
		return;
	flightSystem& f = _world.at(picked).flight;
	if (!f.manual)
		return;
	manualControls c;
	if (_keysFree)
	{
		auto down = [](sf::Keyboard::Key _key) { return sf::Keyboard::isKeyPressed(_key) ? 1.0 : 0.0; };
		c.thrust = down(sf::Keyboard::W);
		c.back = down(sf::Keyboard::S);
		c.turn = down(sf::Keyboard::D) - down(sf::Keyboard::A);
		c.slide = down(sf::Keyboard::E) - down(sf::Keyboard::Q);
	}
	f.controls = c;
}
