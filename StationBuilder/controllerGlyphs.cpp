#include "controllerGlyphs.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace
{
	using padGlyphs::glyph;
	const char* const names[] = { "a", "b", "x", "y", "lb", "rb", "lt", "rt", "view", "menu", "ls", "rs", "ls-sides", "ls-press", "rs-press", "dpad",
		"dpad-sides", "dpad-updown" };
	static_assert(sizeof(names) / sizeof(names[0]) == size_t(glyph::count), "a name for each glyph");

	void letters(ImDrawList& _list, const char* _text, ImVec2 _middle, float _size, ImU32 _colour)
	{
		ImFont* font = ImGui::GetFont();
		const ImVec2 size = font->CalcTextSizeA(_size, 1000.f, 0.f, _text);
		//(whole pixels: the font is made of square ones)
		_list.AddText(font, _size, ImVec2(std::round(_middle.x - size.x * 0.5f), std::round(_middle.y - size.y * 0.5f)), _colour, _text);
	}
	//a small filled arrow head pointing along _way
	void arrow(ImDrawList& _list, ImVec2 _tip, ImVec2 _way, float _size, ImU32 _colour)
	{
		const ImVec2 back(_tip.x - _way.x * _size, _tip.y - _way.y * _size), side(-_way.y * _size * 0.8f, _way.x * _size * 0.8f);
		_list.AddTriangleFilled(_tip, ImVec2(back.x + side.x, back.y + side.y), ImVec2(back.x - side.x, back.y - side.y), _colour);
	}

	//the text between brackets as runs of plain text and glyphs
	template <typename plain, typename picture>
	void runs(const char* _text, plain _plain, picture _picture)
	{
		const char* from = _text;
		for (const char* at = _text; *at;)
		{
			const char* end = *at == '[' ? std::strchr(at, ']') : nullptr;
			glyph g;
			if (end && padGlyphs::find(std::string(at + 1, end), g))
			{
				if (at > from)
					_plain(from, at);
				_picture(g);
				at = from = end + 1;
			}
			else
				at++;
		}
		if (*from)
			_plain(from, from + std::strlen(from));
	}

	void drawText(ImDrawList& _list, const char* _text, padKind _kind, ImVec2 _at, ImU32 _words, ImU32 _pictures)
	{
		const float h = ImGui::GetFontSize();
		runs(_text,
			[&](const char* _from, const char* _to) {
				_list.AddText(_at, _words, _from, _to);
				_at.x += ImGui::CalcTextSize(_from, _to).x;
			},
			[&](glyph _g) {
				padGlyphs::draw(_list, _g, _kind, _at, h, _pictures);
				_at.x += padGlyphs::width(_g, h);
			});
	}

	bool showing = false;
	padKind showingKind = padKind::xbox;
}

namespace padGlyphs
{
	const char* name(glyph _glyph) { return names[size_t(_glyph)]; }

	bool find(const std::string& _name, glyph& _found)
	{
		for (size_t i = 0; i < size_t(glyph::count); i++)
			if (_name == names[i])
			{
				_found = glyph(i);
				return true;
			}
		return false;
	}

	float width(glyph _glyph, float _height)
	{
		switch (_glyph)
		{
		case glyph::lb: case glyph::rb: case glyph::lt: case glyph::rt:
			return std::round(_height * 1.35f);
		case glyph::leftStickSides:
			return std::round(_height * 1.7f);
		default:
			return _height;
		}
	}

