#pragma once
#include <SFML/Graphics.hpp>
#include "textureManager.h"
#include "tile.h"
#include "engineMacros.h"
#include <stdlib.h>
#include <string>
#include <cstdint>
class terrain;

//something that moves about a deck (the player), drawn in among its tiles: after the tile `after` (the last, in drawing
//order, of the tiles it is over), then the front walls of each tile it is over drawn again, in front of it
struct deckFigure
{
	const sf::Drawable* drawable = nullptr;
	sf::Vector2i after;
	std::vector<sf::Vector2i> over;
	sf::Vector2f foot;          //where it stands on the deck's floor, on the deck's own picture (for what is before a turned ship)
	bool footKnown = false;
};

class isometricLevel;
class terrainMesh;

//a deck drawn with others on one grid (the deck on screen, and the bodies beside it on the region grid): its tile +
//offset is the first deck's tile; it is drawn moved by `moved`; builtOnly: only what is built (not its blank tiles);
//figure: who stands on it (the player), or nullptr; ground: its body's terrain as seen from it (terrainView.h), or
//nullptr. a row's terrain is drawn in runs, each tile's before anything on that tile of the row
struct gridDeck
{
	isometricLevel* level = nullptr;
	sf::Vector2i offset;
	sf::Transform moved;
	bool builtOnly = false;
	const deckFigure* figure = nullptr;
	const terrainMesh* ground = nullptr;
	int grid = 0;        //decks turned another way than the others are on a grid of their own (paintParts)
	float lift = 0.f;    //its floor over the shown deck's, px
};
//the drawing order of decks on several grids (ships parked turned, beside what is square to the region's grid). the decks of
//a grid are drawn row by row of it together. a turned ship is drawn whole, between what of the unturned grid is behind it and
//what is in front: that grid is drawn in slices, one more than there are turned ships. with one grid there is one part, all of it
class paintParts
{
public:
	struct item { const isometricLevel* level; sf::Vector2i offset; const sf::Transform* moved; int grid; float lift; };
	paintParts(const std::vector<item>& _decks);
	struct part
	{
		std::vector<size_t> decks;   //of those given, in their order
		int slice = -1;              //only these tiles of its grid (sliceOf); -1: all of them
	};
	const std::vector<part>& list() const { return parts; }
	//which slice a tile of the unturned grid is in: what stands on it, or (_ground) its terrain, which is behind a ship unless
	//it is clear of it (it lies under a ship landed on it). along a row it never goes down
	int sliceOf(int _x, int _y, bool _ground = false) const;
	//of a row, the tiles from _left to _right that are in a slice (_from > _to: none)
	void rowOf(int _slice, int _y, int _left, int _right, int& _from, int& _to, bool _ground = false) const;
	//which one somebody standing at a place on the screen is in (at the shown deck's floor)
	int sliceAt(sf::Vector2f _at, bool _ground = false) const;
private:
	//a turned ship on the screen: down its middle (or its near edge), from its left end to its right, what is above is
	//behind it
	struct line
	{
		sf::Vector2f corners[4];
		float left = 0.f, right = 0.f, middle = 0.f;
		float at(float _x, bool _nearEdge) const;
	};
	std::vector<line> ships;         //the farthest first
	sf::Vector2f corner;             //where the unturned grid's tile (0,0) is on the screen
	std::vector<part> parts;
};
//draws decks together, row by row of the grid they share, so their sprites overlap as one deck's do
void drawDecksTogether(sf::RenderWindow& _window, const std::vector<gridDeck>& _decks);
//(culling) the tiles of a deck that can show in a world rectangle, as tiles of the grid it is drawn on (its tile +
//_offset): a box round them, _margin world px wider all round for what is drawn up or down from its tile (raised
//ground, tall things, ground under the floor). the deck is drawn moved by _moved
void tilesSeen(const isometricLevel& _level, const sf::Transform& _moved, sf::Vector2i _offset, sf::FloatRect _rect, float _margin, int& _left,
	int& _top, int& _right, int& _bottom);
