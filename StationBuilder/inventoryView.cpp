#define IMGUI_DEFINE_MATH_OPERATORS
#include <imgui.h>
#include "inventoryView.h"
#include "player.h"
#include "tileCatalogue.h"
#include "uiTheme.h"
#include <algorithm>
#include <cstdio>
#include <string>

namespace
{
	const char* const payloadType = "INVENTORY_SLOT";
	const float slotSize = 64.f;     //px at scale 1
	const float slotGap = 4.f;
	const float rightColumn = 362.f;  //px at scale 1: the hotbar and the tile panel's column, and a gap

	//the longest start of _text that fits in _width
	std::string fitted(const std::string& _text, float _width)
	{
		std::string t = _text;
		while (!t.empty() && ImGui::CalcTextSize(t.c_str()).x > _width)
			t.pop_back();
		return t;
	}

	std::string kgText(double _kg)
	{
		char text[32];
		snprintf(text, sizeof(text), _kg >= 9.95 ? "%.0f kg" : "%.1f kg", _kg);
		return text;
	}

	std::string nameOf(const std::string& _material)
	{
		const materialInfo* m = findMaterial(_material);
		return m ? m->name : _material;
	}

	//one slot at the cursor: a block of its solid's colour, its name and kg, and a bar for how full it is; _corner (the
	//hotbar's key) in its corner, lit if it is in hand. dragged from, dropped on, right click splits. true if clicked
	bool slotBox(inventory& _carried, int _index, float _scale, const char* _corner, bool _lit)
	{
		const float size = slotSize * _scale;
		ImGui::PushID(_index);
		const ImVec2 p = ImGui::GetCursorScreenPos();
		ImGui::InvisibleButton("slot", ImVec2(size, size));
		const bool clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
		const bool hovered = ImGui::IsItemHovered();
		const inventorySlot& s = _carried.slot(_index);
		ImDrawList* draw = ImGui::GetWindowDrawList();
		const ImVec2 q = p + ImVec2(size, size);
		draw->AddRectFilled(p, q, uiTheme::u32(_lit ? uiTheme::fillActive() : hovered ? uiTheme::fillHover() : uiTheme::fill()));
		draw->AddRect(p, q, uiTheme::u32(_lit ? uiTheme::bright() : uiTheme::faint()), 0.f, 0, _lit ? 2.f * _scale : 1.f);
		if (_corner)
			draw->AddText(p + ImVec2(3.f * _scale, 0.f), uiTheme::u32(_lit ? uiTheme::bright() : uiTheme::dim()), _corner);
		if (!s.empty())
		{
			const materialInfo* m = findMaterial(s.material);
			const sf::Color c = m ? m->colour : sf::Color::White;
			//its colour, a block in the middle at the top
			const float block = 18.f * _scale;
			const ImVec2 b(p.x + (size - block) * 0.5f, p.y + 5.f * _scale);
			draw->AddRectFilled(b, b + ImVec2(block, block), IM_COL32(c.r, c.g, c.b, 255));
			draw->AddRect(b, b + ImVec2(block, block), IM_COL32(0, 0, 0, 160));
			const float width = size - 6.f * _scale;
			const std::string name = fitted(nameOf(s.material), width);
			const std::string kg = kgText(s.kg);
			draw->AddText(ImVec2(p.x + (size - ImGui::CalcTextSize(name.c_str()).x) * 0.5f, p.y + 24.f * _scale), uiTheme::u32(uiTheme::text()), name.c_str());
			draw->AddText(ImVec2(p.x + (size - ImGui::CalcTextSize(kg.c_str()).x) * 0.5f, p.y + 40.f * _scale), uiTheme::u32(_lit ? uiTheme::text() : uiTheme::dim()), kg.c_str());
			//how full: a bar along the bottom
			const float full = float(std::clamp(s.kg / inventory::slotKg, 0.0, 1.0));
			const ImVec2 bar(p.x + 3.f * _scale, q.y - 5.f * _scale);
			draw->AddRectFilled(bar, ImVec2(bar.x + (size - 6.f * _scale) * full, q.y - 2.f * _scale), uiTheme::u32(uiTheme::mid()));
		}

		//dragging it, dropping on it
		if (!s.empty() && ImGui::BeginDragDropSource(ImGuiDragDropFlags_None))
		{
			ImGui::SetDragDropPayload(payloadType, &_index, sizeof(int));
			ImGui::Text("%s, %s", nameOf(s.material).c_str(), kgText(s.kg).c_str());
			ImGui::EndDragDropSource();
		}
		if (ImGui::BeginDragDropTarget())
		{
			if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(payloadType))
				_carried.move(*static_cast<const int*>(payload->Data), _index);
			ImGui::EndDragDropTarget();
		}
		//right click: half of it into the first empty slot
		if (!s.empty() && ImGui::IsItemClicked(ImGuiMouseButton_Right))
		{
			for (int i = 0; i < inventory::slotCount; i++)
				if (_carried.slot(i).empty())
				{
					_carried.split(_index, i);
					break;
				}
		}
		if (hovered && !s.empty() && !ImGui::GetDragDropPayload())
		{
			ImGui::BeginTooltip();
			ImGui::Text("%s: %.2f of %.0f kg", nameOf(s.material).c_str(), s.kg, inventory::slotKg);
			ImGui::TextDisabled("drag to move or swap; right click to split");
			ImGui::EndTooltip();
		}
		ImGui::PopID();
		return clicked;
	}

	void beginPanelStyle(float _scale)
	{
		ImGui::PushStyleColor(ImGuiCol_WindowBg, uiTheme::panel());
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.f * _scale, 6.f * _scale));
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(slotGap * _scale, slotGap * _scale));
	}
	void endPanelStyle()
	{
		ImGui::PopStyleVar(2);
		ImGui::PopStyleColor();
	}
}

