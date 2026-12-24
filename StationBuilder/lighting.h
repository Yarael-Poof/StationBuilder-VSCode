#pragma once
#include <SFML/Graphics.hpp>
#include <cstdint>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <utility>
#include <vector>

class station;
class textureManager;

class isometricLevel;
class electricalNetwork;
class processingSystem;
class tileObject;
class terrainMesh;
struct tileTypeInfo;
struct ImFont;

//the deck view, lit (lighting.cpp):
//  - items with a light (content: light = { ... }) light the room they are in: walls keep light in. lamps, heaters,
//    generators' status lights, machines' fires, docks' beacons
//  - each sprite's sides are lit by its normal map: a side facing a lamp is lit, the far side isn't
//  - the bright parts of the art glow; tool highlights (building, copying, the deck tools) glow too, to stay readable in
//    the dark
//  - steam and smoke rise from items that give them off (content: emits = { ... }); sparks fly from cables past their
//    insulation's rating and from a generator as it trips
//the simulation drives it: a lamp gives the light its power allows, a generator's light shows whether it is running,
//a machine's light follows how fast it works, and a lamp whose power fails pulses red.
//
//the art's maps: each item's art can have hand-made maps beside it, made in any paint program (content/README.md,
//"Lighting"):
//  - tiles/<art>_normal.png: the way each pixel faces, as a colour (red: right, green: up the picture, blue: out of the
//    picture, towards you)
//  - tiles/<art>_glow.png: what glows, in the colour it glows; clear everywhere else
//without them, the normal map is made from the art's outline (every item is a box seen from the game's angle) and the
//glow from its bright, coloured pixels. writeNormalMap saves the made one as a start to paint over.
//
//how it draws (all into pictures the size of the window): the deck's normals and heights and its rooms (again only
//when the view or the station changes), its colours and its glow (each frame, so highlights and shading show); a quad
//for each light adds its light to the pixels of its room; the colours times the light, plus the glow; particles; the
//glow blurred and added on top
namespace lighting
{
	//a region's sun: light from far off, the same way everywhere, on what is out in the open: the ground, and floors on it
	//with no wall between them and it; and of a ship or a building its roofs, hull and what stands outside. strength 0: none
	struct sunlight
	{
		float strength = 0.f;                     //0: none; 1: full sun
		float azimuth = 235.f;                    //degrees clockwise from up the screen: the way to the sun (front left) at noon
		float elevation = 40.f;                   //degrees over the horizon at noon
		sf::Vector3f colour = sf::Vector3f(1.f, 0.93f, 0.82f);
		//its day: game minutes from one noon to the next (0: it stays where it is), and the time of day (0 midnight, 0.5
		//noon) at game time 0. it rises a quarter turn before noon from one side of its noon way, sets on the other
		float dayMinutes = 0.f;
		double phase = 0.5;
		bool on() const { return strength > 0.001f; }
		bool moves() const { return dayMinutes > 0.01f; }
		//the time of day at a game time: 0..1, 0 midnight, 0.5 noon
		double timeOfDay(double _gameSeconds) const;
		//the time of day it should be now: sets phase so
		void setTimeOfDay(double _timeOfDay, double _gameSeconds);
		//where it is at a game time: its way and height along its day; fading out as it sets (none at night), warmer
		//near the horizon
		sunlight at(double _gameSeconds) const;
		//"14:20 day", "05:40 dawn", "22:10 night": a 24-hour clock of its day
		std::string clockText(double _gameSeconds) const;
	};

	//the air over a world's ground: haze, thickest over its water and low ground, thinning upwards, drifting. on what is
	//out in the open on or beside a body with terrain, lit by the ambient light and the sun. none: no air
	struct haze
	{
		float all = 0.f;              //how much of what is under it it hides at any height, 0..1
		float low = 0.f;              //and at its level besides
		float level = 0.f;            //the half step of the terrain it lies at
		sf::Vector3f colour = sf::Vector3f(0.6f, 0.65f, 0.65f);
		bool on() const { return all > 0.001f || low > 0.001f; }
		float rain = 0.f;             //how hard it rains now, 0..1: the sun duller, the ground wet, and drops falling outdoors
	};

	struct settings
	{
		bool enabled = true;          //F9
		float ambient = 0.2f;         //light everywhere, 0..1 (1: the art as it is drawn)
		float outsideAmbient = 0.5f;  //at least this in the exterior view (O) in space, where few lamps reach the hull
		float viewAmbient = 0.8f;     //at least this while a view (power, heat, liquid, items) is shown, to read it by
		bool normalMaps = true;       //the sides lit by their normal maps (off: every pixel lit as if facing the light)
		bool rooms = true;            //walls keep light in its room (off: light reaches through walls)
		bool glow = true;
		float glowStrength = 1.f;
		bool particles = true;
		bool emergency = true;        //lamps whose power fails pulse red
	};