//how far past the screen's edges things on a tile can be drawn from it: tall sprites; terrain adds how far its ground
//rises above or falls below the deck it is seen from (terrainMesh::reachPx)
const float drawMargin = 160.f;

//direction chars: 0 = UL, 1 = UR, 2 = LL, 3 = LR
class isometricLevel
{	

public:
	isometricLevel();
	isometricLevel(textureManager* _textureMaster,float _levelSizeW = 1.f, float _levelSizeH = 1.f, float _tileSize = 10.f);
	~isometricLevel();
	//(moved, not copied, when the station's list of decks grows: a site's decks are big)
	isometricLevel(const isometricLevel&) = default;
	isometricLevel& operator=(const isometricLevel&) = default;
	isometricLevel(isometricLevel&&) noexcept = default;
	isometricLevel& operator=(isometricLevel&&) noexcept = default;
	void addFloor(sf::Vector2f _atWorldPosition);
	void addFloor(float _worldX, float _worldY);
	void addWall(sf::Vector2f _atWorldPosition, char _direction);
	void addWall(float _worldX, float _worldY, char _direction);
	void fillFloors();//fill entire level with floors
	//false if the tile's rules refuse the object. _settings (as saved, e.g. "c=9", "r=1") are applied before it is
	//placed. a machine bigger than one tile is placed with _tileCoords at its middle, over every tile of its footprint
	bool addObjectToTile(sf::Vector2f _tileCoords, std::string _textureKey, const std::string& _settings = "");
	//would the tile (every tile of a big machine's footprint, turned as _settings say) take an object of this key right
	//now? nothing is changed
	bool canAddToTile(sf::Vector2f _tileCoords, const std::string& _textureKey, const std::string& _settings = "");
	//the tiles a placed machine covers (just its own tile for anything one tile big)
	std::vector<sf::Vector2i> machineTiles(const tileObject& _machine) const;
	//removes a placed machine from every tile it covers, and deletes it and its parts
	void removeMachine(tileObject* _machine);
	//after a level is loaded: each machine learns its footprint, each big one gets its parts on its other tiles (one that
	//no longer fits is removed, with a message), and each gets its picture for its turn
	void attachMachines();
	//gives every placed object its picture again (after the content files are reloaded): machines fitted to their footprint
	void refreshSprites();
	//would the tile take an object of this key in place of _old (one of its fixtures)? nothing is changed
	bool canReplaceOnTile(sf::Vector2f _tileCoords, const tileObject* _old, const std::string& _textureKey);
	//swaps the fixture _old on the tile for a new object of this key (with _settings applied, as saved), in the same
	//place in the draw order. _old is deleted. false (nothing changed) if the tile's rules refuse it
	bool replaceObjectOnTile(sf::Vector2f _tileCoords, tileObject* _old, const std::string& _textureKey, const std::string& _settings = "");
	//false if there was nothing to remove. _underFloor: only what runs under the floor (the subfloor view's bulldozer)
	bool removeTopObjectFromTile(sf::Vector2f _tileCoords, bool _underFloor = false);
	sf::Vector2f tileWorldPosition(sf::Vector2f _tileCoords);//world position of a tile sprite's top left corner

