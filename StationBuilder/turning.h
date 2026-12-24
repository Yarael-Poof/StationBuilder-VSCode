#pragma once
#include <SFML/System/Vector2.hpp>

//a deck drawn turned, with the ship it belongs to: its heading in eighths of a turn, clockwise on the screen (0: as it is
//built). only what is drawn turns, and what a place on the screen means; tiles, sides and saves never do.
//even headings use the usual diamonds, odd ones upright rectangles (45.25 px across and 22.63 down)
namespace turning
{
	const int count = 8;
	int wrap(int _eighths);
	const double eighth = 0.78539816339744831;   //rad
	int nearest(double _radians);                //the heading nearest an angle
	//a place on a grid turned about its corner (clockwise as seen from above), whole tiles staying whole on quarter turns
	sf::Vector2<double> turnedPlace(sf::Vector2<double> _at, int _heading);
	//a way on the grid as it lies on the screen at a heading, and back: both as a way on an unturned grid
	sf::Vector2f turned(sf::Vector2f _way, int _heading);
	sf::Vector2f unturned(sf::Vector2f _way, int _heading);
	//which picture (0-7) of something with so many quarter turns of its own shows at a heading
	inline int picture(int _quarters, int _heading) { return wrap(2 * _quarters + _heading); }
	//the way a side (0 UL, 1 UR, 2 LL, 3 LR) faces on the screen: 0 up left, 1 up, 2 up right, 3 right, 4 down right,
	//5 down, 6 down left, 7 left
	int faces(int _side, int _heading);
	//a wall on that side stands in front of what is on its tile, or beside it (else behind it)
	inline bool inFront(int _side, int _heading) { return faces(_side, _heading) >= 3; }
	//its outside is what shows
	inline bool showsOutside(int _side, int _heading) { const int f = faces(_side, _heading); return f >= 4 && f <= 6; }
	//the sides in drawing order, the back ones first
	const int* sidesInOrder(int _heading);
	//the side of the screen's diamond (odd headings: UL stands for up, UR right, LR down, LL left) a side comes to
	int screenSide(int _side, int _heading);

	//what a side is called as it lies on the screen: "upper left", or "upper" on an odd heading
	const char* sideName(int _side, int _heading);

	//the tiles of a box of the grid in drawing order: rows down the screen, then along each
	struct order
	{
		int heading, left, top, right, bottom;
		int rows() const { return alongX() ? right - left + 1 : bottom - top + 1; }
		int columns() const { return alongX() ? bottom - top + 1 : right - left + 1; }
		sf::Vector2i at(int _row, int _column) const;
	private:
		int way() const { return (wrap(heading) + 1) / 2 % 4; }
		bool alongX() const { return (way() & 1) != 0; }
	};
	//the tile of a box drawn last
	sf::Vector2i lastOf(sf::Vector2i _first, sf::Vector2i _last, int _heading);
	//is _a drawn before _b
	bool before(sf::Vector2i _a, sf::Vector2i _b, int _heading);
}
