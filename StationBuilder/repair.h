#pragma once
#include <SFML/System/Vector2.hpp>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>
#include "simulation.h"

class station;
class tileObject;

//repairs (repair.cpp). damaged things marked for repair (the repair tool, or a tile's panel) mend over game time. as
//one mends it takes its share of what its item says a full repair takes (content: repair = { iron = 10 }), from
//storage anywhere on its vessel; something listing nothing mends free. a repair short of something waits for it, and
//goes on when it is there
namespace repairTuning
{
	const double fullRepairSeconds = 10.0;   //s of game time to mend something from broken (its materials there)
}

//a thing being mended
struct repairJob
{
	int level = 0;
	sf::Vector2i tile;              //the tile it is kept on (a big machine: the tile its object is on)
	tileObject* object = nullptr;   //the thing itself (a big machine, not one of its parts)
	std::string waitingFor;         //a material it is short of ("" while it mends)
};

class repairSystem : public simulationSystem
{
public:
	explicit repairSystem(station& _station);
	void tick(double _dt) override;

	//marks every damaged thing on a tile for repair (a big machine once, whichever of its tiles). returns how many
	//it marked
	int mark(int _level, sf::Vector2i _tile);
	//the same for every tile from _a to _b (corners of a rectangle)
	int markArea(int _level, sf::Vector2i _a, sf::Vector2i _b);
	//stops the repairs on a tile
	void cancel(int _level, sf::Vector2i _tile);
	void cancelAll() { list.clear(); }
	bool marked(const tileObject* _object) const;
	const std::vector<repairJob>& jobs() const { return list; }

	//what mending an object the rest of the way takes: each material and kg
	static std::vector<std::pair<std::string, double>> costToRepair(const tileObject& _object);
	//kg of a material in storage anywhere on the vessel
	double inStore(const std::string& _material);
	//"Repair: 10 kg Iron" from broken, "Repairs free". "" if it can't be damaged (the blank tile)
	static std::string costText(const tileObject& _object, bool _fromWhereItIs);

private:
	//the thing is still where it was marked (it may have been bulldozed)
	bool stillThere(const repairJob& _job) const;
	//every storage container on the vessel (found again when the vessel changes)
	const std::vector<tileObject*>& stores();

	station* stationRef;
	std::vector<repairJob> list;
	std::vector<tileObject*> storeList;
	std::uint64_t storesRevision = ~std::uint64_t(0);
};