	//where the middle of the floor diamond sits inside a tile's 64x64 sprite. sprites are drawn from their
	//top left corner and the diamond fills rows 30-62 of the lower half (widest at rows 46-47)
	static constexpr float diamondCentreX = 32.f;
	static constexpr float diamondCentreY = 46.5f;
	//world position of the middle of a tile's floor diamond (1-based tile coords), for drawing things on a tile
	sf::Vector2f tileCentreWorld(sf::Vector2f _tileCoords) const;
	//the tile whose floor diamond contains a world point, as 1-based tile coords. this is the exact inverse of
	//how tiles are laid out, so anywhere inside a diamond picks that tile. it can be outside the level: check isInLevel
	sf::Vector2i tileAtWorld(sf::Vector2f _world) const;
	//the same without rounding: where a point on the screen is on the grid (a tile's centre at whole numbers)
	sf::Vector2f gridAtWorld(sf::Vector2f _world) const;
	//true if 1-based tile coords are inside this level
	bool isInLevel(sf::Vector2i _tileCoords) const;
	//draws the deck turned (turning.h), with the ship it belongs to: from then on tileCentreWorld and tileAtWorld are the
	//turned deck's, and every sprite is in its place there, with its picture for that heading. nothing but the drawing
	//changes. true if it turned (its line pieces need lineArt::update again then)
	bool turnTo(int _heading);
	int getHeading() const { return heading; }
	//shows what has pictures cut low (tileTypeInfo::cutArt) by them, or whole again. only the drawing changes
	void cutLow(bool _cut);
	bool isCutLow() const { return cut; }
	//the corners of some tiles on the screen, from _first to _last, clockwise from the highest (the upper left one on an
	//odd heading)
	void outline(sf::Vector2i _first, sf::Vector2i _last, sf::Vector2f _corners[4]) const;
	//the ends of one side of a tile on the screen
	void sideEnds(sf::Vector2i _tile, int _side, sf::Vector2f& _a, sf::Vector2f& _b) const;
	//something as it would look placed with its upper tile (or its one tile) there, on the deck as it is turned; it isn't
	//placed, and may be off the deck. the build menu's and the blueprints' ghosts
	tileObject ghostOf(const std::string& _key, const std::string& _settings, sf::Vector2i _origin) const;
	//what a tile draws, in its order (_visit(tileObject*)). a big machine comes with the last of its tiles
	//to be drawn, whichever one it stands on
	template <typename F>
	void eachOnTile(sf::Vector2i _tile, F&& _visit) const
	{
		const tile& t = levelTiles[size_t(coords2TileIndex(_tile.x, _tile.y))];
		t.forEachObjectTurned(heading, [&](tileObject* _object) {
			if (!isBig(*_object))
				_visit(_object);
			else if (lastTileOf(_object->machine()) == _tile)
				_visit(&_object->machine());
		});
	}
	void drawTile(sf::RenderWindow& _window, sf::Vector2i _tile, const sf::RenderStates& _states, bool _builtOnly) const;
	void clearAll();
	bool addEdgeWall(char _direction);//only for square levels return 0 if called on nonsquare level
	void draw(sf::RenderWindow&  _window, const deckFigure* _figure = nullptr);//add all the level's tiles to the window (and the player among them)
	//only what is built (no blank tiles), moved by _states' transform: a docked ship drawn beside a station
	void drawBuilt(sf::RenderWindow& _window, const sf::RenderStates& _states);
	void printTileInfos();//print dump all the objects on every tile of the level (verbose)
	void printTileInfo(sf::Vector2f _tileCoords);//show the objets present on the specific tile
	void drawTilePositionDebug(const sf::RenderWindow& _window);//overlay tile index + world coords labels (call between ImGui::SFML::Update and Render)
	void setTextureManager(textureManager* _textureMaster);
	float getSizeW() const;
	float getSizeH() const;
	float getTileSize() const;
	void setSizeW(float _sizeW);
	void setSizeH(float _sizeH);
	void setTileSize(float _tileSize);

	sf::Vector2f isoToCart(sf::Vector2f _cart);
	sf::Vector2f cartToIso(sf::Vector2f _iso);
	std::vector<tile> levelTiles;//where our tiles are
	void setLevelOpacity(int _alphaAmount);
	void setTileColour(sf::Vector2f _tileCoords, sf::Color _colour);
	void clearTileColour();
	void setZOffset(float _zOffset);
	int	 coords2TileIndex(sf::Vector2f _tileCoords) const;
	int	 coords2TileIndex(int _tileX, int _tileY) const;

