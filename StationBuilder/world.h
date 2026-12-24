#pragma once
#include "player.h"
#include "station.h"
#include "electricalNetwork.h"
#include "fluidNetwork.h"
#include "thermalNetwork.h"
#include "logistics.h"
#include "processing.h"
#include "flight.h"
#include "repair.h"
#include "levelling.h"
#include "mining.h"
#include "limpets.h"
#include "roofs.h"
#include "tileCatalogue.h"
#include "terrain.h"
#include "terrainView.h"
#include "turning.h"
#include "lighting.h"
#include <SFML/Graphics/View.hpp>
#include <memory>
#include <string>
#include <vector>

class simulationManager;
class gameManager;
class textureManager;
struct vessel;

//the numbers regions work with
namespace regionTuning
{
	const double radius = 1000.0;       //m: a region reaches this far from its middle (2 km across)
	const int asteroidGrid = 18;        //tiles: a test asteroid's grid
	//made regions (from the content files' kinds of region)
	const char* const derelictFolder = "derelicts";   //the derelicts' layouts: blueprint files (not in the build menu)
	const double asteroidSpread = 0.45; //asteroids are scattered over this share of the radius round the middle
	const double derelictSpread = 0.15; //derelicts lie nearer it
	const int startingCount = 5;        //a new game's regions beyond home
	const double nearestMm = 18.0;      //how far they are from home: the first (the nearest) up to 12 Mm more than this
	const double farthestMm = 80.0;
	const double apartMm = 12.0;        //and at least this far from each other
}

//travel between regions: a placeholder until the ships' own drives (slip travel) are designed. a ship flies to its
//region's edge on the side facing where it is going, pays its fuel there, is in transit (in no region) for a time that
//grows with the distance, and arrives on the far region's edge facing in (from and to a planet: its orbit). it goes through the edge without stopping,
//speeds up from there, and slows to a stop where it arrives, turning smoothly all the way
namespace travelTuning
{
	const double secondsPerMm = 6.0;        //game seconds in transit for each megametre between the regions
	const double fuelPerTonneMm = 0.4;      //kg of fuel for each tonne of ship and megametre
	const double edgeMargin = 30.0;         //m inside the edge: where it leaves from, and arrives at
	const double atEdge = 12.0;             //m from its departure point: close enough to go
	//in transit (still slower than light): it speeds up from the speed it left at, and slows to a stop where it arrives
	const double cruise = 200.0;            //m/s the stars pass at
	const double acceleration = 25.0;       //m/s2 at most, speeding up
	const double easeIn = 3.0;              //s for its push to build up to that
	const double slowDown = 12.0;           //s before it arrives: it begins to slow down
	const double turnSpin = 0.5;            //rad/s at most, as it comes round to face where it is going
	const double turnAcceleration = 0.4;    //rad/s2, starting and ending that
	const double onCourse = 0.17;           //rad: it speeds up once it points this close
}

//a ship's travel to another region: on its way to its region's edge (phase 1), or in transit (phase 2)
struct travelPlan
{
	int from = -1;
	int to = -1;
	int phase = 0;              //0 none, 1 to the edge, 2 in transit
	double secondsLeft = 0.0;
	double seconds = 0.0;       //the whole transit
	double fuelKg = 0.0;        //what it pays at the edge
	double push = 0.0;          //in transit: how far its push has built up, 0..1
	std::string note;           //why it stopped (not enough fuel at the edge...), for its panel
};

//a planet (a region with a landing site) and a ship: a ship from another region arrives in orbit round it, and leaves from
//there. going down to its site, or up from it, takes a while (planetView.h draws it). aloft, a ship is in the planet's region
//but not over its ground: the world holds it, nothing fires, and it takes only the orders to land, or to travel on
namespace orbitTuning
{
	const double seconds = 11.0;     //game seconds between orbit and flying over the site
}
enum class orbitPhase
{
	none,
	lift,     //told to go up: climbing to the height it flies at over the ground, still in its own flight
	up,
	orbit,
	down,
};
struct orbitPlan
{
	orbitPhase phase = orbitPhase::none;
	double down = 0.0;       //up and down: 0 in orbit .. 1 over the site
	std::string note;        //why it didn't land, once it is down
};

