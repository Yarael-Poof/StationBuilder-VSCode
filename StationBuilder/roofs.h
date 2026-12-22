#pragma once
#include <SFML/System/Vector2.hpp>
#include <cstdint>
#include <memory>
#include <vector>
#include "isometricLevel.h"

class station;
class textureManager;

//a body's roofs, for when it is seen from outside (exteriorView.h): a plate over each floor with no floor on the deck above
//it, and plating along its open front sides from the walls' tops up to the roof. nothing is placed or saved: they follow
//the floors, and wear with them. their pictures are the items roof and roofEdgeUL, UR, LL and LR (content/structure.toml)
//in space every floor has one. on terrain only a floor in a room with walls all round it does, so a levelled pad or a
//platform stays open
class roofing
{
public:
	//a deck's, on small decks of their own just big enough: the plates lie a deck's height above it, the edges on it
	struct deckRoof
	{
		isometricLevel plates, edges;
		sf::Vector2i at;             //their tile 1,1 is this tile + 1,1 of the deck
		bool anyPlates = false, anyEdges = false;
	};
	//made again if the body, or the content files, changed, or it is drawn turned another way (its front sides change)
	void update(station& _station, textureManager& _textures, bool _onTerrain);
	int count() const { return int(decks.size()); }
	const deckRoof& of(int _deck) const { return *decks[size_t(_deck)]; }
	deckRoof& of(int _deck) { return *decks[size_t(_deck)]; }
	//the tile is under one, or under the floor of the deck above it
	bool over(int _deck, sf::Vector2i _tile) const;

private:
	std::vector<std::unique_ptr<deckRoof>> decks;   //(kept in place: the lighting knows decks by where they are)
	std::vector<std::vector<char>> covered;         //by deck, by tile
	std::vector<int> widths;
	std::uint64_t revision = ~std::uint64_t(0), generation = 0;
	bool terrain = false;
	int heading = 0;
};

//a wall on a tile's side (0 UL, 1 UR, 2 LL, 3 LR): its own on that edge, or its neighbour's on the edge they share. nullptr
//if there is none
const tileObject* wallOnSide(const isometricLevel& _level, sf::Vector2i _tile, int _side);
