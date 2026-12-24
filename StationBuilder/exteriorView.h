#pragma once
#include "uiTheme.h"
#include <vector>
#include <SFML/System/Vector2.hpp>
#include "lighting.h"
#include "world.h"

class station;
struct ImFont;

//the whole stack: every deck of a body, and of the bodies beside it on the region grid, each drawn with its own art a
//deck's height above the one below it, with asteroids and the ground uncut. the exterior view (O) shows it, and so does
//being out in the open: on the ground (main.cpp), or on a jetty, collar or frame in space (outInSpace).
//what is drawn is only what is built (no blank tiles, no guides), and the roofs that follow it (roofs.h)
namespace exteriorView
{
	const float deckHeight = 40.f;   //world px a deck rises above the one below (a tile's floor diamond is 64 x 32)

	//a deck to draw: which body's, where its grid lies on the grid of the body on screen (its tile + offset), and how many
	//decks below the shown one it is (negative: above)
	struct stackDeck
	{
		vessel* body = nullptr;
		int deck = 0;
		sf::Vector2i offset;
		int below = 0;
		bool ground = false;   //its body's terrain is drawn with it (once a body)
		//the deck itself; or its roof (which lies a deck higher: below counts that) or its roof's edges
		enum class part { roof, deck, edges } what = part::deck;
		isometricLevel* level = nullptr;
		sf::Vector2f nudge;    //(besideVessel's)
		//where its tile (0,0) is among _here's, and how it is turned from it. apart: one of the two is parked turned
		//(besideVessel's), and grid says which of the grids drawn together it is on (paintParts), offset being on that one
		bool apart = false;
		vec2 corner;
		int turn = 0;
		int grid = 0;
		bool cut = false;      //no roofs on: the hull round it is cut low (isometricLevel::cutLow)
	};
	//the decks to draw round _here, seen from its deck _shown, lowest first (so on a tile a deck is drawn before the one
	//over it). _whole: every deck with something built on it, and the terrain of each body; else only those level with it. _roofs: and the roofs over them
	std::vector<stackDeck> stackOf(vessel& _here, int _shown, const std::vector<besideVessel>& _beside, bool _whole, bool _roofs = false);
	//the same, ready to draw (lighting.h): each moved to its place on the screen, its terrain's mesh brought up to date
	//(_uncut: none of it cut away). _whole: only what is built on _here's own decks too
	std::vector<lighting::deck> toDraw(vessel& _here, int _shown, const std::vector<stackDeck>& _stack, bool _whole, bool _uncut);
	//how far down the screen a deck so many decks below the shown one is drawn (negative: up)
	float drop(int _decksBelow);

	//the deck and tile under the mouse, the highest first (a roof: the deck under it). deck.body nullptr if there is none
	struct hit { stackDeck deck; sf::Vector2i tile; };
	hit pick(vessel& _here, int _shown, const std::vector<stackDeck>& _stack, sf::Vector2f _mouseWorld);

	//out in the open in space: on a tile with no floor (a jetty, a docking collar, a frame), and no floor on the deck over it
	bool outInSpace(vessel& _body, int _deck, sf::Vector2i _tile);

	//the view's key: decks, hull, what is outside, and the deck under the mouse (_hovered, nullptr: none). pinned to the
	//right edge at _top. returns its bottom
	float drawLegend(station& _station, const stackDeck* _hovered, const uiTheme::pin& _at, float _scale, ImFont* _font);
}