	//something that moves about a deck (the player): drawn among its sprites after the tile `after` (then the front walls
	//of the tiles it is over again, in front of it), lit by its own normal map; and its torch, a light that shines one way
	struct figure
	{
		const sf::Sprite* sprite = nullptr;
		const sf::Texture* normals = nullptr;   //rgb: the way each pixel faces; alpha: its height above the floor, px
		const sf::Texture* glow = nullptr;      //what of it glows (nullptr: nothing)
		sf::Vector2i tile;                      //the tile it is on (its room)
		sf::Vector2i after;
		std::vector<sf::Vector2i> over;
		float stands = 0.f;                     //how far over the deck's floor its foot is (on a slope), px
		//its torch, shining from a point over the floor (on the deck's own grid) along the floor, in a cone. off: reach 0
		sf::Vector2f torchFloor;
		float torchHeight = 0.f;                //px above the floor
		sf::Vector2f torchWay;                  //on the screen (y down), unit
		float torchReach = 0.f;                 //m
		float torchHalfAngle = 0.5f;            //radians either side
		sf::Vector3f torchColour = sf::Vector3f(1.f, 0.93f, 0.78f);
	};

	//one deck to draw: the deck on screen, or the deck level with it on a vessel docked beside it (moved onto its grid)
	struct deck
	{
		isometricLevel* level = nullptr;
		int levelIndex = 0;                         //its index in its station (the networks' level numbers)
		sf::Transform moved;                        //from its own grid to the screen's (none for the deck on screen)
		sf::Vector2i offset;                        //its tile + offset is the screen grid's tile (drawn row by row with it)
		bool builtOnly = false;                     //only what is built, not its blank tiles (a vessel beside)
		const electricalNetwork* power = nullptr;   //its vessel's networks: what drives its lights
		const processingSystem* machines = nullptr;
		std::vector<const figure*> figures;         //who is on it (the player)
		const station* of = nullptr;                //whose it is (a roof is too)
		float lift = 0.f;                           //its floor over the shown deck's, px
		bool noHull = false;                        //a deck over the shown one with the roofs off: its hull plating isn't drawn
		bool roofed = false;                        //its body's roofs are drawn over it
		bool roof = false;                          //a body's roofs, or their edges (roofs.h): all of it out in the open
		int grid = 0;                               //which grid its offset is on: bodies turned another way have their own (paintParts)
		const terrainMesh* ground = nullptr;        //its body's terrain as seen from it (terrainView.h), or nullptr. on a deck
		                                            //with terrain, floors and open ground share a room where no wall is
		                                            //between them (a lamp out on the ground lights the ground)
	};

	//a ship turned part of the way from the heading its decks are drawn at to the next (turning.h): by so much more, in
	//radians, clockwise, about a place on the shown deck's floor (on the screen's grid)
	struct swing
	{
		float by = 0.f;
		sf::Vector2f about;
		bool on() const { return by != 0.f; }
		//where a place goes, _lift px over that floor; and which place has come to be there
		sf::Vector2f place(sf::Vector2f _at, float _lift = 0.f) const { return turned(_at, _lift, by); }
		sf::Vector2f placeAt(sf::Vector2f _shown, float _lift = 0.f) const { return turned(_shown, _lift, -by); }
	private:
		sf::Vector2f turned(sf::Vector2f _at, float _lift, float _by) const;
	};

	//a ship in the air over a world: its shadow falls on what lies under it, away from the sun
	struct shadowCaster
	{
		const station* of = nullptr;
		std::vector<const isometricLevel*> decks;   //its decks, from the lowest
		std::uint64_t revision = 0;                 //its station's (its outline is drawn again when that changes, or it turns)
		sf::Vector2f toFloor;                       //from a place on its own grid to the place straight under it at the shown deck's floor
		float height = 0.f;                         //its lowest deck over the shown deck's floor, px
		float under = 0.f;                          //the ground below it over the shown deck's floor, px
		float strength = 1.f;                       //fading out as it lands
		swing turned;                               //on its own grid
	};

	//the files the lighting looks for beside an item's art: "tiles/heater.png" -> "tiles/heater_normal.png", "_glow.png",
	//"_height.png"
	std::string normalMapFile(const std::string& _artFile);
	std::string glowMapFile(const std::string& _artFile);
	std::string heightMapFile(const std::string& _artFile);
	//the normal map the lighting makes from a picture's outline (rgb: the way each pixel faces; alpha: the picture's
	//own, so it lines up with it in a paint program)
	sf::Image madeNormalMap(const sf::Image& _art);
	//saves the made normal map beside an art file (normalMapFile), as a start to paint over. false, and why in
	//_message, if the art won't load, or the map is there already and _replace is false
	bool writeNormalMap(const std::string& _artFile, bool _replace, std::string& _message);

