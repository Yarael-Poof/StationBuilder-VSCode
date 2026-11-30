#pragma once
#include <SFML/Graphics.hpp>
#include <cstdint>
#include <vector>
#include "terrain.h"

class isometricLevel;

//what is drawn of a body's terrain (terrain.h): its sloping surface, and rock faces only where the ground really drops
//(cliffs, the terrain's edges), in bands a half step high (the strata), dark where a cave is cut through. seen from the
//deck on screen: the ground's heights are drawn from that deck's floor, where the deck view draws a deck.
//its vertices are kept row by row of the body's grid (tiles 1..width of a row one after another), so a run of tiles in a
//row is one draw, in among the decks' sprites as they are drawn row by row (a hill hides what is behind it). two sets:
//the colours (over the grain picture), and the normals and heights for the lighting (the colours' shapes serve for the
//passes drawn in one colour by a shader: rooms, the glow's black)
//the tile whose drawn top a point on the screen is over, seen from _shownDeck (the same cutaway as the mesh): the
//surface is up to a tile's height above the deck's floor, so the point is moved up the screen by it until it settles
sf::Vector2i pickOnTerrain(const isometricLevel& _level, const terrain& _ground, sf::Vector2f _world, int _shownDeck);
//a tile's top as drawn from a deck (the cutaway: nothing above the deck's top): its own top, if that is under the deck's
//top; else cut there: the cut plane where rock is under it (_cutPlane), or the floor of a cave the cut goes through.
//_has: false where nothing of it is drawn
std::array<int, 4> shownTopOf(const terrain& _ground, int _x, int _y, int _shownDeck, bool& _has, bool& _cutPlane);

class terrainMesh
{
public:
	//made again if the terrain, the deck it is seen from, where its tiles are, or the content (the grounds' colours) changed.
	//_level: one of the body's decks (they share their tiles' places)
	void update(const terrain& _ground, const isometricLevel& _level, int _shownDeck);
	bool ready() const { return !rows.empty(); }
	//goes up each time it is made again
	std::uint64_t revision() const { return made; }
	int width() const { return w; }
	int depth() const { return int(rows.size()); }

	enum class set { colours, normals };
	//tiles _x0.._x1 of row _y (from 1). the colours need the grain picture: it is set in _states here
	void draw(sf::RenderTarget& _target, sf::RenderStates _states, set _set, int _y, int _x0, int _x1) const;
	//the area a row covers on its own grid (before the deck is moved onto the screen's grid)
	sf::FloatRect rowBounds(int _y) const;
	//whether a row has anything to draw from _x0 to _x1
	bool anything(int _y, int _x0, int _x1) const { return vertices(_y, _x0, _x1) > 0; }
	//how many vertices tiles _x0.._x1 of row _y have (6 for each triangle pair: a top, or a band of a face)
	size_t vertices(int _y, int _x0, int _x1) const;

	//the grain the colours are drawn over: a tile's top (the diamond), a face's band below it; light grey, so the
	//vertices' colours give it its colour
	static const sf::Texture& grain();

private:
	struct row
	{
		std::vector<sf::Vertex> colours, normals;
		std::vector<size_t> start;   //each tile's first vertex (w + 1 of them: the last is the row's end)
		sf::FloatRect bounds;
	};
	std::vector<row> rows;
	int w = 0;
	const terrain* builtFrom = nullptr;
	std::uint64_t builtRevision = 0;
	std::uint64_t builtGeneration = 0;
	int builtDeck = -9999;
	sf::Vector2f builtOrigin;
	std::uint64_t made = 0;
	void build(const terrain& _ground, const isometricLevel& _level, int _shownDeck);
};
