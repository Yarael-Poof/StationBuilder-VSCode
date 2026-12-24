#include "objectList.h"
#include "localMap.h"
#include "padMenu.h"
#include "uiTheme.h"
#include "world.h"
#include <algorithm>
#include <iterator>
#include <cmath>
#include <cstdio>
#include <string>

namespace
{
	const double reorderSeconds = 2.0;
	const char* const tabNames[] = { "Here", "Ships", "Stations", "Asteroids", "Sites", "Systems" };

	double distance(vec2 _a, vec2 _b) { return std::sqrt((_a.x - _b.x) * (_a.x - _b.x) + (_a.y - _b.y) * (_a.y - _b.y)); }

	std::string metres(double _m)
	{
		char text[32];
		std::snprintf(text, sizeof(text), _m >= 1000.0 ? "%.2f km" : "%.0f m", _m >= 1000.0 ? _m / 1000.0 : _m);
		return text;
	}

	//> ships, # stations, * asteroids, x derelicts, ^ ground (the guide says so)
	const char* mark(const vessel& _v)
	{
		return _v.kind == bodyKind::ship ? ">" : _v.kind == bodyKind::asteroid ? "*" : _v.kind == bodyKind::derelict ? "x" : _v.kind == bodyKind::surface ? "^" : "#";
	}

	bool belongs(const vessel& _v, objectList::tab _tab, int _region)
	{
		switch (_tab)
		{
		case objectList::tab::here: return _v.region == _region && _region >= 0;
		case objectList::tab::ships: return _v.ship && _v.owned;
		case objectList::tab::stations: return _v.kind == bodyKind::station;
		case objectList::tab::asteroids: return _v.kind == bodyKind::asteroid;
		case objectList::tab::sites: return _v.kind == bodyKind::surface || _v.kind == bodyKind::derelict;
		default: return false;
		}
	}

	//where a body is, for the right of its row
	std::string whereabouts(world& _world, int _body, int _on, vec2 _from)
	{
		const vessel& v = _world.at(_body);
		if (v.region < 0)
			return "to " + _world.regionAt(std::max(v.travel.to, 0)).name;
		if (v.region != _world.at(_on).region)
			return _world.regionAt(v.region).name;
		if (_body == _on)
			return _world.character.placed && _world.character.vessel == _on ? "you are here" : "in view";
		const std::string far = metres(distance(v.flight.position, _from));
		if (!v.ship)
			return _world.at(_on).aloft() ? "below" : far;
		if (v.aloft())
			return v.orbiting() ? "in orbit" : v.orbit.phase == orbitPhase::up ? "going up" : "coming down";
		return (v.flight.docked ? "docked, " : v.onGrid ? _world.surfaceOf(v.region) ? "landed, " : "parked, " : "flying, ") + far;
	}

	//one row: _left, and _right at its end. true if clicked; *_opened if double clicked
	bool row(int _id, const std::string& _left, const std::string& _right, bool _lit, bool _dim, bool* _opened)
	{
		ImGui::PushID(_id);
		const ImVec2 at = ImGui::GetCursorScreenPos();
		const float wide = ImGui::GetContentRegionAvail().x;
		const bool clicked = ImGui::Selectable("##row", _lit, ImGuiSelectableFlags_AllowDoubleClick);
		//(a controller has no double click: pressed again, once it is picked)
		*_opened = clicked && (padMenu::active() ? _lit : ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left));
		const ImU32 colour = uiTheme::u32(_dim && !_lit ? uiTheme::dim() : uiTheme::text());
		const float pad = ImGui::GetFontSize() * 0.25f;
		const float rightWide = ImGui::CalcTextSize(_right.c_str()).x;
		ImDrawList* dl = ImGui::GetWindowDrawList();
		//(a long name is cut short of what is at the end)
		dl->PushClipRect(at, ImVec2(at.x + wide - rightWide - pad * 3.f, at.y + ImGui::GetTextLineHeightWithSpacing()), true);
		dl->AddText(ImVec2(at.x + pad, at.y), colour, _left.c_str());
		dl->PopClipRect();
		dl->AddText(ImVec2(at.x + wide - rightWide - pad, at.y), colour, _right.c_str());
		ImGui::PopID();
		return clicked;
	}
}

