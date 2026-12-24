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
//row is one draw, in among the decks' sprites as they are drawn row by row (a hill hides what is behind it). three
//sets: the colours (over the grain picture), the normals and heights for the lighting, and how far under the shown deck's
//floor it is (the colours' shapes, for the rooms' pass; the colours themselves serve for the glow's black)
//the cutaway's deck when the view is uncut (Ins, or its button): above any ground, so nothing is cut
namespace terrainCut
{
	const int none = 1 << 20;
}
//the tile whose drawn top a point on the screen is over, seen from _shownDeck (the same cutaway as the mesh, or none if
//_uncut): the tile's top is drawn up the screen by its height, so the tops round the point are tried, the front one first
sf::Vector2i pickOnTerrain(const isometricLevel& _level, const terrain& _ground, sf::Vector2f _world, int _shownDeck, bool _uncut = false);
//a tile's top as drawn (as pickOnTerrain sees it): its corners on the screen, top, right, bottom, left. false where
//nothing of it is drawn
bool terrainTileOnScreen(const isometricLevel& _level, const terrain& _ground, sf::Vector2i _tile, int _shownDeck, bool _uncut, sf::Vector2f _corners[4]);
//a tile's top as drawn with the cutaway at a deck's top (_cutDeck; terrainCut::none for no cut): its own top, if that is
//under the cut; else cut there: the cut plane where rock is under it (_cutPlane), or the floor of a cave the cut goes
//through. a cave's mouth is drawn flat at its floor. _has: false where nothing of it is drawn
std::array<int, 4> shownTopOf(const terrain& _ground, int _x, int _y, int _cutDeck, bool& _has, bool& _cutPlane);

class terrainMesh
{
public:
	//made again if the terrain, the deck it is seen from, where its tiles are, the content (the grounds' colours), or
	//whether it is uncut changed. _level: one of the body's decks (they share their tiles' places). _uncut: the whole of
	//the ground drawn (no cutaway), its heights still from _shownDeck's floor
	void update(const terrain& _ground, const isometricLevel& _level, int _shownDeck, bool _uncut = false);
	bool ready() const { return !rows.empty(); }
	//goes up each time it is made again
	std::uint64_t revision() const { return made; }
	int width() const { return w; }
	//how far up or down the screen its ground is drawn from the floor of the deck it is seen from, at most (px)
	float reachPx() const { return reach; }
	int depth() const { return depthRows; }

	//(the cave view) fades every tile not in _keep (a mask as terrain::caveAround gives it; empty: none kept back) to black
	//by _amount, 0..1. only the colours change, so it is cheap to change every frame of a fade
	void setFade(const std::vector<char>& _keep, float _amount);

	enum class set { colours, normals, depths };
	//the depths: a red step is this many px under the shown deck's floor (none at or over it: that is in the normals' heights)
	static constexpr float depthStep = 2.f;
	//tiles _x0.._x1 of row _y (from 1). the colours need the grain picture: it is set in _states here
	void draw(sf::RenderTarget& _target, sf::RenderStates _states, set _set, int _y, int _x0, int _x1) const;
	//the area a row covers on its own grid (before the deck is moved onto the screen's grid); or tiles _x0.._x1 of it
	sf::FloatRect rowBounds(int _y) const;
	sf::FloatRect rowBounds(int _y, int _x0, int _x1) const;
	//whether a row has anything to draw from _x0 to _x1
	bool anything(int _y, int _x0, int _x1) const { return vertices(_y, _x0, _x1) > 0; }
	//how many vertices tiles _x0.._x1 of row _y have (6 for each triangle pair: a top, or a band of a face)
	size_t vertices(int _y, int _x0, int _x1) const;

	//the grain the colours are drawn over: a tile's top (the diamond), a face's band below it; light grey, so the
	//vertices' colours give it its colour
	static const sf::Texture& grain();
	//every ground's art on one sheet (tiles/terrain/<ground>.png, laid out as terrainArt in the .cpp says), with the grain
	//at its foot for the grounds that have none; and the same places' normals (their alpha: px above the ground)
	static const sf::Texture& sheet();
	static const sf::Texture& sheetNormals();
	//seconds: how far its water's ripples have moved on (set by whoever draws it)
	static float waterClock;
	//the sky its water mirrors (as lit by the light on the ground), and how hard it rains on it (set the same way)
	static sf::Vector3f waterSky;
	static float rain;
	static const sf::Texture& ripples();

private:
	struct row
	{
		std::vector<sf::Vertex> colours, normals, depths;
		std::vector<sf::Color> plain;   //the colours as built, before any fade
		bool built = false;             //(built when first asked for: a big site is mostly off screen)
		std::vector<size_t> start;   //each tile's first vertex (w + 1 of them: the last is the row's end)
		sf::FloatRect bounds;
	};
	mutable std::vector<row> rows;
	int w = 0;
	const terrain* builtFrom = nullptr;
	std::uint64_t builtRevision = 0;
	std::uint64_t builtGeneration = 0;
	int builtDeck = -9999;
	bool builtUncut = false;
	sf::Vector2f builtOrigin;
	std::uint64_t made = 0;
	std::vector<char> fadeKeep;
	float fadeAmount = 0.f;
	const isometricLevel* builtLevel = nullptr;
	std::vector<sf::Color> tops, faces;   //the grounds' colours, by palette number
	std::vector<float> strewn, wooded;    //how much lies on each, and how much of it is woods (groundInfo)
	std::vector<int> art;                 //the grounds' places on the sheet, by palette number; -1: no art, so the grain
	bool sea = false;                     //some of its water is the sea (terrain::seaAt)
	std::vector<terrain::river> rivers;   //its rivers, for their currents
	int siteSeed = 0;                     //where its stones and craters are (terrain::detailSeed)
	size_t clearedSeen = 0;               //how many of its cleared tiles are cleared here
	bool craterAt(int _x, int _y) const;  //whether a small crater's 3 x 3 tiles start at a tile
	int highest = 0;                      //the highest any corner reaches
	float reach = 0.f;
	sf::Vector2f cornerBase, cornerX, cornerY;   //corner i,j's place on the screen (at the floor): base + i x + j y
	std::vector<float> shades;            //by height (half steps): darker the further below the highest corner
	//the rows as built for other decks or cut/uncut lately (the view goes back and forth): kept so going back is instant
	struct kept { int deck; bool uncut; std::vector<row> rows; };
	std::vector<kept> keptRows;
	//each row of tiles is kept in chunks of chunkTiles tiles (rows[]: row by row, chunk by chunk), each made the first time
	//it is asked for: on a big site only what comes on screen is made
	static const int chunkTiles = 32;
	int chunks = 1;   //a row's
	int depthRows = 0;
	row& chunkAt(int _y, int _c) const { return rows[size_t(_y - 1) * size_t(chunks) + size_t(_c)]; }
	void ensureChunk(int _y, int _c) const { if (!chunkAt(_y, _c).built) const_cast<terrainMesh*>(this)->buildChunk(_y, _c); }
	void buildChunk(int _y, int _c);
	void applyFade(int _y, int _c);
};