//what a body is: the station, a ship, a derelict (someone else's, wrecked), an asteroid, a surface (a planet's ground,
//or a test patch of terrain)
enum class bodyKind { station, ship, derelict, asteroid, surface };
const char* bodyKindName(bodyKind _kind);
bodyKind bodyKindFrom(const std::string& _name, bodyKind _otherwise);

//a region: an area of space the game takes place in (the station's, an asteroid field, an old station's...), seen one
//at a time on the screen and the nav map. its bodies are the world's vessels that are in it (vessel::region). it ticks
//while anything of the player's is in it (the player, its station, its ships), and is frozen otherwise.
//the region grid: bodies at rest there (the station, asteroids, parked ships) sit on it at whole tiles and decks, so they
//are drawn together and can touch. all are square to it but the parked ships, which keep whichever of the eight headings
//they came in at (gridSpot)
struct region
{
	std::string name;
	std::string kind = "home";          //what it is: "home", "test", or a kind of region from the content files (regions.toml)
	std::uint32_t seed = 0;             //what its bodies are made from: the same seed makes the same region
	double radius = regionTuning::radius;
	vec2 middle;                        //the area point at its middle
	vec2 sector;                        //where it is among the regions (the sector map), in megametres (Mm)
	vec2 gridCorner;                    //the area point at the corner of the grid's tile 1,1 (before it, up and left)
	bool gridSet = false;               //set from the first body put on it (the station)
	bool active = true;                 //ticking
	//its bodies have been made. a region of a content kind is charted (on the sector map) but empty until a ship first
	//arrives (world::generateRegion); home and test regions are made as they are added
	bool generated = true;
	//its sun (lighting.h): none, unless it is near a star (a planet's surface); the lighting panel changes it
	lighting::sunlight sun;
};

//a docking point on a vessel: where it is, the face a ship docks against, and its item (the docks are found again
//whenever the vessel changes)
struct dockPoint
{
	vessel* owner = nullptr;
	int level = 0;
	sf::Vector2i tile;          //the tile it docks at
	int face = 0;               //the face it docks on: 0 UL, 1 UR, 2 LL, 3 LR
	tileObject* object = nullptr;
	bool same(const dockPoint& _other) const { return owner == _other.owner && level == _other.level && tile == _other.tile; }
};

//the numbers docking works with
namespace dockTuning
{
	const double cargoRate = 20.0;      //kg/s of solids through a dock
	const double liquidRate = 20.0;     //L/s of liquid
	const double gasRate = 5.0;         //kg/s of a gas, through the same pipes
	const double climbRate = 0.5;       //decks/s a ship goes up or down
	const double levelWithin = 80.0;    //m from its dock: it starts to come level with it
	const double descendWithin = 25.0;  //m from where it lands: it comes down over these
	const double overGround = 6.0;      //decks over a planet's flat ground it flies at
	const double undockSpeed = 0.3;     //m/s it is pushed off at
}

//a ship docked to a vessel that keeps still (the station), or on its way to dock there. docked, it lies square to the
//host with its docking point's face against the dock's: its grid is the host's moved by whole tiles (offset) and whole
//decks (deckOffset), so it can be drawn beside the host
struct dockLink
{
	vessel* ship = nullptr;
	vessel* host = nullptr;
	int shipLevel = 0;
	sf::Vector2i shipTile;      //the ship's docking point
	int hostLevel = 0;
	sf::Vector2i hostTile;      //the host's dock
	bool docked = false;        //false: on its way (the autopilot's dock order)
	sf::Vector2i offset;        //a ship tile + offset = the host tile it lies over
	int deckOffset = 0;         //a ship deck + deckOffset = the host deck beside it
	//transfers through the dock, while docked: +1 to the ship, -1 to the host, 0 off
	int cargo = 0;
	int liquid = 0;
	double cargoRate = 0.0;     //as of the last tick: kg/s, + to the ship
	double liquidRate = 0.0;    //L/s, + to the ship (kg/s of a gas)
	bool movesGas = false;      //what the pipes at the dock send is a gas
	std::string cargoNote;      //why nothing moves, or what does
	std::string liquidNote;
};