	class renderer
	{
	public:
		settings options;
		//the sun of the region on screen (the game points it at the region's; the panel changes it), or nullptr; and the game
		//time, for where it is in its day
		sunlight* sun = nullptr;
		double gameSeconds = 0.0;
		haze air;                     //the region's
		std::vector<shadowCaster> casters;   //what flies over what is drawn
		//what is drawn flies over a world's ground, though that isn't among its decks: it is in that air too. the shown
		//deck's floor over the ground's lowest deck, in decks
		bool overGround = false;
		float floorOverGround = 0.f;
		//what the last draw covered of the window: its alpha
		const sf::Texture& covered() const { return colours.getTexture(); }
		bool outside = false;         //the exterior view in space is shown (outsideAmbient)
		float outsideShare = 1.f;     //how much of outsideAmbient: less and less on the way down to a planet with a day
		bool overBackdrop = false;    //what is in the window already (the stars) shows where no deck is drawn; else black

		//shaders and render textures work here
		bool available();
		//draws the decks lit into the window (with its view), in order: those behind the deck on screen first. _dt: real
		//seconds since the last frame; _paused: the simulation is paused (flicker and particles stop too); _viewOn: a
		//view (power, heat...) is shown. false if the lighting is off or can't work here: draw the decks the usual way
		bool draw(sf::RenderWindow& _window, const std::vector<deck>& _decks, float _dt, bool _paused, bool _viewOn);
		//a ship between two headings (it alone is drawn, by draw as ever). it is drawn once at each heading, all of it, into
		//pictures; from the two nearest it is then drawn at any angle, the heights in them keeping what is tall upright.
		//_look: everything else that changes how it looks
		swing turn;
		sf::Vector2f turnMiddle;      //where the place its pictures are about is on its grid now (it may turn about another)
		struct turnPictures { const station* of = nullptr; std::uint64_t look = 0; float radius = 0.f, up = 0.f; };
		bool hasPicture(const turnPictures& _what, int _heading) const;
		//false: too big for that (it is drawn at its nearest heading)
		static bool fits(const turnPictures& _what);
		//its decks as they are drawn at the heading they are at now, _about being the place it turns about there
		bool keepPicture(const turnPictures& _what, const std::vector<deck>& _decks, sf::Vector2f _about);
		int picturesMade() const { return made; }
		//a burst of sparks on a tile of a level (shown if that level is drawn)
		void sparks(const isometricLevel* _level, sf::Vector2i _tile);
		//sparks from a random cable of the deck on screen (the panel's test button)
		void sparksSomewhere();
		//the made maps again (after the art or its maps changed on disk)
		void forgetMaps() { maps.clear(); }
		int lightsDrawn() const { return lightCount; }
		int particleCount() const { return int(particles.size()); }
		//the settings (Shift+F9); _open closes it
		void drawPanel(bool& _open, float _scale, ImFont* _font);

		//a body that may turn on the screen: the maps of its art at the headings not seen yet, one picture a call. (making them
		//all as it turns holds that frame up)
		void prepareTurns(station& _body, textureManager& _textures);

	private:
		bool load();
		struct picture
		{
			int heading = -1;
			std::uint64_t used = 0;
			sf::Vector2f about;         //the place it turns about, in it
			sf::RenderTexture colours, normals, rooms, glows;   //(the normals' alpha: 1 + the height over the lowest deck)
		};
		std::vector<std::unique_ptr<picture>> pictures;
		turnPictures picturesOf;
		sf::Vector2u pictureSize;
		float lowest = 0.f, highest = 0.f;    //of what is in them, px over the shown deck's floor
		std::uint64_t pictureUses = 0;
		int made = 0;
		sf::Vector2f pictureFrom;             //where the one being drawn has its top left, on the ship's grid
		sf::Shader spotPass, turnPass, figurePass;
		sf::RenderTexture spots;              //which height of each picture shows at each pixel
		picture* pictureAt(int _heading);
		bool drawOn(sf::RenderWindow* _window, const std::vector<deck>& _decks, float _dt, bool _paused, bool _viewOn, picture* _into);
		struct { const station* body = nullptr; std::uint64_t revision = 0, generation = 0; std::vector<std::pair<std::string, std::string>> looks; size_t next = 0; int from = 0; } turnsToCome;

		//a sprite's maps: its normals (rgb, the way each pixel faces; alpha, its height above the floor in px) and its glow
		struct artMaps
		{
			sf::Texture normals;
			sf::Texture glow;
			bool glows = false;
			float tallest = 0.f;
		};
		const artMaps& mapsFor(const tileObject& _object);

