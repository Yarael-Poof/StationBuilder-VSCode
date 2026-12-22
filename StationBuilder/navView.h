#pragma once
#include "flight.h"
#include <SFML/Window/Event.hpp>
#include <imgui.h>
#include <string>

class world;
struct ImFont;

//the nav map (N): the region the screen is in seen from above (world.h: its bodies, and its edge), as a terminal's
//vector display. every vessel is drawn as its decks'
//outline (floors filled, frames open, equipment outside shaded), turned to its heading, with its name and speed; the
//selected ship's velocity, trail and target show too. it is drawn into ImGui's background (so it glows like the rest
//of the GUI) in place of the deck view.
//mouse: the wheel zooms, a right drag moves the map, a left click picks a vessel, a right click (without dragging)
//sends the picked ship there on the autopilot. its panel lists the vessels, makes new ships, and shows and flies the
//picked one (autopilot orders, or manual: W thrust, S back, A and D turn, Q and E slide). sending a ship somewhere closes
//the map and shows the ship (shipView.h)
class navMap
{
public:
	//the map, filling the screen. call between ImGui::SFML::Update and Render
	void draw(world& _world, float _scale, ImFont* _font);
	//its panel, pinned to the right with its top at _top. returns its bottom
	float drawPanel(world& _world, float _top, float _scale, ImFont* _font);
	//a mouse event on the map; true if the map used it (so the deck view mustn't)
	bool handleEvent(const sf::Event& _event, world& _world, bool _guiWantsMouse);
	//each frame: the flying keys, for the picked ship in manual (_keysFree: not typing into a text box)
	void readControls(world& _world, bool _keysFree);
	//true if the key flies the picked ship (so it isn't used for anything else while the map is open)
	bool isFlyingKey(sf::Keyboard::Key _key) const;
	//true once after "Go inside" was pressed: main switches the screen to that vessel and closes the map
	bool takeGoInside() { const bool g = goInside; goInside = false; return g; }
	//the ship just sent somewhere (a point, a dock, a parking place, another region), once: main closes the map and shows
	//it on its way. -1 if none
	int takeSent() { const int n = sent; sent = -1; return n; }
	//after "Walk on it": the terrain's vessel number, once (main puts the player on it); -1 if none
	int takeWalkOn() { const int w = walkOn; walkOn = -1; return w; }

	int picked = 0;    //the vessel picked (its number in the world)
	//the sector map (M, or its button): the regions, where they are from each other, ships in transit between them, and
	//sending a ship to one (travel, world.h). it shows by itself while the screen is on a ship in transit
	bool sector = false;

private:
	//the sector map: drawn, its panel, and the mouse on it
	void drawSector(world& _world, float _scale, ImFont* _font);
	float drawSectorPanel(world& _world, float _top, float _scale, ImFont* _font);
	bool handleSectorEvent(const sf::Event& _event, world& _world, bool _guiWantsMouse);
	bool showingSector(world& _world);
	ImVec2 toSectorScreen(vec2 _mm) const;
	void fitSector(world& _world);
	vec2 sectorCentre;              //the sector point (Mm) at the middle of the screen
	double pixelsPerMm = 8.0;
	bool sectorFitted = false;
	int regionPick = 0;             //the region picked on the sector map
	int travelShip = -1;            //the ship it sends (one of the player's)
	std::string travelMessage;
	//the region shown: the one the screen's vessel is in. the picked vessel is kept in it
	int shownRegion(world& _world);
	std::string parkMessage;        //why the last parking order didn't take
	int dockPick = 0;               //the dock picked in the panel's list
	std::string dockMessage;        //why the last docking order didn't take
	ImVec2 toScreen(vec2 _area) const;
	vec2 toArea(ImVec2 _screen) const;
	void fitTo(world& _world);

	vec2 centre;                    //the area point at the middle of the screen
	double pixelsPerMetre = 1.0;
	bool fitted = false;
	bool dragging = false;
	bool dragMoved = false;
	sf::Vector2i dragStart;
	sf::Vector2i dragLast;
	bool goInside = false;
	int walkOn = -1;
	int sent = -1;
};