namespace inventoryView
{
	float drawHotbar(player& _player, float _scale, ImFont* _font)
	{
		const float s = _scale;
		const ImVec2 display = ImGui::GetIO().DisplaySize;
		if (_font)
			ImGui::PushFont(_font);
		beginPanelStyle(s);
		ImGui::SetNextWindowPos(ImVec2(display.x - 8.f * s, display.y - 8.f * s), ImGuiCond_Always, ImVec2(1.f, 1.f));
		ImGui::Begin("hotbar", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
			ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_AlwaysAutoResize);
		//what is in hand, and the torch
		const inventorySlot& hand = _player.carried.slot(inventory::hotbarIndex(_player.inHand));
		const std::string inHand = hand.empty() ? "nothing in hand" : nameOf(hand.material) + ", " + kgText(hand.kg);
		ImGui::TextDisabled("%s", inHand.c_str());
		const float rowWidth = 5.f * slotSize * s + 4.f * slotGap * s;
		const char* torch = _player.torch ? "TORCH ON (H)" : "torch off (H)";
		ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 8.f * s, ImGui::GetStyle().WindowPadding.x + rowWidth - ImGui::CalcTextSize(torch).x));
		if (_player.torch)
			ImGui::TextColored(uiTheme::warning, "%s", torch);
		else
			ImGui::TextDisabled("%s", torch);
		for (int h = 0; h < inventory::hotbarSlots; h++)
		{
			if (h > 0)
				ImGui::SameLine();
			const char key[2] = { char('1' + h), 0 };
			if (slotBox(_player.carried, inventory::hotbarIndex(h), s, key, h == _player.inHand))
				_player.inHand = h;
		}
		const float top = ImGui::GetWindowPos().y;
		ImGui::End();
		endPanelStyle();
		if (_font)
			ImGui::PopFont();
		return top;
	}

	void drawInventory(player& _player, bool& _open, float _scale, ImFont* _font)
	{
		if (!_open)
			return;
		const float s = _scale;
		const ImVec2 display = ImGui::GetIO().DisplaySize;
		if (_font)
			ImGui::PushFont(_font);
		beginPanelStyle(s);
		//it opens beside the hotbar, clear of the column of panels on the right (a container's, to take and put by hand)
		//and of the player in the middle of the screen; it can be dragged elsewhere
		ImGui::SetNextWindowPos(ImVec2(display.x - rightColumn * s, display.y - 8.f * s), ImGuiCond_Appearing, ImVec2(1.f, 1.f));
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.f * s, 3.f * s));
		if (ImGui::Begin("Inventory (Tab)", &_open, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse))
		{
			inventory& carried = _player.carried;
			ImGui::Text("Carrying %.1f kg", carried.totalKg());
			ImGui::SameLine();
			ImGui::TextDisabled("in %d of %d slots, %.0f kg a slot", carried.usedSlots(), inventory::slotCount, inventory::slotKg);
			ImGui::Separator();
			for (int row = 0; row < inventory::packRows; row++)
				for (int column = 0; column < inventory::packColumns; column++)
				{
					if (column > 0)
						ImGui::SameLine();
					slotBox(carried, row * inventory::packColumns + column, s, nullptr, false);
				}
			ImGui::Spacing();
			ImGui::TextDisabled("Hotbar (1-5)");
			for (int h = 0; h < inventory::hotbarSlots; h++)
			{
				if (h > 0)
					ImGui::SameLine();
				const char key[2] = { char('1' + h), 0 };
				if (slotBox(carried, inventory::hotbarIndex(h), s, key, h == _player.inHand))
					_player.inHand = h;
			}
			ImGui::TextDisabled("Drag a stack to move it, onto another to swap; right click splits it.");
			ImGui::TextDisabled("Take and put solids at a container's panel, standing next to it.");
		}
		ImGui::End();
		ImGui::PopStyleVar();
		endPanelStyle();
		if (_font)
			ImGui::PopFont();
	}
}
