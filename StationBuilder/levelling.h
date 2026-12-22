#pragma once
#include <SFML/System/Vector2.hpp>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include "simulation.h"

class station;
class terrain;
class tileObject;

//levelling (levelling.cpp): terrain tiles marked with the levelling tool (G) are cut or filled, one at a time, to the
//whole deck nearest them, so floors can be built there. cutting puts each ground's yield (content: yields = "rock") into
//containers; filling takes it back out. corners are shared, so where two levelled terraces meet the higher stays flat
//and the lower one's edge tile slopes up to it (a ramp: walkable, not built on)
namespace levellingTuning
{
	const double kgPerSecond = 2500.0;   //rock moved each second of game time
}

//what levelling a tile does: its corners, the cells cut and filled (its own column and its neighbours', where the
//corners they share move), and the materials that moves
struct levelPlan
{
	struct cornerChange { int i = 0, j = 0, height = 0; };
	struct cellChange { int x = 0, y = 0, z = 0; std::uint8_t ground = 0; };   //ground 0: cut
	struct move { std::string material; double kg = 0.0; bool cut = true; };   //cut: into storage, fill: out of it
	int height = 0;                    //the half step it is levelled to (a whole deck's)
	std::vector<cornerChange> corners;
	std::vector<cellChange> cells;
	std::vector<move> moves;           //one per material and way
	std::string problem;               //why it can't be done ("" if it can)
	double cutKg() const;
	double fillKg() const;
};

//a tile being levelled
struct levelJob
{
	sf::Vector2i tile;
	bool started = false;
	levelPlan plan;              //made when it starts (from the terrain then)
	std::vector<double> moved;   //kg of each of the plan's moves done
	std::string waitingFor;      //the material (key) it waits for ("" while it goes on)
	bool waitingForRoom = false; //it waits for room to put it in, not for some of it
	double progress() const;     //0..1
};

class levellingSystem : public simulationSystem
{
public:
	explicit levellingSystem(station& _station);
	void tick(double _dt) override;

	//the terrain it levels (none: nothing to do)
	void setGround(terrain* _ground) { ground = _ground; list.clear(); }
	//more containers it may use than its own body's (the ships landed or parked beside it)
	void setMoreStores(std::function<void(std::vector<tileObject*>&)> _more) { moreStores = std::move(_more); }

	//marks a tile to be levelled: false if it has no ground, is flat at a deck already, or is marked
	bool mark(sf::Vector2i _tile);
	//every tile from _a to _b (corners of a rectangle). returns how many it marked
	int markArea(sf::Vector2i _a, sf::Vector2i _b);
	void cancel(sf::Vector2i _tile);
	//(loading) a job as it was saved: its tile, and if it had started, the kg of each material moved so far (none: not
	//started). its plan is made again from the terrain, which hasn't changed since. false if it can't be done now
	bool restore(sf::Vector2i _tile, const std::vector<levelPlan::move>& _moved);
	void cancelAll() { list.clear(); }
	bool marked(sf::Vector2i _tile) const;
	const std::vector<levelJob>& jobs() const { return list; }
	//why the last job was dropped ("" if none was), and once read it is cleared
	std::string takeProblem();

	//what levelling a tile would do now (the tooltip's estimate, and a job as it starts). filling uses the ground at the
	//top of the column if its yield is in storage, or else another ground of the terrain whose yield is
	levelPlan plan(sf::Vector2i _tile) const;
	//a tile flat at a whole deck (already level)
	bool level(sf::Vector2i _tile) const;
	//kg of a material in the containers it may use
	double inStore(const std::string& _material) const;
	//every container on a body's decks
	static void storesOn(station& _station, std::vector<tileObject*>& _list);

private:
	void apply(const levelPlan& _plan);
	std::vector<tileObject*> stores() const;

	station* stationRef;
	terrain* ground = nullptr;
	std::function<void(std::vector<tileObject*>&)> moreStores;
	std::vector<levelJob> list;
	std::string problem;
};