		//a thing that lights, and where steam or smoke comes from
		struct lightThing
		{
			tileObject* object = nullptr;
			sf::Vector2i tile;          //its tile (a big machine: its front tile, where it is drawn)
			sf::Vector2f floor;         //on its own grid: the floor point under its light
			int room = 0;               //its room on its deck
			float phase = 0.f;
		};
		struct ventThing
		{
			tileObject* object = nullptr;
			sf::Vector2f at;            //on its own grid
			float due = 0.f;
		};
		//what the lighting knows of a deck: its rooms (by tile index), its lights, vents and cables
		struct deckScan
		{
			std::uint64_t revision = 0;
			std::uint64_t generation = 0;
			int heading = 0;            //its deck's (turning.h)
			std::vector<int> rooms;
			int roomCount = 0;
			std::vector<lightThing> lights;
			std::vector<ventThing> vents;
			std::vector<sf::Vector2i> cables;
			bool generator = false;     //a generator on it, working or not (lamps there without power have had it fail)
			bool joinsFloors = false;   //floors and open tiles joined (a deck with terrain)
			std::vector<char> openSided; //by room: a floor of it ends with no wall there (what is in it is seen under its roof)
			std::vector<char> outdoor;  //by room: it has open tiles (out in the open: the sun reaches it)
		};
		deckScan& scanOf(isometricLevel& _level, bool _joinFloors);
		//the room a sprite on a tile is seen in: a front wall's face is seen from the tile beyond it
		int roomOf(isometricLevel& _level, const deckScan& _scan, const tileObject& _object, sf::Vector2i _tile) const;

		struct particle
		{
			sf::Vector2f position, velocity;    //screen grid px, px/s
			float age = 0.f, life = 1.f, size0 = 4.f, size1 = 4.f, drag = 0.f, gravity = 0.f, floor = 1e9f;
			sf::Color from, to;
			bool additive = false, streak = false;
			const isometricLevel* level = nullptr;
		};
		void burst(sf::Vector2f _at, const isometricLevel* _level);

		bool loaded = false, failed = false;
		sf::Shader roomPass, normalPass, glowPass, blackPass, lightPass, composite, glowSource, blur, adder;
		//each caster's outline from above, a colour a deck (red, green, blue, alpha: the fourth and any over it)
		struct outline { std::unique_ptr<sf::RenderTexture> picture; sf::FloatRect area; std::uint64_t revision = 0, generation = 0; int heading = -1; float by = 0.f; };
		std::map<const isometricLevel*, outline> outlines;
		const outline* outlineOf(const shadowCaster& _caster);
		sf::Shader flatPass;   //one colour (id) wherever it draws: the terrain's rooms, and its black in the glow
		sf::RenderTexture normals, rooms, colours, glows, lightMap, scene, glowA, glowB;
		//the normals, rooms and glow kept as drawn without who moves about (the player): copied into the three above each
		//frame, with a patch round each one drawn again
		sf::RenderTexture normalsKept, roomsKept, glowsKept;
		sf::FloatRect keptArea;                 //the world they show: the screen when they were drawn, and a margin round it
		std::uint64_t keptGeneration = 0;       //counts their drawings (the glow's is drawn again with them)
		sf::Vector2u size;
		sf::Texture levels;                     //256 x 1: each glowing thing's glow this frame (halved: up to 2)
		std::vector<sf::Uint8> levelPixels;
		sf::Texture dot;                        //a soft dot for particles
		std::map<std::pair<const sf::Texture*, const tileTypeInfo*>, artMaps> maps;
		std::uint64_t mapsGeneration = 0, mapsSeen = 0;
		std::map<const isometricLevel*, deckScan> scans;
		//what the cached pictures were drawn for: the normals and rooms, and the glow (those and the tool highlights)
		std::vector<float> drawnFor, glowDrawnFor;
		std::vector<particle> particles;
		std::mt19937 random{ 11 };
		float clock = 0.f;
		int lightCount = 0;
		//the flash of sparks: where, how long ago
		struct flash { const isometricLevel* level = nullptr; sf::Vector2f at; int room = 0; float age = 9.f; };
		std::vector<flash> flashes;
		std::vector<std::pair<const isometricLevel*, sf::Vector2i>> sparksWanted;
		bool randomSparksWanted = false;
		//generators that had tripped last frame (to spark as one trips), and how long until each hot cable sparks again
		std::map<std::pair<const electricalNetwork*, int>, bool> tripped;
		std::map<std::pair<const isometricLevel*, int>, float> cableDue;
		const isometricLevel* onScreen = nullptr;
	};
}