//another vessel drawn beside the one on screen (a docked ship, or the station it is docked to): its tile + offset is the
//viewed vessel's tile beside it, its deck + deckOffset the viewed deck. dockTile is where they meet (viewed grid), for
//the drawing order
struct besideVessel
{
	vessel* other = nullptr;
	sf::Vector2i offset;
	int deckOffset = 0;
	sf::Vector2i dockTile;
	sf::Vector2f nudge;         //and so many px more on the screen (one of them is flying: it isn't on whole tiles)
	//how it is turned from the viewed one (eighths, clockwise), and where its tile (0,0) is among the viewed vessel's
	int turn = 0;
	vec2 corner;
	//one of them is parked turned: their tiles don't lie on each other's, and offset means nothing. how it is turned on the
	//region's grid, and its offset there
	bool apart = false;
	int heading = 0;
	sf::Vector2i gridOffset;
	//a place among its tiles as one among the viewed vessel's, and back
	vec2 toViewed(vec2 _at) const { return corner + turning::turnedPlace(_at, turn); }
	vec2 toOther(vec2 _at) const { return turning::turnedPlace(_at - corner, -turn); }
};

//where a body at rest is on its region's grid: how many eighths of a turn it is turned (clockwise from above) about its
//pivot, the tile in the middle of its grid, and where that is
struct gridSpot
{
	sf::Vector2i offset;
	int turn = 0;
	int deckOffset = 0;
	sf::Vector2i pivot;
	//a place among its tiles as one on the region's grid, and back
	vec2 toGrid(vec2 _at) const { const vec2 p(pivot.x, pivot.y); return vec2(offset.x, offset.y) + p + turning::turnedPlace(_at - p, turn); }
	vec2 toOwn(vec2 _at) const { const vec2 p(pivot.x, pivot.y); return p + turning::turnedPlace(_at - vec2(offset.x, offset.y) - p, -turn); }
	//does its tile _own lie over a tile of the grid (more than touching it)
	bool over(sf::Vector2i _own, sf::Vector2i _grid) const;
};

//something with decks in the local area: the station, or a ship. its decks, its own simulations (wired the way the
//station's always were), where it is and how it moves (flight), and what the screen last showed of it
struct vessel
{
	vessel(textureManager& _textures, const std::string& _name, bool _ship);
	vessel(const vessel&) = delete;
	vessel& operator=(const vessel&) = delete;

