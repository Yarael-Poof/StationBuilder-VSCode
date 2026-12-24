#include "guide.h"
#include "controllerGlyphs.h"
#include "padMenu.h"
#include "uiTheme.h"
#include <algorithm>
#include <imgui.h>

namespace guide
{
	const std::vector<topic>& topics()
	{
		static const std::vector<topic> all = {
			{ "Controls", {
				{ "Moving about", {
					{ "W A S D", "walk", "[ls]" },
					{ "Page Up, Page Down", "a deck up or down" },
					{ "right drag, wheel", "move the view, zoom", "[rs] [rt] [lt]" },
					{ "left click", "select a tile; on something beside this body, go to it" },
					{ "Esc", "step back: stop a tool, close a panel or a map", "[b]" },
				} },
				{ "Panels", {
					{ "", "move over the buttons and lists, and on to the next panel", "[dpad]" },
					{ "", "press what is highlighted", "[a]" },
					{ "", "straight to the next panel", "[view]" },
					{ "", "put the highlight away", "[b]" },
					{ "", "back to you, or to the ship you fly", "[rs-press]" },
					{ "", "scroll this guide", "[rs]" },
				} },
				{ "Carrying", {
					{ "1 - 5", "the hand slot in use", "[lb] [rb]" },
					{ "Tab", "the inventory" },
					{ "drag a stack", "move it, or swap it with another" },
					{ "right click a stack", "split it" },
					{ "H", "the torch", "[x]" },
					{ "", "Stand next to a container to take things out and put them in by hand." },
				} },
				{ "Views", {
					{ "P  T  L  I", "power, heat, liquid, items" },
					{ "O", "outside, the whole stack of decks; click a deck to go inside it" },
					{ "U", "under the floor" },
					{ "Insert", "the ground whole, or cut at this deck" },
					{ "N  M", "the nav map, the sector map" },
				} },
				{ "Object list and small map", {
					{ "click", "show its details", "[a]" },
					{ "double click", "take the view there; in another region, find it on the sector map", "[a] again" },
					{ "wheel on the small map", "zoom" },
					{ "", "Walking brings the view back to you." },
				} },
				{ "The game", {
					{ "Space", "pause", "[menu]" },
					{ "F1  F2  F3", "1x, 2x, 4x speed" },
					{ "F4", "this guide" },
					{ "Ctrl +, Ctrl -", "bigger or smaller panels" },
					{ "F8, Shift+F8", "screen glow, screen colour" },
					{ "F9, Shift+F9", "lighting, its settings" },
					{ "F5  F6", "read the content files and the tech tree again, list them" },
				} },
			} },
			{ "Building", {
				{ "Building", {
					{ "left click", "place the item picked in the build menu" },
					{ "R", "turn it" },
					{ "Shift+R", "change the shape of a cable, pipe or tube" },
					{ "Delete", "the bulldozer: takes the top thing off a tile" },
					{ "U", "under the floor: only cables, pipes and item tubes go there" },
				} },
				{ "Copies and blueprints", {
					{ "C", "the copy tool: drag over tiles to select them" },
					{ "Ctrl+C, Ctrl+V", "copy the selected tiles, place the copy" },
					{ "B", "the blueprints" },
					{ "left click, R", "place a copy, turn it" },
					{ "", "Each blueprint is a .toml file in the blueprints folder. Copy the file to share it." },
				} },
				{ "Decks", {
					{ "Shift+D", "the decks panel" },
					{ "", "A deck's area is where it can be built on. Grow or shrink it by dragging over tiles, or give it a shape." },
					{ "", "A deck's floors are the hull seen from outside. Only an empty deck can be taken away." },
				} },
				{ "Repairing and levelling", {
					{ "F", "the repair tool: click or drag over what is damaged" },
					{ "G", "the levelling tool: click or drag over the ground" },
					{ "Shift", "with either tool, call it off there" },
					{ "", "Repairs take their materials from storage. Levelling puts the rock it cuts into storage, and takes from there to fill." },
				} },
			} },
			{ "Flying", {
				{ "At the helm", {
					{ "E", "take the helm, next to a flight console", "[a]" },
					{ "W  S", "thrust, back", "[rt] [lt]" },
					{ "A  D", "turn; a tap turns an eighth of the way round", "[ls-sides]" },
					{ "Q  E", "slide", "[lb] [rb]" },
					{ "Esc", "let go", "[b]" },
					{ "", "With no turn key held the gyroscopes stop the spin." },
				} },
				{ "Nav map", {
					{ "N", "open or close it", "[y]" },
					{ "wheel, right drag", "zoom, move the map", "[rt] [lt] [rs]" },
					{ "left click", "pick a ship or a body", "[ls] [a]" },
					{ "right click", "send the picked ship there", "[x]" },
					{ "", "The map stays open when a ship is given an order. Closing it shows the ship on its way." },
					{ "", "> a ship   # a station   * an asteroid   x a derelict   ^ ground" },
				} },
				{ "Sector map", {
					{ "M", "open it, or go back to the nav map", "[rb] [lb]" },
					{ "left click", "pick a region", "[ls] [a]" },
					{ "", "A travelling ship flies to the edge of its region, pays its fuel there, then goes. From a planet it goes up to orbit first." },
					{ "", "* by a region: something of yours is there, so time passes in it." },
				} },
				{ "Planets", {
					{ "", "A ship that travels to a planet arrives in orbit. Land: it comes down to the landing site, and sets down on flat ground." },
					{ "", "Go to orbit: up again, from the ground or from flying over it. Both are at the helm and on the nav map." },
				} },
				{ "Parking and docking", {
					{ "", "Park here: the autopilot brings the ship to rest where it is, facing the way it points. Over a planet it lands on flat ground." },
					{ "", "Dock: the autopilot flies the ship in. It needs working thrusters." },
					{ "", "Dock now: joins at once, if the ship is close, square and slow enough." },
				} },
			} },
			{ "Views", {
				{ "Power", {
					{ "", "Tiles are coloured by voltage, cables by their current against their rating." },
				} },
				{ "Heat", {
					{ "", "Tiles are coloured by temperature. A marked edge is open to space: build a wall there to stop the leak." },
				} },
				{ "Liquid", {
					{ "", "Pipes are coloured by the liquid's temperature, and dots show it flowing. Tiles are tinted by the liquid in them: faint, there is not enough of it; red, its contents are mixed. A gas runs in the same pipes, but keeps to gas tanks, and flows however little there is." },
					{ "", "Bars are tank levels. Arrows are pumps." },
				} },
				{ "Items", {
					{ "", "Tubes light up while something moves in them. Labels give kg/s into (+) or out of (-) a container or a machine's port." },
					{ "", "Each machine shows what it is doing, with a bar for its cycle." },
				} },
				{ "Lighting settings", {
					{ "", "Ambient is the light everywhere; the views keep at least their own. The sun lights what is out in the open: terrain, roofs, hulls, and floors with no walls round them." },
					{ "", "Items' lights are set in the content files." },
				} },
				{ "Risers", {
					{ "", "Switching what a riser carries switches the whole shaft." },
				} },
			} },
		};
		return all;
	}

