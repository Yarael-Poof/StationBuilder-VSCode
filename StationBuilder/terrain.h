#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>
#include <SFML/System/Vector2.hpp>

//the numbers terrain works with
namespace terrainTuning
{
	const float stepPx = 20.f;      //a half step on screen: half a deck (a deck rises 40)
	const int stepsPerDeck = 2;
	const int maxRise = 3;          //a tile's top slopes up at most this many half steps from its lowest corner; more is a cliff
	const double stepUp = 1.0;      //half steps the player can step up or down from where it is to where it goes
	const int headroom = 2;         //half steps of open space a cave needs over its floor to be walked in (a deck)
}

//the ground of a body (an asteroid, a planet's surface, a test patch), on the body's own grid: its shape and what it is
//made of. heights count half steps (half a deck, 20 px on screen) up from the floor of the body's deck 0.
// - the surface: a height at every tile corner, shared by the tiles meeting there, so slopes run on unbroken. a tile's
//   rock fills its column up to its lowest corner, and its top slopes from there up to its corners, at most maxRise
//   half steps (a corner higher than that is the top of a cliff: the tile stops at maxRise, and a rock face drops there)
// - what it is made of: a cell for each half step of each tile's column, holding a ground (content: [ground.<key>]) or
//   nothing (a cave, or the air above the surface). a column's cells are filled up to the top of its top as drawn
// - a column's foot (its bottom): the half step its rock starts at. 0 for ground on the body's floor (a planet's, a test
//   patch); above it for a floating body (an asteroid), whose underside hangs below its rim: under its foot is open space
//tiles are numbered from 1, as the decks' are: tile x,y has the corners x-1,y-1 (its top on screen), x,y-1 (right),
//x,y (bottom) and x-1,y (left)
class terrain
{
public:
	//_width x _depth tiles, _height half steps high: flat, empty
	void create(int _width, int _depth, int _height);
	bool empty() const { return w == 0 || d == 0; }
	int width() const { return w; }
	int depth() const { return d; }
	int height() const { return h; }
	bool inside(int _x, int _y) const { return _x >= 1 && _y >= 1 && _x <= w && _y <= d; }

	//---- the surface ----
	int corner(int _i, int _j) const;
	void setCorner(int _i, int _j, int _height);
	//a tile's corners: top, right, bottom, left on screen. outside the terrain: all 0
	std::array<int, 4> cornersOf(int _x, int _y) const;
	//the top of its rock column (its lowest corner)
	int baseOf(int _x, int _y) const;
	//its top as drawn: each corner at most maxRise half steps over its lowest
	std::array<int, 4> topOf(int _x, int _y) const;

	//---- water ----
	//the height (half steps, not a whole one: the shore is between) water lies at over ground lower than it. 0: none
	double waterLevel() const { return water; }
	void setWaterLevel(double _level) { water = std::max(_level, 0.0); }
	//a tile whose middle is under it: nobody walks there, no ship lands and nothing is built over it
	bool underWater(int _x, int _y) const { return water > 0.0 && inside(_x, _y) && surfaceAt(_x, _y) < water; }

	//a river: the middle of its bed, end to end the way it flows (on the corners' grid), and half its width (tiles). its
	//bed is in the ground's heights and its water at waterLevel(); this is for its current
	struct river
	{
		std::vector<sf::Vector2f> path;
		float half = 2.f;
		double from = 0.0;   //how far down the river its path starts (a stretch of one)
		//the point of it nearest to a place: how far along it that is, and how far off it the place is (right of it over 0)
		void nearest(double _x, double _y, double& _along, double& _off) const;
	};
	//open sea: past a line across the ground (way: the way out to it from the middle, unit; from: how far out it starts), or
	//all its water (way 0, from under 0). it has waves, breaking on the shore; other water is calm
	struct sea
	{
		bool on = false;
		sf::Vector2f way;
		float from = 0.f;
	};
	const sea& openSea() const { return seaIs; }
	void setSea(const sea& _sea) { seaIs = _sea; }
	//how much of the sea the water at a place on the corners' grid is: 0 a lake or a river, 1 the sea
	float seaAt(double _x, double _y) const;
	const std::vector<river>& rivers() const { return riverList; }
	void addRiver(const river& _river) { riverList.push_back(_river); }