	std::string name;
	bool ship = false;           //it can move (has engines to fly with)
	bodyKind kind = bodyKind::station;
	bool owned = true;           //the player's: its region ticks while it is there
	int region = 0;              //which of the world's regions it is in
	std::string folder;          //where its decks are saved ("" until it is first saved)
	//on the region grid (at rest): its tile + gridOffset is the grid's tile, its deck + deckOffset the grid's height. a ship
	//parked turned is turned about the middle of its grid from there: only world::spotOf says where its tiles are. a docked
	//ship is on it through its host
	bool onGrid = false;
	sf::Vector2i gridOffset;
	int gridTurn = 0;            //eighths of a turn, clockwise
	int deckOffset = 0;
	//under way: how high it flies, in decks over the grid's deck 0 (heightOf has it for any body). only for drawing, and to
	//come in level: it goes up or down to its dock's or parking place's deck as it nears it, and flies high over a planet
	double height = 0.0;
	double climbing = 0.0;   //decks a second, over the last tick (what is drawn between two ticks)
	//flying to a place on the grid to park there (the dock autopilot, with a berth on the grid)
	bool parking = false;
	sf::Vector2i parkOffset;
	int parkTurn = 0;            //the heading it parks at: the one of the eight nearest the way it pointed when told to
	int parkDeck = 0;            //the grid's deck it parks at (landing on a planet's surface: the deck of the ground there)
	bool ticking = false;        //its simulations are on the clock (its region is active)
	travelPlan travel;           //on its way to another region (region is -1 while in transit)
	orbitPlan orbit;             //in orbit round its region's planet, or on its way up or down
	//held by the world over a planet: in orbit, going up or coming down
	bool aloft() const { return region >= 0 && int(orbit.phase) >= int(orbitPhase::up); }
	bool orbiting() const { return region >= 0 && orbit.phase == orbitPhase::orbit; }
	station layout;              //its decks
	electricalNetwork power;
	fluidNetwork liquid;
	thermalNetwork heat;
	logisticsNetwork items;
	processingSystem machines;
	flightSystem flight;         //a ship's engines and motion; the station just keeps still
	repairSystem repairs;        //what is being mended (repair.h)
	levellingSystem levelling;   //its terrain being levelled (levelling.h)
	miningSystem mining;         //its lasers cutting an asteroid it is parked beside (mining.h)
	limpetSystem limpets{ *this };   //the drones on its limpet bays, fetching loose pieces (limpets.h)
	//its terrain (an asteroid, a planet's surface), if it has one: on its decks' grid, its heights from its deck 0's floor;
	//and what is drawn of it (made again when it, or the deck it is seen from, changes)
	std::unique_ptr<terrain> ground;
	terrainMesh groundMesh;
	std::vector<std::uint64_t> clearedFor;   //what stood on it when its stones were last cleared (world::clearGround)
	//gives it a terrain (empty), or takes it away (nullptr)
	terrain* makeGround();
	//the screen's view of it when it was last looked at (each vessel keeps its own), and the revision its line art
	//was last drawn for
	sf::View camera;
	bool cameraSet = false;
	std::uint64_t lineArtRevision = 0;
	roofing roofs;               //its roofs, seen from outside (roofs.h)
	textureManager* art = nullptr;
	//its docking points, found again when its revision changes (world::docksOf)
	std::vector<dockPoint> dockCache;
	std::uint64_t dockRevision = ~std::uint64_t(0);
};

//every vessel in the local area: the station first, then the ships. each one's simulations tick with the one clock.
//the screen shows one vessel at a time (viewed): building, the tile panel and the views all work on that one
class world
{
public:
	world(textureManager& _textures, simulationManager& _simulation);
	~world();

	//the player (player.h): on a deck of one of the vessels, with what it carries. saved in the .world file
	player character;

	//---- regions ----
	//region 0 is home: the station's. a new world has just it
	int regionCount() const { return int(regions.size()); }
	region& regionAt(int _index) { return regions[size_t(_index)]; }
	const region& regionAt(int _index) const { return regions[size_t(_index)]; }
	int addRegion(const std::string& _name, const std::string& _kind, std::uint32_t _seed);
	int regionNamed(const std::string& _name) const;
	//the bodies in a region, by number
	std::vector<int> bodiesIn(int _region) const;
	//which regions tick: those with the player, or anything of the player's, in them. their bodies' simulations go on
	//the clock, the others' come off it. (each change of region calls it)
	void updateActive();

	//the loose pieces mining has thrown off, in every region (limpets.h). they stay when the ship goes
	orePieces pieces;
	//the top of whatever is on a region's grid at a place, in half steps over its deck 0: terrain, or something built (a
	//deck high). far below everything where there is nothing
	double topAt(int _region, sf::Vector2<double> _at) const;
	//how high what lies under a body in flight is, in decks over the grid's deck 0 (heightOf)
	double groundUnder(const vessel& _body) const;

	//the player walks for _seconds the way _way points on the screen (as its body's decks are turned): on its own deck, and
	//onto the bodies beside it where their floors meet, turned or not. moved: it did; onto: it has stepped onto another
	//body, and is on that one now (onto.other, as it lies beside the one it left)
	struct step { bool moved = false; besideVessel onto; };
	step walkPlayer(sf::Vector2f _way, float _seconds);

