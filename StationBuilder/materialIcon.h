#pragma once
#include <string>
#include <imgui.h>

struct materialInfo;

//how the panels show a material: its icon if it has one, a square of its colour if not. one the player hasn't learnt
//keeps the square, so its icon gives nothing away
namespace materialIcon
{
	//has a picture to show now
	bool pictured(const materialInfo& _material);
	//into a square of _size px, the icon kept in proportion
	void draw(ImDrawList* _drawList, const materialInfo& _material, ImVec2 _at, float _size);
	//at the cursor, as tall as a line of text, with _text after it
	void line(const materialInfo& _material, const std::string& _text);
}