	//change tracking for the simulations: the revision changes whenever an object is added to or removed
	//from this level, so a network built from it knows when it must be rebuilt. code that edits levelTiles
	//directly should call markChanged() afterwards
	std::uint64_t getRevision() const;
	void markChanged();
	//changes one of an object's settings (an object on this level) and marks the level changed if the value
	//actually changed, so the simulations pick it up. returns true if it changed
	bool changeObjectSetting(tileObject* _object, const std::string& _key, double _value);
	//sets an object's damage (0..1, see tileObject::damage) and tells the simulations: the level is marked changed when
	//its damage crosses a tenth, or it breaks, or it is mended (so a repair going in small steps doesn't rebuild the
	//networks every tick). returns true if it was marked
	bool setDamage(tileObject* _object, double _damage);
	//a new, never used before revision number (shared by every level and the station)
	static std::uint64_t newRevision();
	//the tiles with something built on them (a floor, a wall or a fixture; indices into levelTiles, in order), found
	//again when the revision changes: a big site's decks are mostly bare, so what scans a deck for what is on it scans these
	const std::vector<int>& builtTiles() const;

	//the deck's area: where on it things can be built. every deck uses the station's whole grid, so they line up (a
	//riser on tile 5,6 meets the one on 5,6 of the deck above); the area is what makes one deck small, another large,
	//and either any shape. no area set (an old save): all of it. tiles outside it aren't drawn
	bool inArea(sf::Vector2i _tile) const;
	void setArea(sf::Vector2i _tile, bool _buildable);
	bool hasWholeArea() const { return area.empty(); }
	int areaCount() const;
	//the area as text: a line per row, '#' for a tile in it and '.' for one that isn't. read back with applyAreaText
	//(false, and nothing changed, if it doesn't fit this level)
	std::string areaText() const;
	bool applyAreaText(const std::string& _text);
	//a floor on the tile: it is inside the hull (the floors built are the station's shape)
	bool hasFloor(sf::Vector2i _tile) const;
	//the deck directly below (kept up to date by the station), whose roofs things can be mounted on. nullptr for the lowest
	void setLevelBelow(const isometricLevel* _below) { below = _below; }
	const isometricLevel* levelBelow() const { return below; }
	//the terrain of the body this deck is on (an asteroid's, a planet's surface), and which of its decks this is (kept up
	//to date by the station): rock reaching into the deck's height on a tile keeps anything from being built there
	//(the levelling tool cuts it away first). rock below the deck's floor doesn't: a floor can stand over lower ground
	void setGround(const terrain* _ground, int _deck) { ground = _ground; groundDeck = _deck; }
	const terrain* groundUnder() const { return ground; }
	bool rockIn(sf::Vector2i _tile) const;
	//its body's water under a tile: nothing is built over it, on any deck
	bool waterUnder(sf::Vector2i _tile) const;
	//would something mounted outside, covering these tiles, be held on: beside the hull (a floored tile next to one of
	//them, on this deck) or on a roof (a floor directly below one of them, on the deck below)
	//(_corners: or at a corner of it, as plating is)
	bool mountedOutside(const std::vector<sf::Vector2i>& _tiles, bool _corners = false) const;

protected:
	//its picture, in its place on the tile
	void fit(tileObject& _object, sf::Vector2i _tile) const;
	static bool isBig(const tileObject& _object);
	sf::Vector2i lastTileOf(const tileObject& _machine) const;
	int heading = 0;
	bool cut = false;                  //see cutLow
	std::uint64_t revision = newRevision();
	mutable std::vector<int> builtList;          //builtTiles, as at builtListRevision
	mutable std::uint64_t builtListRevision = 0;
	std::vector<char> area;                  //see inArea: one per tile (1 = in it), or empty for all of it
	const isometricLevel* below = nullptr;
	const terrain* ground = nullptr;
	int groundDeck = 0;

	float levelSizeW;
	float levelSizeH;
	float tileSize;
	textureManager* textureMaster;
};