	//---- walking ----
	//a tile you can stand on: it has ground, and no cliff (no corner more than maxRise half steps over its lowest), and isn't under water. the
	//drawn top of a standable tile is its real surface, so standable tiles next to each other meet without a step; a cliff
	//or an empty tile is where walking stops
	bool standable(int _x, int _y) const;
	//the height (half steps) of the surface under a point on the grid (a tile's centre at whole numbers): its tile's top
	//interpolated over the corners. 0 outside the terrain
	double surfaceAt(double _x, double _y) const;
	//the floors of caves in a column: each run of empty cells under rock, at least headroom high, with rock (or the
	//terrain's foot) under it. their heights, from the lowest
	std::vector<int> caveFloors(int _x, int _y) const;
	//any open cell in the column between its foot and its top (a cave there, or the start of one): a quick look before
	//asking for caveFloors
	bool hasGap(int _x, int _y) const;
	//where the player can stand on a tile at a point (moved into the tile if it is outside it), coming from _height: of
	//its floors (the surface, if it is standable, and its caves' floors), the one nearest _height, if that is within
	//stepUp of it. false if there is none
	bool floorNear(int _x, int _y, double _px, double _py, double _height, double& _floor) const;
	//(the cave view) whether someone at a height on a tile is in a cave: on one of its caves' floors (within stepUp),
	//with rock over their head. a cave's mouth, open above, isn't
	bool inCave(int _x, int _y, double _height) const;
	//the cave someone there is in: its floors joined tile to tile as the player walks them (within stepUp), and the tiles
	//round them (its walls). a mask of width x depth, by rows (tile x,y at (y - 1) * width + x - 1); empty if not in a cave
	std::vector<char> caveAround(int _x, int _y, double _height) const;

	//---- what it is made of ----
	//a cell's ground, by its number in the palette (0: nothing)
	std::uint8_t cell(int _x, int _y, int _z) const;
	void setCell(int _x, int _y, int _z, std::uint8_t _ground);
	//the number a ground has in this terrain's palette (adding it if it isn't there yet). at most 255
	std::uint8_t groundNumber(const std::string& _key);
	//a palette number's ground: "" for 0 or one not in it
	const std::string& groundKey(std::uint8_t _number) const;
	const std::vector<std::string>& palette() const { return grounds; }
	//the highest cell with something in it, + 1 (0: nothing in the column)
	int columnTop(int _x, int _y) const;
	//anything in the column within half steps _from.._to - 1
	bool solidWithin(int _x, int _y, int _from, int _to) const;
	//anything in it at all
	bool hasGround(int _x, int _y) const { return columnTop(_x, _y) > 0; }
	//(making it) fills a tile's column with a ground up to its top as drawn (topOf), from _from up
	void fillColumn(int _x, int _y, std::uint8_t _ground, int _from = 0);
	//a column's foot: the half step its rock starts at (open space under it). 0 outside the terrain
	int bottomOf(int _x, int _y) const;
	void setBottom(int _x, int _y, int _z);

	//goes up whenever the shape or the cells change (what is drawn of it is made again)
	std::uint64_t revision() const { return rev; }
	void changed() { rev++; }

	//---- what lies on it: small craters and stones, which are only looks (terrainView.h places them) ----
	//the number they are placed by: the same number, the same places
	std::uint32_t detailSeed() const { return detail; }
	void setDetailSeed(std::uint32_t _seed) { detail = _seed; }
	//a tile's cleared away, for good: something was built or landed there, or its ground was cut or filled. true if it
	//wasn't already. (it isn't a change of the ground: what is drawn of it is made again round there only)
	bool clearDetail(int _x, int _y);
	bool detailCleared(int _x, int _y) const { return inside(_x, _y) && !clearedMask.empty() && clearedMask[size_t(_y - 1) * size_t(w) + size_t(_x - 1)] != 0; }
	//every tile cleared, in the order they were
	const std::vector<sf::Vector2i>& clearedTiles() const { return cleared; }

	//its file: the size, the palette (ground keys), the corners, the columns' feet and the cells (each column's runs),
	//then what lies on it (its number and the tiles cleared) and its water, rivers and sea (a file from before either has none, and is read as it was).
	//false, and why, if it can't be written or read (a file from before the feet were kept: all on the floor)
	bool save(const std::string& _file, std::string& _error) const;
	bool load(const std::string& _file, std::string& _error);
	//two terrains the same (the tests)
	bool sameAs(const terrain& _other) const;

private:
	int w = 0, d = 0, h = 0;
	std::vector<std::int16_t> corners;   //(w + 1) x (d + 1), by rows
	std::vector<std::int16_t> bottoms;   //w x d, by rows: each column's foot
	std::vector<std::uint8_t> cells;     //w x d columns of h, column by column (x along each row, rows by y)
	std::vector<std::string> grounds = { "" };
	std::uint64_t rev = 1;
	double water = 0.0;
	std::vector<river> riverList;
	sea seaIs;
	std::uint32_t detail = 0;
	std::vector<sf::Vector2i> cleared;
	std::vector<char> clearedMask;       //w x d, by rows; empty: none
	size_t cellIndex(int _x, int _y, int _z) const { return (size_t(_y - 1) * size_t(w) + size_t(_x - 1)) * size_t(h) + size_t(_z); }
};

//(the small reads, here so they inline: drawing a big site reads them millions of times)
inline int terrain::corner(int _i, int _j) const
{
	if (corners.empty())
		return 0;
	const int i = std::clamp(_i, 0, w), j = std::clamp(_j, 0, d);
	return corners.data()[size_t(j) * size_t(w + 1) + size_t(i)];
}

