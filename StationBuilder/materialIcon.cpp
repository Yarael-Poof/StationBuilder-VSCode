#include "materialIcon.h"
#include "progression.h"
#include "tileCatalogue.h"
#include <SFML/Graphics/Texture.hpp>
#include <algorithm>
#include <cstring>

namespace
{
	//(as ImGui-SFML passes textures: the OpenGL handle in the id's first bytes)
	ImTextureID textureId(const sf::Texture& _texture)
	{
		ImTextureID id{};
		const unsigned int handle = _texture.getNativeHandle();
		std::memcpy(&id, &handle, sizeof(handle));
		return id;
	}
}

namespace materialIcon
{
	bool pictured(const materialInfo& _material)
	{
		return _material.iconTexture && progression::showsReal(_material);
	}

	void draw(ImDrawList* _drawList, const materialInfo& _material, ImVec2 _at, float _size)
	{
		if (!pictured(_material))
		{
			const sf::Color c = _material.colour;
			_drawList->AddRectFilled(_at, ImVec2(_at.x + _size, _at.y + _size), IM_COL32(c.r, c.g, c.b, 255));
			return;
		}
		const sf::IntRect& area = _material.iconArea;
		const sf::Vector2f sheet(_material.iconTexture->getSize());
		const float scale = _size / float(std::max(area.width, area.height));
		const ImVec2 size(area.width * scale, area.height * scale);
		const ImVec2 from(_at.x + (_size - size.x) * 0.5f, _at.y + (_size - size.y) * 0.5f);
		_drawList->AddImage(textureId(*_material.iconTexture), from, ImVec2(from.x + size.x, from.y + size.y),
			ImVec2(area.left / sheet.x, area.top / sheet.y), ImVec2((area.left + area.width) / sheet.x, (area.top + area.height) / sheet.y));
	}

	void line(const materialInfo& _material, const std::string& _text)
	{
		const float size = ImGui::GetTextLineHeight();
		draw(ImGui::GetWindowDrawList(), _material, ImGui::GetCursorScreenPos(), size);
		ImGui::Dummy(ImVec2(size, size));
		ImGui::SameLine();
		ImGui::TextUnformatted(_text.c_str());
	}
}