std::vector<int> objectList::rowsOf(world& _world, tab _tab)
{
	const int on = surroundingsOf::body(_world);
	const int region = _world.at(on).region;
	const vec2 from = surroundingsOf::place(_world);
	std::vector<int> rows;
	for (int i = 0; i < _world.count(); i++)
		if (belongs(_world.at(i), _tab, region))
			rows.push_back(i);
	std::stable_sort(rows.begin(), rows.end(), [&](int _a, int _b) {
		const vessel& a = _world.at(_a);
		const vessel& b = _world.at(_b);
		const bool aHere = a.region == region && region >= 0, bHere = b.region == region && region >= 0;
		if (aHere != bHere)
			return aHere;
		if (!aHere)
			return a.region < b.region;
		if ((_a == on) != (_b == on))
			return _a == on;
		return distance(a.flight.position, from) < distance(b.flight.position, from);
	});
	return rows;
}

objectList::result objectList::draw(world& _world, float _top, float _bottom, float _scale, ImFont* _font, int _body, int _region,
	const std::function<void()>& _footer, int _footerLines)
{
	result done;
	const float s = _scale;
	const ImVec2 display = ImGui::GetIO().DisplaySize;
	if (_font)
		ImGui::PushFont(_font);
	ImGui::SetNextWindowPos(ImVec2(display.x - 8.f * s, _top), ImGuiCond_Always, ImVec2(1.f, 0.f));
	ImGui::SetNextWindowSize(ImVec2(width * s, std::max(_bottom - _top, 60.f * s)));
	ImGui::PushStyleColor(ImGuiCol_WindowBg, uiTheme::panel());
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.f * s, 8.f * s));
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.f * s, 5.f * s));
	ImGui::PushStyleVar(ImGuiStyleVar_ItemInnerSpacing, ImVec2(3.f * s, 3.f * s));
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(5.f * s, 2.f * s));
	ImGui::Begin("objects", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
		ImGuiWindowFlags_NoFocusOnAppearing | padMenu::windowFlags());
	if (ImGui::BeginTabBar("objectTabs"))
	{
		for (int t = 0; t < int(std::size(tabNames)); t++)
			if (ImGui::BeginTabItem(tabNames[t], nullptr, wanted == t ? ImGuiTabItemFlags_SetSelected : 0))
			{
				if (wanted < 0 || wanted == t)
					open = tab(t);
				ImGui::EndTabItem();
			}
		wanted = -1;
		ImGui::EndTabBar();
	}
	const float footer = _footer ? float(_footerLines) * (ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y) + ImGui::GetStyle().ItemSpacing.y + 1.f : 0.f;
	ImGui::BeginChild("rows", ImVec2(0.f, -footer - (footer > 0.f ? 0.f : 1.f)), ImGuiChildFlags_NavFlattened);
	if (open == tab::systems)
	{
		const int here = _world.at(surroundingsOf::body(_world)).region;
		for (int r = 0; r < _world.regionCount(); r++)
		{
			const region& there = _world.regionAt(r);
			char far[32];
			std::snprintf(far, sizeof(far), "%.0f Mm", here >= 0 ? _world.distanceBetween(here, r) : 0.0);
			const std::string right = r == here ? "you are here" : (there.generated ? "" : "unexplored, ") + std::string(here >= 0 ? far : there.generated ? "explored" : "");
			bool opened = false;
			if (row(r, (there.active ? "* " : "  ") + there.name, right, r == _region, !there.generated, &opened))
				(opened ? done.openedRegion : done.pickedRegion) = r;
		}
	}
	else
	{
		const std::vector<int> now = rowsOf(_world, open);
		const double time = ImGui::GetTime();
		if (orderedTab != open || now.size() != order.size() || !std::is_permutation(now.begin(), now.end(), order.begin()) ||
			(!hovered && time - orderedAt > reorderSeconds))
		{
			order = now;
			orderedTab = open;
			orderedAt = time;
		}
		const int on = surroundingsOf::body(_world);
		const vec2 from = surroundingsOf::place(_world);
		for (int i : order)
		{
			const vessel& v = _world.at(i);
			bool opened = false;
			if (row(i, std::string(mark(v)) + " " + v.name, whereabouts(_world, i, on, from), i == _body, v.region != _world.at(on).region || v.region < 0, &opened))
				(opened ? done.opened : done.picked) = i;
		}
		if (order.empty())
			ImGui::TextDisabled("none");
	}
	hovered = ImGui::IsWindowHovered();
	ImGui::EndChild();
	if (_footer)
		_footer();
	ImGui::End();
	ImGui::PopStyleVar(4);
	ImGui::PopStyleColor();
	if (_font)
		ImGui::PopFont();
	return done;
}