inline std::array<int, 4> terrain::cornersOf(int _x, int _y) const
{
	if (!inside(_x, _y))
		return { 0, 0, 0, 0 };
	return { corner(_x - 1, _y - 1), corner(_x, _y - 1), corner(_x, _y), corner(_x - 1, _y) };
}

inline int terrain::baseOf(int _x, int _y) const
{
	const std::array<int, 4> c = cornersOf(_x, _y);
	return std::min(std::min(c[0], c[1]), std::min(c[2], c[3]));
}

inline std::array<int, 4> terrain::topOf(int _x, int _y) const
{
	std::array<int, 4> c = cornersOf(_x, _y);
	const int base = std::min(std::min(c[0], c[1]), std::min(c[2], c[3]));
	for (int& v : c)
		v = base + std::min(v - base, terrainTuning::maxRise);
	return c;
}

inline std::uint8_t terrain::cell(int _x, int _y, int _z) const
{
	if (!inside(_x, _y) || _z < 0 || _z >= h)
		return 0;
	return cells.data()[cellIndex(_x, _y, _z)];
}

inline int terrain::columnTop(int _x, int _y) const
{
	if (!inside(_x, _y))
		return 0;
	const std::uint8_t* column = cells.data() + cellIndex(_x, _y, 0);
	for (int z = h - 1; z >= 0; z--)
		if (column[z] != 0)
			return z + 1;
	return 0;
}

inline bool terrain::hasGap(int _x, int _y) const
{
	const int top = columnTop(_x, _y);
	const std::uint8_t* column = top > 0 ? cells.data() + cellIndex(_x, _y, 0) : nullptr;
	for (int z = bottomOf(_x, _y); z < top; z++)
		if (column[z] == 0)
			return true;
	return false;
}

inline int terrain::bottomOf(int _x, int _y) const
{
	if (!inside(_x, _y) || bottoms.empty())
		return 0;
	return bottoms.data()[size_t(_y - 1) * size_t(w) + size_t(_x - 1)];
}

//terrain made for a purpose
namespace terrainMaker
{
	//a test patch, _size tiles square: rolling hills of rock under a skin of regolith, seams of iron rock, a ridge that
	//breaks into a cliff, a hollow, and a cave running in under a hill from the cliff's foot. the same seed, the same patch
	void testPatch(terrain& _ground, int _size, std::uint32_t _seed);

	//what an asteroid was made as (for the tests and the log)
	struct asteroidShape
	{
		double roughness = 0.0;   //0 smooth and rounded .. 1 knobbly, bumpy, its edge ragged
		int knobs = 0;            //peaks rising out of its top
		bool cave = false;        //a cave runs into it
		int rim = 0;              //the half step its rim is at: its top rises over it, its underside hangs under it
	};
	//an asteroid: a lump about _across tiles across, floating. its top rises from its rim to a dome, or (rougher) to knobs
	//and bumps; its underside hangs below the rim, deepest in the middle. made of the grounds given and their shares (the
	//largest its body, the others in seams and clusters through it, each about its share of the cells, more or less;
	//none: plain rock). now and then a cave runs in from its edge. the same seed, the same asteroid
	asteroidShape asteroid(terrain& _ground, std::uint32_t _seed, int _across, const std::vector<std::pair<std::string, double>>& _rocks);

	//a landing site on a planet's surface (content: a kind of region's surface = {...})
	struct siteShape
	{
		int size = 256;                 //tiles square
		int height = 24;                //half steps the terrain reaches up to (its decks: half as many)
		double hills = 0.5;             //0 flat plains .. 1 rugged hills
		double plateaus = 0.35;         //how much of it is raised into mesas with cliffs round them (two tiers)
		int caves = 3;                  //tunnels running into the cliffs
		std::string top = "regolith";   //its surface's skin
		int topDepth = 1;               //cells of it
		std::string rock = "rock";      //what lies under it
		std::vector<std::pair<std::string, double>> seams;   //grounds in seams through the rock, and their shares
		int craters = 0;                //large craters, shaped in its ground (away from the flat middle)
		double water = 0.0;             //the share of it under water: lakes in its low ground, and one near its middle
		int sea = 0;                    //1: the sea along one side of it; 2: all sea, with islands. no lakes or rivers then
		int rivers = 0;                 //rivers winding across it, edge to edge, the first through the lake (with water only)
		std::string shore;              //the ground at the water's edge and under it ("": as elsewhere)
		int flatRadius = 12;            //tiles: the flat ground left round its middle, where a ship can always land
	};
	//what a site was made as (for the tests and the log)
	struct siteMade
	{
		int flatHeight = 0;             //the half step (a whole deck's) the flat ground round the middle is at
		int caves = 0;                  //how many caves it has
	};
	//a landing site: hills and hollows, mesas with cliffs, caves into the cliffs, a skin of its top ground over its rock
	//with seams through it, and flat ground at a whole deck round its middle. the same seed, the same site
	siteMade site(terrain& _ground, std::uint32_t _seed, const siteShape& _shape);
}
