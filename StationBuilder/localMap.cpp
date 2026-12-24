#include "localMap.h"
#include "uiTheme.h"
#include "world.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace
{
	const double minRange = 40.0, maxRange = 2500.0;
	const size_t mostTiles = 4000;       //a body with more tiles than this is drawn as its outline's box
	const float symbolBelow = 5.f;       //px: a body smaller than this is drawn as a symbol

	ImU32 colour(const ImVec4& _c, float _alpha = 1.f) { return uiTheme::u32(ImVec4(_c.x, _c.y, _c.z, _c.w * _alpha)); }
	double length(vec2 _v) { return std::sqrt(_v.x * _v.x + _v.y * _v.y); }
}

namespace surroundingsOf
{
	int body(world& _world)
	{
		const player& you = _world.character;
		if (you.placed && you.vessel >= 0 && you.vessel < _world.count() && _world.at(you.vessel).region == _world.viewed().region)
			return you.vessel;
		return _world.viewedNumber();
	}

	vec2 place(world& _world)
	{
		const int on = body(_world);
		const flightSystem& f = _world.at(on).flight;
		const player& you = _world.character;
		return you.placed && you.vessel == on ? f.toArea(f.localOfTile(you.tile())) : f.position;
	}
}

float localMap::draw(world& _world, float _top, float _scale, ImFont* _font)
{
	const float s = _scale;
	const ImVec2 display = ImGui::GetIO().DisplaySize;
	const float side = std::min(width * s, display.y - 8.f * s - _top - (height - width) * s);
	if (side < 120.f)
		return 0.f;
	if (_font)
		ImGui::PushFont(_font);
	ImGui::SetNextWindowPos(ImVec2(8.f, display.y - 8.f * s), ImGuiCond_Always, ImVec2(0.f, 1.f));
	ImGui::SetNextWindowSize(ImVec2(side, side + (height - width) * s));
	ImGui::PushStyleColor(ImGuiCol_WindowBg, uiTheme::panel());
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.f * s, 8.f * s));
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.f * s, 5.f * s));
	ImGui::Begin("localMap", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
		ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoScrollWithMouse);
	const vessel& on = _world.at(surroundingsOf::body(_world));
	ImGui::TextColored(uiTheme::bright(), "%s", on.region >= 0 ? _world.regionAt(on.region).name.c_str() : "In transit");
	if (ImGui::IsWindowHovered() && ImGui::GetIO().MouseWheel != 0.f)
		range = std::clamp(range * std::pow(1.15, -double(ImGui::GetIO().MouseWheel)), minRange, maxRange);

	const ImVec2 lo = ImGui::GetCursorScreenPos();
	const float inner = side - 16.f * s;
	const ImVec2 hi(lo.x + inner, lo.y + inner), middle(lo.x + inner * 0.5f, lo.y + inner * 0.5f);
	ImDrawList* dl = ImGui::GetWindowDrawList();
	dl->AddRectFilled(lo, hi, IM_COL32(6, 5, 3, 255));
	dl->PushClipRect(lo, hi, true);
	for (int ring = 1; ring <= 3; ring++)
		dl->AddCircle(middle, inner * ring / 6.f, colour(uiTheme::faint(), 0.45f), 64);
	dl->AddLine(ImVec2(lo.x, middle.y), ImVec2(hi.x, middle.y), colour(uiTheme::faint(), 0.3f));
	dl->AddLine(ImVec2(middle.x, lo.y), ImVec2(middle.x, hi.y), colour(uiTheme::faint(), 0.3f));
	if (on.aloft())
	{
		//in orbit: the planet, and the ship over it
		const float r = inner * 0.24f, out = on.orbiting() ? inner * 0.38f : r + (inner * 0.38f - r) * float(1.0 - on.orbit.down);
		dl->AddCircleFilled(middle, r, colour(uiTheme::mid(), 0.25f), 48);
		dl->AddCircle(middle, r, colour(uiTheme::mid()), 48, 1.5f);
		dl->AddCircle(middle, inner * 0.38f, colour(uiTheme::faint()), 64);
		dl->AddCircleFilled(ImVec2(middle.x, middle.y - out), 4.f * s, colour(uiTheme::bright()), 12);
		const char* text = on.orbiting() ? "in orbit" : on.orbit.phase == orbitPhase::up ? "going up" : "coming down";
		const ImVec2 size = ImGui::CalcTextSize(text);
		dl->AddText(ImVec2(middle.x - size.x * 0.5f, middle.y - size.y * 0.5f), colour(uiTheme::text()), text);
	}
	else if (on.region >= 0)
	{
		const vec2 centre = surroundingsOf::place(_world);
		const double pixels = inner * 0.5 / range;
		auto at = [&](vec2 _area) { return ImVec2(middle.x + float((_area.x - centre.x) * pixels), middle.y + float((_area.y - centre.y) * pixels)); };
		const region& here = _world.regionAt(on.region);
		dl->AddCircle(at(here.middle), float(here.radius * pixels), colour(uiTheme::warning, 0.35f), 128, 1.5f);
		const double half = shipTuning::tileMetres * 0.5;
		for (int i : _world.bodiesIn(on.region))
		{
			vessel& v = _world.at(i);
			if (v.aloft())
				continue;
			v.flight.update();
			const flightSystem& f = v.flight;
			const ImVec2 m = at(f.position);
			const float r = float(f.radius() * pixels);
			if (m.x + r < lo.x || m.x - r > hi.x || m.y + r < lo.y || m.y - r > hi.y)
				continue;
			const ImVec4 tint = v.ship ? uiTheme::bright() : v.kind == bodyKind::station ? uiTheme::text() : uiTheme::mid();
			const std::vector<outlineCell>& tiles = f.outline();
			if (tiles.size() > mostTiles)
			{
				//a planet's surface: the square it covers
				vec2 low = tiles.front().local, high = low;
				for (size_t k = 0; k < tiles.size(); k += 97)
				{
					low.x = std::min(low.x, tiles[k].local.x); low.y = std::min(low.y, tiles[k].local.y);
					high.x = std::max(high.x, tiles[k].local.x); high.y = std::max(high.y, tiles[k].local.y);
				}
				const ImVec2 a = at(f.toArea(low)), b = at(f.toArea(vec2(high.x, low.y))), c = at(f.toArea(high)), d = at(f.toArea(vec2(low.x, high.y)));
				dl->AddQuadFilled(a, b, c, d, colour(tint, 0.15f));
				dl->AddQuad(a, b, c, d, colour(tint, 0.5f), 1.f);
			}
			else if (r >= symbolBelow * s)
				for (const outlineCell& tile : tiles)
					dl->AddQuadFilled(at(f.toArea(tile.local + vec2(-half, -half))), at(f.toArea(tile.local + vec2(half, -half))),
						at(f.toArea(tile.local + vec2(half, half))), at(f.toArea(tile.local + vec2(-half, half))), colour(tint, 0.55f));
			else if (v.ship)
			{
				const vec2 ahead = f.directionToArea(length(f.forwards()) > 0.0 ? f.forwards() : vec2(0.0, -1.0)), across(-ahead.y, ahead.x);
				auto corner = [&](double _along, double _side) {
					return ImVec2(m.x + float((ahead.x * _along + across.x * _side) * 6.0 * s), m.y + float((ahead.y * _along + across.y * _side) * 6.0 * s)); };
				dl->AddTriangleFilled(corner(1.2, 0.0), corner(-0.8, 0.7), corner(-0.8, -0.7), colour(tint));
			}
			else if (v.kind == bodyKind::asteroid)
				dl->AddCircle(m, 3.5f * s, colour(tint), 10, 1.5f);
			else
				dl->AddRect(ImVec2(m.x - 4.f * s, m.y - 4.f * s), ImVec2(m.x + 4.f * s, m.y + 4.f * s), colour(tint), 0.f, 0, 1.5f);
			if (v.ship && length(f.velocity) > 0.05)
				dl->AddLine(m, at(f.position + f.velocity * 10.0), uiTheme::u32(uiTheme::info), 1.5f);
			//the body on screen, when it isn't the one in the middle
			if (i == _world.viewedNumber() && &v != &on)
			{
				const float b = std::max(r, 7.f * s) + 3.f;
				dl->AddRect(ImVec2(m.x - b, m.y - b), ImVec2(m.x + b, m.y + b), colour(uiTheme::bright(), 0.8f));
			}
		}
		char text[32];
		std::snprintf(text, sizeof(text), range >= 1000.0 ? "%.1f km" : "%.0f m", range >= 1000.0 ? range / 1000.0 : range);
		dl->AddText(ImVec2(lo.x + 5.f * s, hi.y - ImGui::GetFontSize() - 4.f * s), colour(uiTheme::dim()), text);
		//you
		dl->AddCircleFilled(middle, 3.f * s, uiTheme::u32(uiTheme::good), 12);
		dl->AddCircle(middle, 6.5f * s, uiTheme::u32(uiTheme::good), 16, 1.5f);
	}
	else
	{
		const travelPlan& t = on.travel;
		const std::string to = "to " + _world.regionAt(std::max(t.to, 0)).name;
		const ImVec2 size = ImGui::CalcTextSize(to.c_str());
		dl->AddText(ImVec2(middle.x - size.x * 0.5f, middle.y - size.y - 4.f * s), uiTheme::u32(uiTheme::info), to.c_str());
		const float done = t.seconds > 0.0 ? float(1.0 - t.secondsLeft / t.seconds) : 0.f;
		const ImVec2 a(lo.x + inner * 0.2f, middle.y + 4.f * s), b(hi.x - inner * 0.2f, middle.y + 10.f * s);
		dl->AddRectFilled(a, ImVec2(a.x + (b.x - a.x) * std::clamp(done, 0.f, 1.f), b.y), uiTheme::u32(uiTheme::info));
		dl->AddRect(a, b, colour(uiTheme::faint()));
	}
	dl->PopClipRect();
	dl->AddRect(lo, hi, colour(uiTheme::faint()));
	ImGui::End();
	ImGui::PopStyleVar(2);
	ImGui::PopStyleColor();
	if (_font)
		ImGui::PopFont();
	return 8.f + side;
}