	//---- the region grid ----
	//where a body sits on its region's grid, if it does: at rest there, or docked to something that is. false if not
	//(a ship parked turned too: _offset is then where it would be unturned. spotOf has all of it)
	bool gridPlace(const vessel& _body, sf::Vector2i& _offset, int& _deckOffset) const;
	bool spotOf(const vessel& _body, gridSpot& _spot) const;
	//its centre of mass at a place on the grid, in metres from the region's grid corner
	static vec2 middleAt(const vessel& _body, const gridSpot& _spot);
	//the place on the grid a body has or would have there, turned so
	static gridSpot spotAt(const vessel& _body, sf::Vector2i _offset, int _deckOffset, int _turn);
	//how high a body's deck 0 is over the grid's deck 0, in decks: at rest its deck offset, under way its height
	double heightOf(const vessel& _body) const;
	//puts a body at rest on its region's grid (still; the first one there sets where the grid is), turned so many eighths
	void placeOnGrid(vessel& _body, sf::Vector2i _offset, int _deckOffset, int _turn = 0);
	//the region's grid: where its tile 1,1's corner is (set from the station, or the region's middle)
	vec2 gridCorner(int _region);
	//would a body at this place on the grid overlap another body there (a tile with something on it of each)? the one it
	//would overlap, or nullptr. _gap: tiles to keep between them; _wholeAreas: the others' whole decks' areas count, built
	//on or not (so something new keeps out of where the station can grow)
	vessel* overlapping(const vessel& _body, sf::Vector2i _offset, int _deckOffset, int _gap = 0, bool _wholeAreas = false, int _turn = 0) const;
	//the nearest whole place on the grid to where a body is now
	sf::Vector2i nearestGridOffset(const vessel& _body, int _turn = 0);
	//sends a ship to park at the nearest place on the grid to it, pointing as it does now, to the nearest of the eight
	//headings (the autopilot flies it in, as docking does). false and why if it can't (another body is there, it is docked).
	//in a region with a planet's surface it lands: the nearest place where the ground under the whole ship is flat at one
	//deck (landingPlace), turned another way only if there is none as it points. in orbit it comes down first
	bool parkHere(vessel& _ship, std::string* _whyNot = nullptr);
	//(landing) the nearest place to _near on the grid where a ship fits on flat ground: under every tile of its lowest deck
	//the surface flat at the same whole deck, nothing in its way. its offset and deck offset; false if none within reach
	bool landingPlace(const vessel& _ship, sf::Vector2i _near, sf::Vector2i& _offset, int& _deckOffset, int _reach = 80, int _turn = 0) const;
	//the region's planet surface (a body of kind surface with terrain), or nullptr
	const vessel* surfaceOf(int _region) const;
	//it has a planet to orbit: a landing site (its kind has one, if it isn't made yet; a small test patch of terrain isn't one)
	bool planetIn(int _region) const;
	//sends a ship up into orbit round its region's planet, from the ground or from flying over it. false and why if it can't
	bool goToOrbit(vessel& _ship, std::string* _whyNot = nullptr);
	//(testing) straight down from orbit, still, at the height it flies at over the site's middle
	void bringDown(vessel& _ship);
	//the haze in a region's air (its kind's), lying at its site's water, or its flat ground if it has none
	static float rainAt(const regionKindInfo& _kind, std::uint32_t _seed, double _seconds);   //how hard it rains, 0..1: showers that come and go
	lighting::haze airOf(int _region) const;
	//a landing site: the region's planet surface, made from its kind (terrainMaker::site), in the middle of the region's
	//grid with its flat ground at the grid's deck 0 (where ships park): decks up through its height, all open
	vessel& addSite(int _region, std::uint32_t _seed, const terrainMaker::siteShape& _shape);
	//lets a parked ship go: it floats free, still, where it was
	void leaveGrid(vessel& _ship);
	//an asteroid: a floating lump of terrain about _across tiles across (0: 8-14, from the seed), rounded to rough, its
	//underside hanging below its rim, now and then a cave in it (terrainMaker::asteroid); of the rocks given (grounds,
	//[ground.<key>], and their shares: the largest share its body, the others in clusters through it, each about its
	//share of the cells; none given: plain rock); with decks up to its height, on its region's grid clear of everything
	//else (two tiles between), as near _aim (an area point) as it can be, or the region's middle
	vessel& addAsteroid(int _region, std::uint32_t _seed, int _across = 0, const std::vector<std::pair<std::string, double>>& _rocks = {},
		const vec2* _aim = nullptr);
	//an asteroid from a save from before they were terrain (rock items on one deck): made again as a lump of terrain of
	//the same rocks in the same shares, about as wide, where it was (or the nearest clear place, if a lump there would touch
	//something). false if it isn't one
	bool convertOldAsteroid(vessel& _rock);
	//a test patch of terrain (terrainMaker::testPatch), _size tiles square, on the region's grid clear of everything (two
	//tiles between), as near its middle as it can be: decks over it up to its height, all open
	vessel& addTerrainPatch(int _region, std::uint32_t _seed, int _size = 32);
	//a tile of a body taken at a deck: something built on it there, or its terrain's rock in that deck's half steps
	static bool takenAt(const vessel& _body, int _deck, sf::Vector2i _tile);
	//a derelict: one of the layouts in derelicts/ (a blueprint file, by its name without .toml), weathered by the rule's
	//damage (decks::weather), what its tanks held mostly gone, its containers holding the rule's loot; on its region's
	//grid as near _aim as it can be. nullptr (and a message) if the layout can't be read
	vessel* addDerelict(int _region, const derelictRule& _rule, std::uint32_t _seed, const vec2* _aim = nullptr);
	//a region of a kind from the content files, charted but not made yet (generateRegion makes it when a ship first
	//arrives): named from its kind's names (one not taken), or "<kind name> N". its number
	int addRegionOfKind(const regionKindInfo& _kind, std::uint32_t _seed, vec2 _sector);
	//makes a region's bodies from its kind if they aren't made yet: derelicts near its middle (each with its chance),
	//asteroids scattered round it. a ship arriving calls it
	void generateRegion(int _region);
	//a new game's regions beyond home: a few of the content files' kinds of region, picked by their weights, 18-80 Mm away
	//(the nearest one has asteroids). without any kinds, Rock field: a hand-made one with a few test asteroids
	void startingRegions(std::uint32_t _seed);
	//a tech learnt: a place of this kind on the sector map, somewhere round home. its number; -1 if there is one already
	int chart(const std::string& _kind, std::uint32_t _seed);
	//a test region: a kind picked by weight (empty, kind "test", if there are none), somewhere 20-60 Mm from home. its number
	int addTestRegion(std::uint32_t _seed);