	void draw(bool& _open, float _scale, ImFont* _font)
	{
		if (!_open)
			return;
		const float s = _scale;
		const ImVec2 display = ImGui::GetIO().DisplaySize;
		if (_font)
			ImGui::PushFont(_font);
		ImGui::PushStyleColor(ImGuiCol_WindowBg, uiTheme::panel());
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.f * s, 8.f * s));
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.f * s, 4.f * s));
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.f * s, 3.f * s));
		ImGui::SetNextWindowPos(ImVec2(display.x * 0.5f, display.y * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
		ImGui::SetNextWindowSize(ImVec2(std::min(560.f * s, display.x - 40.f), std::min(620.f * s, display.y - 40.f)), ImGuiCond_Appearing);
		if (ImGui::Begin("Guide", &_open, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse))
		{
			if (ImGui::BeginTabBar("guideTopics"))
			{
				for (const topic& t : topics())
				{
					if (!ImGui::BeginTabItem(t.name))
						continue;
					ImGui::BeginChild("guideText");
					ImGui::SetScrollY(ImGui::GetScrollY() + padMenu::scroll());
					for (const section& part : t.sections)
					{
						//(what only a controller does is left out for the keys)
						const bool pad = padGlyphs::shown();
						if (!pad && std::all_of(part.entries.begin(), part.entries.end(), [](const entry& _e) { return *_e.pad && !*_e.keys; }))
							continue;
						ImGui::Spacing();
						ImGui::TextColored(uiTheme::bright(), "%s", part.title);
						ImGui::Separator();
						for (const entry& e : part.entries)
						{
							if (*e.pad && !*e.keys && !pad)
								continue;
							const bool glyphs = pad && *e.pad, note = !*e.keys && !glyphs;
							if (!note)
							{
								if (glyphs)
									padGlyphs::text(e.pad, padGlyphs::shownKind(), uiTheme::text(), uiTheme::bright());
								else
									ImGui::TextUnformatted(e.keys);
								ImGui::SameLine(170.f * s);
							}
							ImGui::PushStyleColor(ImGuiCol_Text, uiTheme::mid());
							ImGui::PushTextWrapPos(0.f);
							ImGui::TextUnformatted(e.text);
							ImGui::PopTextWrapPos();
							ImGui::PopStyleColor();
						}
						ImGui::Dummy(ImVec2(0.f, 4.f * s));
					}
					ImGui::EndChild();
					ImGui::EndTabItem();
				}
				ImGui::EndTabBar();
			}
		}
		ImGui::End();
		ImGui::PopStyleVar(3);
		ImGui::PopStyleColor();
		if (_font)
			ImGui::PopFont();
	}
}
