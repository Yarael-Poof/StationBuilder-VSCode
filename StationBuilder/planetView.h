#pragma once
#include <SFML/Graphics.hpp>
#include <string>
#include "flight.h"
#include "lighting.h"

class world;
struct vessel;

//a planet as a ship sees it (world.h, orbitPlan): a globe from space, the way down to its landing site and back up, and more
//land round the site while a ship flies over it, so that its square never shows.
//all of it is drawn the way the tiles are: seen from 30 degrees over the ground, with no perspective. the ground under the
//ship is then squashed by half on the globe as it is on a tile, so the one grows into the other. the planet grows as the
//ship comes down; the ship stays as big as it is. last the site itself is drawn, small at first, by the game's own lighting
namespace planetView
{
	//where a ship is between far out and the ground
	struct look
	{
		bool on = false;        //a planet to see
		int region = -1;        //whose
		double away = 0.0;       //0 in orbit .. 1 far off (in transit)
		double down = 0.0;      //0 in orbit .. 1 over the landing site, where it flies as it does anywhere
		bool sinking = false;   //on the way down
		double seconds = 0.0;   //game time on the screen (it runs on between ticks), for what moves by itself
		vec2 course;            //in transit: the way to it (unit, in space)
	};
	//_lag: game seconds the screen is behind the last tick
	look lookOf(const world& _world, const vessel& _ship, double _lag);
	//near enough to the ground on the way down (or up) that the site itself is drawn
	bool groundShows(const vessel& _ship, double _lag);
	//the sun on the ship: its region's; in transit the planet's, coming up as it nears
	lighting::sunlight sunOn(const world& _world, const look& _look);
	//how much of the ambient light of space there still is (lighting's outsideShare): less on the way down
	float spaceShare(const look& _look);
	//how high that is, in words: "120 km", "850 m"
	std::string altitude(double _down);

	//where the planet is on the screen for a ship: px from the window's top left, y down
	struct place
	{
		float scale = 1.f;          //the ground's size on the screen, 1: as it is played on
		float radius = 0.f;         //the planet's, px
		float tilt = 0.f;           //rad: how away the landing site is turned from facing the screen
		sf::Vector2f site;          //the middle of the landing site
		sf::View ground;            //the window's view to draw the site with, so that it lies there
		float zoom = 1.f;           //screen px for a world px
	};

	class painter
	{
	public:
		//where it all is this frame. _shown: the deck on screen. _lean: as shipView::attitude has it
		place placeOf(world& _world, vessel& _here, int _shown, const look& _look, const sf::View& _view, sf::Vector2u _window, double _lean) const;
		//before the window is cleared: a part of the picture of the landing site, if one is wanted (it uses the window to draw it)
		void takePicture(sf::RenderWindow& _window, world& _world, vessel& _here, int _shown, const look& _look, const lighting::settings& _options);
		//the planet, over the stars and under everything else
		void drawGlobe(sf::RenderWindow& _window, world& _world, const look& _look, const place& _place);
		//over the site's own ground: the land round it, and dust as the ship touches down
		void drawLand(sf::RenderWindow& _window, world& _world, vessel& _here, const look& _look, const place& _place);
		//hot gas round a ship coming down into air, once the ship is drawn. _covered: where it is (lighting::renderer::covered)
		void drawHeat(sf::RenderWindow& _window, world& _world, const look& _look, const sf::Texture& _covered);
		//the name of the landing site, by its place on the globe (on the GUI)
		void drawMarker(const world& _world, const look& _look, const place& _place, float _scale) const;
		//the region's air as it is on the screen: none in orbit, all of it over the site
		static float airShare(const look& _look, const place& _place);
		bool ready() { return load(); }
		bool pictured(int _region) const { return shown.region == _region; }

	private:
		bool load();
		//the site's edge is on the screen, or nearly
		static bool edgeInSight(const place& _place, sf::Vector2u _window, int _tiles);
		//how much of the site itself is seen, over its picture
		static float liveShare(const place& _place);
		void setPlanet(world& _world, int _region, const place& _place, sf::Vector2u _window);
		bool loaded = false, failed = false;
		sf::Shader globe, outline, heat, dusty;

		//the landing site from above, drawn a part a frame, for when it is small (and for the land round it)
		struct picture
		{
			sf::Texture texture;
			int region = -1;
			float azimuth = 0.f, elevation = 0.f, strength = 0.f;   //the sun it was drawn in
		};
		picture shown, making;
		int part = -1;
		lighting::renderer light;

		sf::RenderTexture shipShape;
	};
}