	//---- travel between regions (a placeholder for the ships' own drives) ----
	//megametres between two regions
	double distanceBetween(int _from, int _to) const;
	//what going would take: whether it can, the time in transit, the fuel, the distance
	struct travelQuote
	{
		bool possible = false;
		std::string whyNot;
		double seconds = 0.0;
		double fuelKg = 0.0;
		double distance = 0.0;
	};
	travelQuote quoteTravel(vessel& _ship, int _to);
	//sends a ship (leaving the grid if it is parked) to its region's edge, then on to the other region. false and why if
	//it can't (docked, no power at its console, no engine, not enough fuel...)
	bool travelTo(vessel& _ship, int _to, std::string* _whyNot = nullptr);
	//calls it off on the way to the edge (in transit it can't be)
	void cancelTravel(vessel& _ship);
	//(testing) there at once, free: undocked or left the grid, then on the far region's edge
	void jumpTo(vessel& _ship, int _to);
	//where a region's edge is, on the side facing another region (an area point)
	vec2 edgeTowards(int _region, int _other) const;

	//game seconds so far (the simulation's clock: where each region's sun is in its day)
	double gameSeconds() const;
	//adds a vessel (and its simulations to the clock). it lives as long as the world, or until clearShips
	vessel& add(const std::string& _name, bool _ship);
	//a new ship with the starter layout (shipLayout::starter), or another, a little way from the others, facing up the map
	vessel& newShip(void (*_layout)(station&) = nullptr);
	//(debug) a ship of the player's (a new one if they have none) jumped for free to a region of a kind with a landing
	//site (charted first if there is none of it yet) and set straight down on the flat ground in its middle. the
	//ship's number, or -1 and why
	int debugLand(const regionKindInfo& _kind, std::string* _whyNot = nullptr);
	//(debug) puts the player straight on a body, wherever it is: on the walkable tile nearest _near on _deck, else where a
	//new player would start on that deck, or on the first other deck with somewhere to stand; on terrain, on its surface.
	//false (the player left where it was) and why, if it can't stand anywhere there
	bool debugTeleport(int _body, int _deck, const sf::Vector2i* _near = nullptr, std::string* _whyNot = nullptr);
	//takes away every body but the station, and every region but home (before loading)
	void clearShips();

