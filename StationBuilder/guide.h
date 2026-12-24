#pragma once
#include <string>
#include <vector>

struct ImFont;

//the reference guide (F4, or the ? button): the controls, and short notes on how the systems work, by topic. the panels
//themselves show readings and buttons only; what a key or a colour means is told here
namespace guide
{
	struct entry
	{
		const char* keys;    //what to press ("" for a note)
		const char* text;
		const char* pad = "";   //what to press on a controller, shown instead while one is in use (controllerGlyphs.h). "": the keys only
	};
	struct section
	{
		const char* title;
		std::vector<entry> entries;
	};
	struct topic
	{
		const char* name;    //its tab
		std::vector<section> sections;
	};
	const std::vector<topic>& topics();

	//the guide's window, while _open (its x clears it)
	void draw(bool& _open, float _scale, ImFont* _font);
}
