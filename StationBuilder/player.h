#pragma once
#include <SFML/Graphics.hpp>
#include <string>
#include <vector>
#include "turning.h"

class isometricLevel;
class tileObject;
class terrain;

//the player: something that moves about a deck (a cylinder, for now), carrying an inventory, with a torch that lights a
//little of the way ahead. it is on one deck of one vessel, at a point on that deck's grid; WASD moves it (screen
//directions), walls and solid things stop it (passing:: in tileCatalogue.h), and doors and breaches let it through

//one slot of the inventory: up to 10 kg of one solid
struct inventorySlot
{
	std::string material;   //its key; "" when empty
	double kg = 0.0;
	bool empty() const { return material.empty() || kg <= 1e-9; }
};

//what the player carries: the pack, 8 slots across and 4 down (32), and the hotbar's 5 (in the top left, picked
//with 1-5), each slot holding up to 10 kg of one solid. slots are numbered the pack's first, then the hotbar's
class inventory
{
public:
	static constexpr int packColumns = 8;
	static constexpr int packRows = 4;
	static constexpr int packSlots = packColumns * packRows;
	static constexpr int hotbarSlots = 5;
	static constexpr int slotCount = packSlots + hotbarSlots;
	static constexpr double slotKg = 10.0;
	static int hotbarIndex(int _hotbarSlot) { return packSlots + _hotbarSlot; }

	inventory();
	const inventorySlot& slot(int _index) const { return slots[size_t(_index)]; }
	double amountOf(const std::string& _material) const;
	double totalKg() const;
	int usedSlots() const;
	//kg of a material that would still fit: the room left in its slots, and every empty slot (0 for anything but a solid)
	double room(const std::string& _material) const;
	//puts up to _kg of a solid in, as much as fits: topping up the slots that hold it, then the empty ones in order (the
	//pack's first). returns the kg that went in
	double add(const std::string& _material, double _kg);
	//takes up to _kg of a material out: from the last slots holding it first (the hotbar's last). returns the kg taken
	double remove(const std::string& _material, double _kg);
	//a drag from one slot to another: onto an empty slot it moves; onto the same material it tops that up (as much as
	//fits, the rest stays); onto another material the two swap
	void move(int _from, int _to);
	//half a slot's stack into an empty slot. false if _to isn't empty or there is nothing to split
	bool split(int _from, int _to);
	//puts a stack straight into a slot (loading); false if the slot is out of range, or it isn't a solid
	bool setSlot(int _index, const std::string& _material, double _kg);
	void clear();

private:
	std::vector<inventorySlot> slots;
};

//moving solids between a container (an item with storage) and the inventory, by hand
namespace carrying
{
	//up to _kg of a material from the container, as much as the inventory has room for. returns the kg moved
	double take(tileObject& _store, inventory& _carried, const std::string& _material, double _kg);
	//up to _kg of a material into the container, as much as it has room for. returns the kg moved
	double put(tileObject& _store, inventory& _carried, const std::string& _material, double _kg);
}

//where the player can go on a deck. a tile x,y covers the grid from x - 0.5 to x + 0.5 (and the same in y), so its
//centre is at whole numbers; its walls stand on its edges (0 UL the -x one, 1 UR -y, 2 LL +y, 3 LR +x)
namespace walking
{
	//what the player walks on: the deck it is on, and the decks of other bodies beside it on the region grid at the same
	//height (world.h), each with its offset (their tile + offset is this deck's tile). where this deck has nothing, the
	//player can walk on theirs
	struct ground
	{
		const isometricLevel* own = nullptr;
		std::vector<std::pair<const isometricLevel*, sf::Vector2i>> beside;
		//a body with terrain (terrain.h): the player walks on its floors (its surface and its caves' floors), not on the
		//decks' floors, and its deck follows its height (decks: how many it has). nullptr for a body with decks of floors
		const terrain* land = nullptr;
		int decks = 0;
		//bodies with terrain beside it (a planet's surface beside a landed ship): their terrain, their tile + offset is
		//this deck's tile, and what to add to a height here to have it in theirs (half steps). the player steps onto their
		//floors where they are within a step of its height
		struct landBeside
		{
			const terrain* land = nullptr;
			sf::Vector2i offset;
			double heightOffset = 0.0;
		};
		std::vector<landBeside> besideLand;
		//bodies by the player that are turned from this one (one of the two is a ship parked turned): a deck level with this
		//one, or a terrain, not both. their tile (0,0) is at corner among this deck's, turned so many eighths (turning.h)
		struct turnedBeside
		{
			const isometricLevel* deck = nullptr;
			const terrain* land = nullptr;
			sf::Vector2<double> corner;
			int turn = 0;
			double heightOffset = 0.0;   //(as landBeside's)
			sf::Vector2f toOther(sf::Vector2f _at) const { return sf::Vector2f(turning::turnedPlace(sf::Vector2<double>(_at) - corner, -turn)); }
		};
		std::vector<turnedBeside> turned;
		//on terrain, the height the player is at (half steps from deck 0's floor): of a tile's floors, it can go onto the
		//one nearest this, within terrainTuning::stepUp (terrain::floorNear)
		double height = 0.0;
		ground(const isometricLevel& _own) : own(&_own) {}
	};
	//the height (half steps from deck 0's floor) of the floor the player stands on at a point: on terrain, the floor
	//nearest _ground.height there (or _ground.height if there is none); else the deck's floor (0)
	double heightAt(const ground& _ground, sf::Vector2f _at);
	//the tile to start on, on a body with terrain: the standable tile nearest the middle of its grid. (0, 0) if none
	sf::Vector2i startOnLand(const ground& _ground);
	//a tile the player can be on: in the deck's area, floored (or a frame, or a walkway out in the open: a passable thing
	//mounted outside, as the docking jetty and collar are), and nothing on it that stops it (or, where the deck has
	//nothing, the same on a deck beside it)
	bool walkable(const ground& _ground, sf::Vector2i _tile);
	//the same, for a point of the tile (on terrain the floor's height varies over a tile)
	bool walkableAt(const ground& _ground, sf::Vector2i _tile, sf::Vector2f _at);
	//a wall that stops the player on that edge of the tile (not a door, not broken through), on any of the decks
	bool wallOn(const ground& _ground, sf::Vector2i _tile, int _side);
	//a wall that stops the player between a tile and its neighbour on _side (on either tile's edge)
	bool wallBetween(const ground& _ground, sf::Vector2i _tile, int _side);
	//the player, a circle _radius tiles across the middle, fits there: every tile it is over walkable, and no wall that
	//stops it within _radius
	bool fits(const ground& _ground, sf::Vector2f _at, float _radius);
	//which deck the player stands on at a point: -1 its own, else the number of the deck beside it (in ground::beside), or
	//past those, beside.size() + the number of the terrain beside it (in ground::besideLand), or past those the number in
	//ground::turned
	int deckUnder(const ground& _ground, sf::Vector2f _at);
	//the tiles a circle is over, in drawing order (rows, then along them)
	std::vector<sf::Vector2i> tilesUnder(const isometricLevel& _level, sf::Vector2f _at, float _radius);
	//where a new player starts on a deck: the walkable tile nearest a container (to fill the inventory from), else the one
	//nearest the middle of the deck's floors; or the one nearest _near. (0, 0) if nowhere is walkable
	sf::Vector2i startTile(const isometricLevel& _level, const sf::Vector2i* _near = nullptr);
	//a way on the screen (x right, y down) as a way on the grid of a deck drawn at that heading (turning.h); its length kept
	sf::Vector2f screenToGrid(sf::Vector2f _screen, int _heading = 0);
}