	void draw(ImDrawList& _list, glyph _glyph, padKind _kind, ImVec2 _at, float _height, ImU32 _colour)
	{
		const float h = _height, w = width(_glyph, h), line = std::max(1.f, h * 0.07f);
		const ImVec2 middle(_at.x + w * 0.5f, _at.y + h * 0.5f);
		const bool deck = _kind == padKind::deck;
		const float r = h * 0.46f;
		auto ring = [&](float _r) { _list.AddCircle(middle, _r, _colour, 0, line); };
		switch (_glyph)
		{
		case glyph::a: ring(r); letters(_list, "A", middle, h * 0.85f, _colour); break;
		case glyph::b: ring(r); letters(_list, "B", middle, h * 0.85f, _colour); break;
		case glyph::x: ring(r); letters(_list, "X", middle, h * 0.85f, _colour); break;
		case glyph::y: ring(r); letters(_list, "Y", middle, h * 0.85f, _colour); break;
		case glyph::lb: case glyph::rb:
		{
			//a bumper: low and wide, its outer top corner rounded off
			const bool left = _glyph == glyph::lb;
			_list.AddRect(ImVec2(_at.x + line, _at.y + h * 0.14f), ImVec2(_at.x + w - line, _at.y + h * 0.86f), _colour, h * 0.3f,
				left ? ImDrawFlags_RoundCornersTopLeft : ImDrawFlags_RoundCornersTopRight, line);
			letters(_list, left ? deck ? "L1" : "LB" : deck ? "R1" : "RB", middle, h * 0.8f, _colour);
			break;
		}
		case glyph::lt: case glyph::rt:
		{
			//a trigger: full height, both top corners round
			const bool left = _glyph == glyph::lt;
			_list.AddRect(ImVec2(_at.x + line, _at.y + h * 0.02f), ImVec2(_at.x + w - line, _at.y + h * 0.98f), _colour, h * 0.45f,
				ImDrawFlags_RoundCornersTop, line);
			letters(_list, left ? deck ? "L2" : "LT" : deck ? "R2" : "RT", ImVec2(middle.x, middle.y + h * 0.06f), h * 0.8f, _colour);
			break;
		}
		case glyph::view:
		{
			//two windows, one before the other
			ring(r);
			const float s = h * 0.27f;
			const ImVec2 a(middle.x - h * 0.22f, middle.y - h * 0.2f), b(middle.x - h * 0.05f, middle.y - h * 0.06f);
			_list.AddLine(a, ImVec2(a.x + s, a.y), _colour, line);
			_list.AddLine(a, ImVec2(a.x, a.y + s), _colour, line);
			_list.AddLine(ImVec2(a.x + s, a.y), ImVec2(a.x + s, b.y), _colour, line);
			_list.AddLine(ImVec2(a.x, a.y + s), ImVec2(b.x, a.y + s), _colour, line);
			_list.AddRect(b, ImVec2(b.x + s, b.y + s), _colour, 0.f, 0, line);
			break;
		}
		case glyph::menu:
			ring(r);
			for (int i = -1; i <= 1; i++)
				_list.AddLine(ImVec2(middle.x - h * 0.2f, middle.y + h * 0.15f * float(i)), ImVec2(middle.x + h * 0.2f, middle.y + h * 0.15f * float(i)), _colour, line);
			break;
		case glyph::leftStick: case glyph::rightStick:
			ring(r);
			ring(h * 0.34f);
			letters(_list, _glyph == glyph::leftStick ? "L" : "R", middle, h * 0.7f, _colour);
			break;
		case glyph::leftStickSides:
			ring(h * 0.38f);
			letters(_list, "L", middle, h * 0.75f, _colour);
			arrow(_list, ImVec2(_at.x + line, middle.y), ImVec2(-1.f, 0.f), h * 0.22f, _colour);
			arrow(_list, ImVec2(_at.x + w - line, middle.y), ImVec2(1.f, 0.f), h * 0.22f, _colour);
			break;
		case glyph::leftPress: case glyph::rightPress:
			//the stick filled in, with an arrow down onto it
			_list.AddCircleFilled(ImVec2(middle.x, _at.y + h * 0.64f), h * 0.34f, _colour);
			letters(_list, _glyph == glyph::leftPress ? "L" : "R", ImVec2(middle.x, _at.y + h * 0.65f), h * 0.7f, IM_COL32(10, 7, 3, 255));
			arrow(_list, ImVec2(middle.x, _at.y + h * 0.24f), ImVec2(0.f, 1.f), h * 0.22f, _colour);
			break;
		case glyph::dpad: case glyph::dpadSides: case glyph::dpadUpDown:
		{
			const float arm = h * 0.16f, reach = h * 0.46f;
			const ImVec2 cross[] = {
				{ middle.x - arm, middle.y - reach }, { middle.x + arm, middle.y - reach }, { middle.x + arm, middle.y - arm }, { middle.x + reach, middle.y - arm },
				{ middle.x + reach, middle.y + arm }, { middle.x + arm, middle.y + arm }, { middle.x + arm, middle.y + reach }, { middle.x - arm, middle.y + reach },
				{ middle.x - arm, middle.y + arm }, { middle.x - reach, middle.y + arm }, { middle.x - reach, middle.y - arm }, { middle.x - arm, middle.y - arm } };
			_list.AddPolyline(cross, 12, _colour, ImDrawFlags_Closed, line);
			//(the arms to press filled)
			if (_glyph == glyph::dpadSides)
			{
				_list.AddRectFilled(ImVec2(middle.x - reach, middle.y - arm), ImVec2(middle.x - arm, middle.y + arm), _colour);
				_list.AddRectFilled(ImVec2(middle.x + arm, middle.y - arm), ImVec2(middle.x + reach, middle.y + arm), _colour);
			}
			else if (_glyph == glyph::dpadUpDown)
			{
				_list.AddRectFilled(ImVec2(middle.x - arm, middle.y - reach), ImVec2(middle.x + arm, middle.y - arm), _colour);
				_list.AddRectFilled(ImVec2(middle.x - arm, middle.y + arm), ImVec2(middle.x + arm, middle.y + reach), _colour);
			}
			break;
		}
		case glyph::count: break;
		}
	}

	void show(bool _on, padKind _kind)
	{
		showing = _on;
		showingKind = _kind;
	}
	bool shown() { return showing; }
	padKind shownKind() { return showingKind; }

	bool button(const char* _id, const char* _text)
	{
		const ImVec2 size = textSize(_text), pad = ImGui::GetStyle().FramePadding, at = ImGui::GetCursorScreenPos();
		ImGui::PushID(_id);
		const bool pressed = ImGui::Button("##button", ImVec2(size.x + pad.x * 2.f, size.y + pad.y * 2.f));
		ImGui::PopID();
		drawText(*ImGui::GetWindowDrawList(), _text, showingKind, ImVec2(at.x + pad.x, at.y + pad.y), ImGui::GetColorU32(ImGuiCol_Text), ImGui::GetColorU32(ImGuiCol_Text));
		return pressed;
	}

	ImVec2 textSize(const char* _text)
	{
		const float h = ImGui::GetFontSize();
		float wide = 0.f;
		runs(_text, [&](const char* _from, const char* _to) { wide += ImGui::CalcTextSize(_from, _to).x; }, [&](glyph _g) { wide += width(_g, h); });
		return ImVec2(wide, h);
	}

	void text(const char* _text, padKind _kind, const ImVec4& _colour, const ImVec4& _glyphColour)
	{
		drawText(*ImGui::GetWindowDrawList(), _text, _kind, ImGui::GetCursorScreenPos(), ImGui::ColorConvertFloat4ToU32(_colour), ImGui::ColorConvertFloat4ToU32(_glyphColour));
		ImGui::Dummy(textSize(_text));
	}
}
