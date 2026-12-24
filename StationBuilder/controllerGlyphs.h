#pragma once
#include <imgui.h>
#include <string>
#include "controller.h"

//the controller's buttons drawn as they look on it, in the GUI's hue, to stand in a line of text where a key's name would.
//the Xbox One controller and the Steam Deck share all but the shoulder buttons' names (LB, LT on one, L1, L2 on the other)
namespace padGlyphs
{
	//what can be shown. in text each is written by its name in square brackets: "[rt] thrust"
	enum class glyph { a, b, x, y, lb, rb, lt, rt, view, menu, leftStick, rightStick, leftStickSides, leftPress, rightPress, dpad, dpadSides, dpadUpDown, count };
	const char* name(glyph _glyph);
	//false if there is no such name
	bool find(const std::string& _name, glyph& _found);
	//how wide it is, at a line height
	float width(glyph _glyph, float _height);
	void draw(ImDrawList& _list, glyph _glyph, padKind _kind, ImVec2 _at, float _height, ImU32 _colour);

	//whether the panels show these now, or the keys, and which controller's (main says so each frame)
	void show(bool _on, padKind _kind);
	bool shown();
	padKind shownKind();

	//a line of text with glyphs in it, where the cursor is. what isn't a glyph's name in brackets is left as it is
	void text(const char* _text, padKind _kind, const ImVec4& _colour, const ImVec4& _glyphColour);
	ImVec2 textSize(const char* _text);
	//a button with such a line on it
	bool button(const char* _id, const char* _text);
}
