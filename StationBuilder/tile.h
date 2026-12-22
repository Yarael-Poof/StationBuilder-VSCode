#pragma once
#include <SFML/Graphics.hpp>
#include <list>
#include <vector>
#include <iostream>
#include "tileObject.h"
#include "engineMacros.h"
#include "textureManager.h"
#include "turning.h"

//this a tile, one cell of the map. it has a position in the grid system of the map and holds
//tileObjects (sprites) in fixed slots:
//  background: the blank grid sprite, always present, never stacks
//  floor:      at most 1
//  walls:      at most 1 per edge, 4 slots indexed by wallEdge (0 UL, 1 UR, 2 LL, 3 LR)
//  fixtures:   any number (lights, cables...), but only on a floor or a wall. cables are kept ahead of
//              the other fixtures in the list, so they draw underneath them
//objects are drawn in that order, so fixtures always sit on top of walls and floors
class tile
{
public:
	tile();
	//_tileObjectCSVList "": a bare tile, with no background object (decks over terrain: thousands of tiles drawn
	//built-only); anything else: the blank background, then what the list names
	tile(sf::Vector2f _worldPosition, textureManager* _textureMaster,std::string _tileObjectCSVList = "empty");
	~tile();
	float tileSize = 64;

	//would an object in this slot be accepted right now? nothing is changed
	bool canPlace(tileLayer _layer, int _wallEdge) const;
	//would an object of this type be accepted right now: its slot is free, and it isn't a second cable (or cable
	//riser), a second pipe (or pipe riser) or a second air duct riser on the tile (one of each: the networks have one
	//node per tile, so two couldn't stay apart). _underFloor: placed under the floor (subfloor.h in tileCatalogue.h):
	//it needs a floor, and takes no room on it (a big machine can stand over it), but still counts as the tile's cable,
	//pipe or tube
	bool canPlace(const tileTypeInfo& _type, bool _underFloor = false) const;
	//the same, as if _replacing (a fixture on this tile) were gone: could it be swapped for one of this type
	bool canPlaceInstead(const tileTypeInfo& _type, const tileObject* _replacing, bool _underFloor = false) const;
	//puts the object in its slot if the placement rules allow it. returns false otherwise,
	//and the caller keeps ownership of the object
	bool placeObject(tileObject* _object);
	//swaps the fixture _old for _replacement in the same place in the draw order, and deletes _old. false (nothing
	//changed, the caller keeps _replacement) if _old isn't a fixture on this tile or the rules refuse _replacement
	bool replaceFixture(tileObject* _old, tileObject* _replacement);
	void removeTileObject(tileObject* _object);
	//deletes the topmost object: fixtures, then walls, then the floor (taking what runs under it with it). _underFloor:
	//only what runs under the floor (the last placed first). false if there is nothing to take
	bool removeTopObject(bool _underFloor = false);
	void clearTile();
	//what a tile draws, given in its order (isometricLevel::eachOnTile), damaged things with the damage look. _background: its
	//blank grid too. (the subfloor view, subfloor::shown: what runs under the floor drawn, everything else faint; else what
	//runs under the floor isn't drawn)
	static void drawObjects(sf::RenderWindow& _window, const std::vector<tileObject*>& _objects, const sf::RenderStates& _states, bool _background);
	//its front walls (LL and LR, on a deck that isn't turned) again: drawn over something standing on the tile (the player),
	//which they are in front of
	void drawFrontWalls(sf::RenderWindow& _window, const sf::RenderStates& _states, int _heading = 0) const;
	//the wall on an edge (0 UL, 1 UR, 2 LL, 3 LR), or nullptr
	const tileObject* wallAt(int _edge) const { return _edge >= 0 && _edge < 4 ? wallSlots[_edge] : nullptr; }
	void printAllObjectsInTile();
	void setTileObjectColour(sf::Color _colour);
	sf::Vector2f getRootObjectCoords() const;//the world position of the background sprite
	//every object on this tile, in draw order (background, floor, walls, fixtures)
	std::vector<tileObject*> allObjects() const;
	//a floor on it: it is inside the hull. no floor (a bare tile, or a frame): open to space, where outside items mount
	bool hasFloor() const;
	//a frame on it: open structure outside the hull, which holds cables, pipes, tubes and outside items
	bool hasFrame() const;
	//a solid floor on it: a block of rock (an asteroid's), with nothing on it
	bool hasSolid() const;
	//anything on it but its blank background
	bool hasAnything() const { return floorSlot || hasAnyWall() || !fixtureSlots.empty(); }
	//calls _visit(tileObject*) for every object, in the same order as allObjects(), without building a list
	//(the simulations scan every tile of the station when it changes, so this matters on big stations)
	template <typename F>
	void forEachObject(F&& _visit) const
	{
		if (backgroundSlot)
			_visit(backgroundSlot);
		if (floorSlot)
			_visit(floorSlot);
		for (tileObject* wall : wallSlots)
		{
			if (wall)
				_visit(wall);
		}
		for (tileObject* fixture : fixtureSlots)
			_visit(fixture);
	}

	//the same in drawing order, on a deck at a heading (turning.h): the walls at the back, what stands on the tile, and the
	//walls in front of it
	template <typename F>
	void forEachObjectTurned(int _heading, F&& _visit) const
	{
		if (backgroundSlot)
			_visit(backgroundSlot);
		if (floorSlot)
			_visit(floorSlot);
		const int* sides = turning::sidesInOrder(_heading);
		for (int i = 0; i < 4; i++)
			if (wallSlots[sides[i]] && !turning::inFront(sides[i], _heading))
				_visit(wallSlots[sides[i]]);
		for (tileObject* fixture : fixtureSlots)
			_visit(fixture);
		for (int i = 0; i < 4; i++)
			if (wallSlots[sides[i]] && turning::inFront(sides[i], _heading))
				_visit(wallSlots[sides[i]]);
	}
	//where its objects' sprites are placed (their fitting is the level's: isometricLevel::turnTo)
	void setRoot(sf::Vector2f _root) { root = _root; }

protected:
	bool hasAnyWall() const;
	tileObject* backgroundSlot = nullptr;
	sf::Vector2f root;                 //where its objects' sprites are placed (the background's place)
	tileObject* floorSlot = nullptr;
	tileObject* wallSlots[4] = { nullptr, nullptr, nullptr, nullptr };
	std::list<tileObject*> fixtureSlots;
	//the actual objects are stored in our main level class
	//implement alpha blending between each tileObject at some point
};