	int count() const { return int(vessels.size()); }
	vessel& at(int _index) { return *vessels[size_t(_index)]; }
	vessel& home() { return *vessels.front(); }
	//every vessel's decks, for reloading the content files into all of them
	std::vector<station*> stations();

	//the vessel on screen. a change asked for during a frame happens at the start of the next (takeViewChange), so
	//nothing that frame is left holding the old one half way
	vessel& viewed() { return *vessels[size_t(viewedIndex)]; }
	int viewedNumber() const { return viewedIndex; }
	void requestView(int _index) { wantedView = _index; }
	//the vessel to switch to, or -1: call at the start of a frame, then setViewed
	int takeViewChange() { const int v = wantedView; wantedView = -1; return v; }
	void setViewed(int _index);
	std::string nextShipName() const;
	//"Asteroid 3": the first free name of that kind
	std::string nextName(const std::string& _start) const;
	int numberOf(const vessel& _vessel) const;

	//---- docking (docking.cpp) ----
	//a vessel's docking points
	const std::vector<dockPoint>& docksOf(vessel& _vessel);
	//the docks a ship could head for: every dock on a vessel that keeps still, with whether it can (and why not)
	struct dockChoice
	{
		dockPoint dock;
		bool usable = false;
		std::string label;      //"Haxel_Port: Docking jetty at 33,24"
		std::string whyNot;     //"taken by Ship 2", "its docking collar faces the wrong way: ..."
	};
	std::vector<dockChoice> dockChoices(vessel& _ship);
	//sends a ship to dock (the autopilot flies it in and it latches); false and why if it can't
	bool startDocking(vessel& _ship, const dockPoint& _dock, std::string* _whyNot = nullptr);
	//docks it at once if it is close enough, square enough and slow enough (flying by hand)
	bool dockNow(vessel& _ship, const dockPoint& _dock, std::string* _whyNot = nullptr);
	//lets it go: it is pushed off and backs out to the stand-off point
	void undock(vessel& _ship);
	//its link (docked or on its way), nullptr if none
	dockLink* linkOf(const vessel& _ship);
	const std::vector<dockLink>& links() const { return dockLinks; }
	//the vessels to draw beside one (docked to it, or it is docked to)
	std::vector<besideVessel> beside(vessel& _vessel);
	//clears what lies on a region's terrains (stones, small craters) where something is built or has landed. each tick
	//where time runs, and before it is drawn (it can be built on while paused); cheap when nothing changed
	void clearGrounds(int _region);
	//each tick, before the vessels' own systems: docked ships held in place, transfers, ships arriving latched
	void tickDocking(double _dt);
	//(loading) a docked ship put back at its dock without flying in
	bool relink(vessel& _ship, int _shipLevel, sf::Vector2i _shipTile, vessel& _host, int _hostLevel, sf::Vector2i _hostTile, int _cargo, int _liquid);

private:
	//gives an asteroid its terrain (terrainMaker::asteroid, of the rocks that are grounds) and decks up to its height,
	//their area its lump's tiles
	void makeAsteroid(vessel& _rock, std::uint32_t _seed, int _across, const std::vector<std::pair<std::string, double>>& _rocks);
	//where a ship goes to dock with its docking point _own against _dock: its centre of mass, heading, the way out,
	//its tile offset and deck offset. false if the faces don't meet
	bool berth(vessel& _ship, const dockPoint& _own, const dockPoint& _dock, vec2& _position, double& _heading, vec2& _outwards,
		sf::Vector2i& _offset, int& _deckOffset);
	//the ship's docking point that fits _dock (its face opposite), and why not if none
	bool fittingDock(vessel& _ship, const dockPoint& _dock, dockPoint& _own, std::string* _whyNot);
	//a dock point again by where it is (false if it has gone)
	bool findDock(vessel& _vessel, int _level, sf::Vector2i _tile, dockPoint& _found);
	void moveCargo(dockLink& _link, const dockPoint& _shipDock, const dockPoint& _hostDock, double _dt);
	void moveLiquid(dockLink& _link, const dockPoint& _shipDock, const dockPoint& _hostDock, double _dt);
	void dropLinks(const vessel& _vessel);

