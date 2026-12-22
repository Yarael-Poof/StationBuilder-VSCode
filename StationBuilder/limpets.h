#pragma once
#include <SFML/System/Vector2.hpp>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>
#include "simulation.h"

class tileObject;
class isometricLevel;
class textureManager;
class world;
struct vessel;
namespace sf { class RenderTarget; }

//what comes off an asteroid (limpets.cpp): loose pieces a mining laser throws up, floating in their region, and the
//limpets that fetch them. a limpet is a small drone living on its bay (content: limpet = { carry_kg, speed, reach,
//battery_s }): it needs nothing from its ship, not even power. it flies over the ground and the ship, turning in eighths,
//to the nearest loose piece, takes hold of it, and brings it back into the ship's containers
namespace limpetTuning
{
	const double pieceKg = 4000.0;       //the most in one loose piece, unless a cut is too big for that (mostPieces)
	const int mostPieces = 8;            //of one material from one cut
	const int pileLimit = 12;            //loose pieces round a laser's target it stops at, until some are fetched
	const double pileRadius = 16.0;      //tiles
	const double throwSeconds = 3.0;     //a piece's drift from the cut to where it floats
	const double clearance = 2.0;        //half steps it flies over what is under it
	const double climb = 5.0;            //half steps/s
	const double workSeconds = 1.0;      //taking hold of a piece, and letting go of it
	const double chargeRate = 4.0;       //seconds of flight its own cells give back for each second on its bay
	const double bayTop = 0.5;           //half steps: its bay's top over the deck
}

//a loose piece: on its region's grid (whole numbers are the tiles' middles), its height in half steps over the grid's deck 0
struct orePiece
{
	int id = 0;
	int region = 0;
	sf::Vector2<double> at;
	double height = 0.0;
	std::string material;
	double kg = 0.0;
	//thrown up from a cut: where from, and when (game seconds). at and height are where it comes to rest
	sf::Vector2<double> from;
	double fromHeight = 0.0;
	double thrown = -1e9;
	bool settled(double _now) const { return _now - thrown >= limpetTuning::throwSeconds; }
	void placeAt(double _now, sf::Vector2<double>& _at, double& _height) const;
};

class orePieces
{
public:
	const std::vector<orePiece>& all() const { return list; }
	orePiece* find(int _id);
	int add(orePiece _piece);
	void remove(int _id);
	void clear() { list.clear(); }
	int countNear(int _region, sf::Vector2<double> _at, double _radius) const;
private:
	std::vector<orePiece> list;
	int nextId = 1;
};

enum class limpetStatus { off, broken, notParked, nothingLoose, charging, noRoom, going, taking, returning, unloading };

struct limpet
{
	tileObject* bay = nullptr;
	int level = 0;
	sf::Vector2i tile;           //its bay's
	limpetStatus status = limpetStatus::off;
	bool out = false;            //off its bay
	double battery = -1.0;       //seconds of flight left (below 0: not set yet, full)
	int region = 0;
	//where it is, as a piece is; and where it was a tick ago, for drawing between them
	sf::Vector2<double> at, was;
	double height = 0.0, wasHeight = 0.0;
	int heading = 0;             //eighths of a turn from the grid's x (the lower right) towards its y (the lower left)
	int piece = 0;               //the one it is after, 0 for none
	double working = 0.0;        //seconds into taking hold or letting go
	std::string material;        //what it carries
	double kg = 0.0;
	//the dust behind it
	struct puff { sf::Vector2<double> at; double height = 0.0, age = 0.0; };
	std::deque<puff> dust;
	double sincePuff = 0.0;
};

class limpetSystem : public simulationSystem
{
public:
	limpetSystem(vessel& _body) : body(&_body) {}
	void setWorld(world* _world) { universe = _world; }
	void tick(double _dt) override;
	void update();
	const std::vector<limpet>& limpets() const { return list; }
	const limpet* limpetOf(const tileObject& _bay) const;
	//(before loading) every one gone, with what it carried
	void forget() { list.clear(); built = false; }

private:
	void letGo(limpet& _l);      //what it carries left loose where it is
	bool choose(limpet& _l, bool& _full);
	//a tick's flight towards a place; true when there
	bool fly(limpet& _l, sf::Vector2<double> _to, double _height, double _dt);
	double unload(limpet& _l);   //into the containers aboard; the kg left

	vessel* body;
	world* universe = nullptr;
	std::vector<limpet> list;
	bool built = false;
	std::uint64_t seenRevision = 0;
};

const char* limpetStatusName(limpetStatus _status);

namespace miningView
{
	//the limpets' and pieces' pictures (tiles/limpet.png: eight headings side by side; tiles/orePiece.png: three shapes)
	void loadArt(textureManager& _textures);
	//every loose piece and limpet in the viewed body's region, over its deck shown: their shadows, dust and lights, those
	//behind something taller drawn faintly. _fraction: how far into the next tick it is (0..1), _dim for a lit view
	void drawLoose(sf::RenderTarget& _target, textureManager& _textures, world& _world, vessel& _viewed, int _shownDeck, bool _uncut, float _fraction, bool _dim);
}
