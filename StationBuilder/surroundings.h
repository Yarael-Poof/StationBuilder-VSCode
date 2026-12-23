#pragma once
#include <SFML/Graphics.hpp>
#include <memory>
#include <vector>
#include "lighting.h"
#include "world.h"

//what is round a ship under way, drawn where it really is: the station, asteroids, a planet's ground and other ships; and
//ships flying past a body at rest. bodies turned alike share a grid and are drawn together (so each hides what is behind it);
//the others are drawn apart, each lot on its own grid, under or over the body on screen
namespace surroundings
{
	//bodies turned another way than the one on screen: their decks, on the first one's grid
	struct group
	{
		std::vector<lighting::deck> decks;
		std::vector<vessel*> bodies;
		vessel* first = nullptr;       //whose grid it is, and the deck of it they are seen from
		int deck = 0;
		float past = 0.f;              //a ship between two headings: how far past the one it is at
		bool whole = false, roofs = false, uncut = false;
		sf::Vector2f shift;     //a place on that grid + shift is its place on the screen's (world px)
		bool over = false;      //drawn after the body on screen, else before it
		std::vector<lighting::shadowCaster> casters;   //the ships in the air over it
		float floorOverGround = 0.f;   //as lighting::renderer has it
	};
	struct scene
	{
		//what is drawn on the grid of the body on screen (exteriorView::stackOf): the bodies beside it, and those turned as it
		//is and near enough to hide some of it
		std::vector<besideVessel> together;
		std::vector<group> apart;
		std::vector<lighting::shadowCaster> casters;   //the ships in the air over what is drawn together
		bool overGround = false;       //a world's ground is below (floorOverGround: as lighting::renderer has it)
		float floorOverGround = 0.f;
	};
	//_shown: the deck on screen. _whole, _roofs, _uncut: as exteriorView has them. only what can be in _view. _lag: game
	//seconds the screen is behind the last tick (what moves is drawn between two ticks). turns the bodies it finds as they
	//are to be drawn, and brings their line pieces up to date
	//_smooth: ships are drawn at any angle, not only the eight (_past: how far past its heading the body on screen is)
	scene around(world& _world, vessel& _here, int _shown, bool _whole, bool _roofs, bool _uncut, const sf::View& _view, double _lag,
		bool _smooth = false, float _past = 0.f);
	//makes sure _renderer has the pictures to draw a ship so far past the heading it is at (lighting::renderer::turn), of its
	//deck _shown as around has it: the two nearest, and with time over the next. the pictures are about
	//its middle (turnMiddle, set here). false if it can't be: it is drawn at its nearest heading
	bool keepTurning(lighting::renderer& _renderer, vessel& _body, int _shown, bool _whole, bool _roofs, bool _uncut, float _past);
	//another body lies within so many metres (or a planet's surface is below)
	bool anyWithin(world& _world, const vessel& _here, double _metres);

	//draws groups lit as _like is, each with a lighting of its own (which keeps its pictures from frame to frame)
	class painter
	{
	public:
		//those under, or those over, the body on screen
		void draw(sf::RenderWindow& _window, const scene& _scene, bool _over, const lighting::renderer& _like, float _dt, bool _paused);
	private:
		std::vector<std::unique_ptr<lighting::renderer>> lights;
	};
}
