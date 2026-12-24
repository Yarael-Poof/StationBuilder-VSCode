#pragma once
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <string>
#include <vector>

class world;
struct vessel;
struct ImFont;

//what shows that a ship is under way while the screen is on it (not the nav map): stars streaming past behind it, and
//the flight strip along the top of the screen
namespace shipView
{
	//how what is on screen moves through space, as it is drawn: world px/s along the screen (a tile is 64 x 32)
	struct motion
	{
		sf::Vector2f way;
		bool transit = false;   //between regions
		float rush = 0.f;       //0..1 from as fast as ships usually fly to as fast as they go between regions: longer streaks
	};
	//how a ship is turned on the screen: to the nearest of the eight headings (turning.h). it steps to the next a few degrees
	//past half way, so it doesn't flicker between two
	int headingFor(double _heading, int _now);
	struct attitude
	{
		int heading = 0;
		//rad: how far space is turned on the screen from how it lies, so that a ship flying straight at a heading between two
		//has its stars go straight back past it. it eases, so while the ship turns the stars keep their way
		double lean = 0.0;
		//rad: how far past that heading it really is, _lag game seconds before the last tick. it is drawn turned by as much
		//(lighting::swing); at rest within a couple of degrees of one of the eight it settles square to it
		double past(const vessel& _body, double _lag) const;
		double settled = 0.0;       //0..1
		//_hold: the deck keeps as it is turned for now (a drag over its tiles is going on). _seconds went by. _first: just
		//come on screen. _near: other bodies are about, drawn where they are, so space isn't turned: the stars go past as
		//they do
		void update(const vessel& _body, bool _hold, float _seconds, bool _first, bool _near = false);
	};
	//the same for a ship that isn't the one on screen, at a heading
	double pastHeading(const vessel& _body, int _heading, double _lag);
	//a body that turns on the screen: a ship under way, in transit too (parked, landed and docked ones stand still, at one of the eight)
	bool turns(const vessel& _body);
	//its real speed, not the way its nose points: a ship that drifts sideways sees the stars go sideways
	motion motionOf(const vessel& _body, double _lean = 0.0);
	//stars behind it: out in space (not on a planet's surface)
	bool inSpace(const world& _world, const vessel& _body);

	//three layers of stars, the nearer the faster. each has a trail the way it came from, as long as it is fast; at rest
	//they are points. a painted backdrop can go behind them later
	class starfield
	{
	public:
		starfield();
		//_dt: game seconds since the last frame (0: paused, they keep still)
		void update(const motion& _motion, float _dt, const sf::View& _view, sf::Vector2u _window);
		//the view was moved to keep the ship in its place as it turned: not a drag
		void viewMoved(sf::Vector2f _by) { lastCentre += _by; }
		//over the whole window, whatever its view (which it leaves as it was)
		void draw(sf::RenderWindow& _window) const;

		struct star { sf::Vector2f at; float size = 1.f; sf::Color colour; };
		struct layer
		{
			float depth = 1.f;            //of the ship's speed it moves at
			std::vector<star> stars;      //over a square cell, repeated over the screen
			sf::Vector2f moved;           //how far they have come (screen px, within a cell)
		};
		static constexpr float cell = 2048.f;
		const std::vector<layer>& layers() const { return list; }
		//a layer's trails, screen px: from a star towards where it came from
		sf::Vector2f trail(const layer& _layer) const;

	private:
		std::vector<layer> list;
		sf::Vector2f speed;               //screen px/s
		float rush = 0.f;
		sf::Vector2f lastCentre;
		bool centreKnown = false;
	};

	//what the strip says of a ship under way. show: false for what isn't flying (parked, docked, not a ship)
	struct flightNote
	{
		bool show = false;
		std::string order;       //"to the edge, for Rock field"
		double metresLeft = -1;  //to where it is going, -1: nowhere
		std::string doing;       //"burning", or "0:42 left" in transit
		bool canStop = false;
	};
	flightNote noteOf(world& _world, vessel& _ship);
	//its orders off (travel, docking, parking too), and its speed taken off
	void stop(world& _world, vessel& _ship);
	//the strip, top middle. true if the nav map was asked for
	//(on a narrow screen it goes under what ends at _clearOf, the name in the top left)
	bool drawStrip(world& _world, vessel& _ship, float _scale, ImFont* _font, ImVec2 _clearOf = ImVec2(0.f, 0.f));
}
