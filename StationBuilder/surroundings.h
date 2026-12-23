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
		sf::Vector2f shift;     //a place on that grid + shift is its place on the screen's (world px)
		bool over = false;      //drawn after the body on screen, else before it
	};
	struct scene
	{
		//what is drawn on the grid of the body on screen (exteriorView::stackOf): the bodies beside it, and those turned as it
		//is and near enough to hide some of it
		std::vector<besideVessel> together;
		std::vector<group> apart;
	};
	//_shown: the deck on screen. _whole, _roofs, _uncut: as exteriorView has them. only what can be in _view. _lag: game
	//seconds the screen is behind the last tick (what moves is drawn between two ticks). turns the bodies it finds as they
	//are to be drawn, and brings their line pieces up to date
	scene around(world& _world, vessel& _here, int _shown, bool _whole, bool _roofs, bool _uncut, const sf::View& _view, double _lag);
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