class player
{
public:
	static constexpr float radius = 0.22f;       //tiles (a tile is 2 m)
	static constexpr float speed = 2.2f;         //tiles a second
	//its torch: a cone of light the way it faces, a little way ahead
	static constexpr float torchReach = 4.5f;    //m
	static constexpr float torchHalfAngle = 0.62f;  //radians either side

	int vessel = 0;                  //which vessel it is on (the world's numbering: 0 the station)
	int deck = 0;
	double height = 0.0;             //on terrain: the floor it stands on, half steps from deck 0's floor (its deck follows it)
	sf::Vector2f position;           //on the deck's grid, in tiles (a tile's centre at whole numbers)
	sf::Vector2f facing = sf::Vector2f(0.7071f, 0.7071f);   //the way it last moved, on the grid (towards the screen)
	bool torch = false;
	int inHand = 0;                  //the hotbar slot picked (0..4)
	bool placed = false;             //put on a deck yet
	inventory carried;

	//puts it on a deck at its start (walking::startTile); false if nowhere there is walkable
	bool placeAtStart(int _vessel, int _deck, const isometricLevel& _level, const sf::Vector2i* _near = nullptr);
	//puts it on a body with terrain (walking::startOnLand), on the deck its surface is at; false if nowhere is standable
	bool placeOnLand(int _vessel, const walking::ground& _ground);
	//the deck its height is on, on a body with terrain (within the deck count)
	int deckAt(const walking::ground& _ground) const;
	//moves it for _seconds the way _screenWay points (x right, y down; a length up to 1), stopped by walls and solid
	//things and sliding along them. if it is somewhere it doesn't fit (something was built on it) it moves freely until
	//it does. true if it moved
	bool walk(const walking::ground& _ground, sf::Vector2f _screenWay, float _seconds);
	sf::Vector2i tile() const;
	//close enough to use what is on a tile: on it or next to it (diagonals too), on that vessel and deck
	bool reaches(int _vessel, int _deck, sf::Vector2i _tile) const;
	//the same for a big machine: next to any of its tiles
	bool reaches(int _vessel, int _deck, const std::vector<sf::Vector2i>& _tiles) const;
};

//the player's pictures: a cylinder seen from the game's angle, made when the game starts, one frame for each of 8 ways
//it can face (its lens on the side it faces). with each, the maps the lighting needs: the way each pixel faces (and how
//high it is), and what glows (a status light on top, and the lens while the torch is on)
class playerArt
{
public:
	static constexpr int frames = 8;
	static constexpr int frameWidth = 32;
	static constexpr int frameHeight = 48;
	static constexpr float baseX = 16.f;      //the middle of its base in a frame, px
	static constexpr float baseY = 40.f;
	static constexpr float bodyRadius = 10.f; //px across the screen, either side
	static constexpr float bodyHeight = 26.f; //px
	static constexpr float lensHeight = 17.f; //px above the floor: where the torch shines from

	//makes the textures (needs the window's OpenGL context). false if they couldn't be made
	bool make();
	bool ready() const { return made; }
	sf::Texture colours, normals, glowLit, glowDark;
	//the frame for a way on the grid
	static int frameFor(sf::Vector2f _facing);
	static sf::IntRect frameRect(int _frame) { return sf::IntRect(_frame * frameWidth, 0, frameWidth, frameHeight); }

private:
	bool made = false;
};
