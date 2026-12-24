#pragma once
#include "flight.h"

class world;
struct ImFont;

//whose surroundings the main screen's small map and object list show: the body the player is on, or the one on screen when
//that is in another region (a ship flown from afar)
namespace surroundingsOf
{
	int body(world& _world);          //its number
	vec2 place(world& _world);        //where that is, an area point: the player's own tile, or the body's middle
}

//the small map in the bottom left: the region round the player (or the ship on screen) from above, going with them, as the
//nav map (navView.h) draws it but without names. the mouse wheel over it zooms
class localMap
{
public:
	//its size at scale 1, and its height with its title
	static constexpr float width = 280.f;
	static constexpr float height = 306.f;
	//_top: how far up the screen it may reach (it shrinks, and isn't drawn if there is no room). returns the screen x of its
	//right edge
	float draw(world& _world, float _top, float _scale, ImFont* _font);

	double range = 300.0;   //m from the middle to its edge
};
