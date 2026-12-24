#pragma once
#include <functional>
#include <vector>

class world;
struct ImFont;

//the list in the top right: what is round the player, and everything they have or have found, a tab for each kind. it is for
//finding a way about and for an overview of all of it: what is in another region is listed (dimmed, with where it is) too
class objectList
{
public:
	enum class tab { here, ships, stations, asteroids, sites, systems };
	//what was done to it this frame (-1: nothing). a click picks, a double click goes there
	struct result
	{
		int picked = -1;          //a body
		int opened = -1;
		int pickedRegion = -1;
		int openedRegion = -1;
	};
	//width at scale 1; _top to _bottom on the screen. _body, _region: what is picked now, lit in the list (-1: nothing).
	//_footer: drawn under the rows (the nav map's buttons), _footerLines lines of them
	result draw(world& _world, float _top, float _bottom, float _scale, ImFont* _font, int _body, int _region,
		const std::function<void()>& _footer = {}, int _footerLines = 0);
	//opens a tab
	void show(tab _tab) { wanted = int(_tab); }

	//a tab's bodies: those in the player's region first, the nearest first; then the rest by region (not for systems)
	static std::vector<int> rowsOf(world& _world, tab _tab);

	static constexpr float width = 346.f;

private:
	tab open = tab::here;
	int wanted = -1;
	//the rows as they were last put in order: again every couple of seconds, or when what is in them changes, but not
	//under the mouse
	std::vector<int> order;
	tab orderedTab = tab::here;
	double orderedAt = -1.0;
	bool hovered = false;
};
