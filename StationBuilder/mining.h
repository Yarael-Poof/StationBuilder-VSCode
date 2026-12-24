#pragma once
#include <SFML/System/Vector2.hpp>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>
#include "simulation.h"
#include "turning.h"

class station;
class terrain;
class tileObject;
class electricalNetwork;
class isometricLevel;
namespace sf { class RenderTarget; }

//mining (mining.cpp). a sub-surface laser (content: mining = { kg_per_s, reach }) on a ship parked beside an asteroid
//cuts it away, a cell or a few at a time: the nearest rock to it within its reach, from the top down. what is cut is
//thrown off as loose pieces of each ground's yield, for limpets to fetch (limpets.h); with too many lying about it waits
namespace miningTuning
{
	const double minimumPower = 0.05;    //share of its rated power under which it does nothing
}

//what cutting one piece out of an asteroid does to it
struct miningCut
{
	struct cornerChange { int i = 0, j = 0, height = 0; };
	struct cell { int x = 0, y = 0, z = 0; };
	std::vector<cornerChange> corners;
	std::vector<cell> cells;                               //made empty
	std::vector<std::pair<std::string, double>> yields;    //kg of each material it gives
	double kg = 0.0;                                       //the rock's mass: how long it takes
	bool empty() const { return cells.empty(); }
};

//an asteroid beside the ship: where its tile (0,0) is among the ship's, and how it is turned from the ship (turning.h; the
//ship may be parked turned); its deck + deckOffset is the ship's deck
struct miningTarget
{
	terrain* ground = nullptr;
	std::string name;
	sf::Vector2<double> corner;
	int turn = 0;
	int deckOffset = 0;
	sf::Vector2<double> toShip(sf::Vector2<double> _tile) const { return corner + turning::turnedPlace(_tile, turn); }
	sf::Vector2<double> fromShip(sf::Vector2<double> _tile) const { return turning::turnedPlace(_tile - corner, -turn); }
};

enum class miningStatus { off, broken, notParked, nothingInReach, starting, noPower, cutting, piledUp };

//a laser and what it is doing
struct miningLaser
{
	tileObject* object = nullptr;
	int level = 0;
	sf::Vector2i tile;
	miningStatus status = miningStatus::off;
	double powerShare = 0.0;            //of its rated power it gets
	double cutKg = 0.0;                 //how far through its cut it is
	miningCut cut;
	//where it cuts: a tile of the asteroid, its rock's top there (half steps), and where that is among the ship's tiles
	std::string asteroid;
	sf::Vector2i target;
	int targetTop = 0;
	sf::Vector2<double> targetAt;
	int targetDeckOffset = 0;
	double progress() const { return cut.kg > 0.0 ? cutKg / cut.kg : 0.0; }

	const terrain* plannedOn = nullptr;  //(what its cut was worked out from: only compared, never read)
	std::uint64_t plannedRevision = 0;
	sf::Vector2i plannedTile;
	bool idle = true;                    //its load is off
};

class miningSystem : public simulationSystem
{
public:
	miningSystem(station& _station, electricalNetwork* _power);
	void tick(double _dt) override;
	//finds its lasers again if the ship changed (each tick does this itself)
	void update();

	//the world says whether the ship is parked, and lists the asteroids beside it
	void setTargets(std::function<bool(std::vector<miningTarget>&)> _find) { findTargets = std::move(_find); }

	const std::vector<miningLaser>& lasers() const { return list; }
	const miningLaser* laserOf(const tileObject& _object) const;
	//what the world does with a cut's rock: throws it off as loose pieces from the top of the target's tile; and says how
	//many loose pieces there are round it already
	void setLoose(std::function<void(const miningTarget&, sf::Vector2i, int, const std::vector<std::pair<std::string, double>>&)> _throwOff,
		std::function<int(const miningTarget&, sf::Vector2i)> _count) { throwOff = std::move(_throwOff); looseNear = std::move(_count); }

	//what cutting the next piece off the top of a tile takes: its corners come down until some rock is cut, with the
	//rock of the tiles sharing them that would stand over their new tops. empty if there is no rock there
	static miningCut planCut(const terrain& _ground, sf::Vector2i _tile);
	static void apply(terrain& _ground, const miningCut& _cut);

private:
	//the nearest rock to a laser within its reach. false if there is none
	bool aim(miningLaser& _laser, double _reach, const std::vector<miningTarget>& _targets, const miningTarget*& _at) const;

	station* stationRef;
	electricalNetwork* power;
	std::function<bool(std::vector<miningTarget>&)> findTargets;
	std::function<void(const miningTarget&, sf::Vector2i, int, const std::vector<std::pair<std::string, double>>&)> throwOff;
	std::function<int(const miningTarget&, sf::Vector2i)> looseNear;
	std::vector<miningLaser> list;
	bool built = false;
	std::uint64_t seenRevision = 0;
};

//"cutting", "no power"...
const char* miningStatusName(miningStatus _status);

namespace miningView
{
	//the beams of a body's lasers that are cutting, over the deck shown: the body's tile (0,0) is at _corner among the shown
	//deck's, turned _turn eighths from it; its deck + _deckOffset is the shown deck's number. _seconds moves the flicker
	void draw(sf::RenderTarget& _target, const isometricLevel& _shown, int _shownDeck, const miningSystem& _mining, sf::Vector2<double> _corner,
		int _deckOffset, bool _uncut, float _seconds, int _turn = 0);
}