	//runs tickDocking in the simulation, before every vessel's systems
	struct dockTicker : public simulationSystem
	{
		world* owner = nullptr;
		void tick(double _dt) override { owner->tickDocking(_dt); }
	} ticker;
	std::vector<dockLink> dockLinks;

	textureManager* textures;
	simulationManager* sim;
	std::vector<std::unique_ptr<vessel>> vessels;
	std::vector<region> regions;
	//puts a body's simulations on the clock, or takes them off
	void setTicking(vessel& _body, bool _on);
	//clears the stones and small craters from a body's terrain where something is built on it, or stands on it (a ship
	//landed there). they don't come back when it goes
	void clearGround(vessel& _body);
	//holds the bodies at rest on their grid in place (each tick, before the docked ships)
	void holdGrounded();
	//each tick: the ships under way go up or down to where they are to be
	void tickHeights(double _dt);
	//each tick: ships on their way to the edge, in transit, arriving
	void tickTravel(double _dt);
	//each tick: ships going up into orbit, or coming down from it
	void tickOrbits(double _dt);
	//into orbit round its region's planet, held there
	void holdInOrbit(vessel& _ship);
	//the middle of a region's landing site, an area point
	vec2 siteMiddle(int _region);
	//in transit: its nose comes round to the way from one region to the other, and it speeds up along it, then slows down
	//(its velocity is only for the stars: it is in no region, so it has no place to move from)
	void flyTransit(vessel& _ship, double _dt);
	//a ship arriving in a region, on its edge facing in from where it came (the region made first, if it isn't yet)
	void arrive(vessel& _ship, int _to, int _from);
	//puts a body on its region's grid at the nearest place to _aim (an area point) clear of everything, _gap tiles
	//between, searching outwards; its decks at _deckOffset (its deck + _deckOffset is the grid's height)
	void settle(vessel& _body, int _region, vec2 _aim, int _gap, int _deckOffset = 0);
	//the deck offset an asteroid sits at: its rim's deck level with the grid's deck 0 (so seen from a deck 0 it is cut
	//near its rim, its underside hanging below, more of its top showing from the decks over it)
	static int asteroidDeckOffset(const vessel& _rock);
	int viewedIndex = 0;
	int wantedView = -1;
	int shipsMade = 0;
};

namespace shipLayout
{
	const int gridWidth = 40, gridDepth = 24;   //a new ship's grid
	//a bulk hauler that carries ore: a bridge, a hold and an engine room in a plated hull, two ore tanks and two propellant
	//tanks at its sides, two main engines (pushing it towards the grid's upper left), manoeuvring thrusters, and a docking
	//collar on its nose, tubed to the ore and piped to the propellant. it can fly, land and dock as it is
	void starter(station& _ship);
}

//saving and loading the whole area: every vessel's decks (the station's in its own folder, as before; ships' in
//ships/<name>/), and <station>.world, a TOML file of the ships, where they are and what they were told to do. an older
//save without a .world file loads as just the station
namespace worldFiles
{
	void save(world& _world, gameManager& _files);
	//false (nothing changed) if the station's decks couldn't be loaded
	bool load(world& _world, gameManager& _files, textureManager& _textures);
}
