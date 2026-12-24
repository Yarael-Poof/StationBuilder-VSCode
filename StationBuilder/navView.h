#pragma once
#include "controller.h"
#include "flight.h"
#include "uiTheme.h"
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
//sends the picked ship there on the autopilot. the vessels are in the object list (objectList.h); its details show and fly the
//picked one (autopilot orders, or manual: W thrust, S back, A and D turn, Q and E slide). the map stays open when a ship is
//sent somewhere; closing it shows the ship on its way (shipView.h)
class navMap
{
public:
	//the map, filling the screen. call between ImGui::SFML::Update and Render
	void draw(world& _world, float _scale, ImFont* _font);
	//the details of what is picked, a body (and flying it) or a region (and going there), pinned to the right (the map open or
	//not). returns its free edge
	float drawPanel(world& _world, const uiTheme::pin& _at, float _scale, ImFont* _font);
	//the map's buttons, under the object list (objectList.h) while it is open: two lines of them
	void drawButtons(world& _world);

	//the map was opened (what was picked before kept, or the body on screen picked) or closed
	void opened(world& _world, bool _keepPick);
	void shut() { mapOpen = false; }
	//picks a body for the details, in this region or another; or a region
	void pick(world& _world, int _body);
	void pickRegion(world& _world, int _region);
	//what the details are of (-1: the other)
	int pickedBody(world& _world);
	int pickedRegion(world& _world);
	//goes to it on the map: in the middle of the nav map, or its region in the middle of the sector map
	void showBody(world& _world, int _body);
	void showRegion(world& _world, int _region);
	//from the nav map to the sector map, or back
	void toggleSector();
	//true once after something was to be shown on the map while it was closed: main opens it
	bool takeWantMap() { const bool w = wantMap; wantMap = false; return w; }
	//true once after the details' x
	bool takeClosed() { const bool c = closed; closed = false; return c; }
	//a mouse event on the map; true if the map used it (so the deck view mustn't)
	bool handleEvent(const sf::Event& _event, world& _world, bool _guiWantsMouse);
	//each frame, with a controller: the left stick moves a pointer, the right stick the map, the triggers zoom, A picks what is
	//under the pointer, X sends the picked ship there, LB and RB change between the nav map and the sector map
	//(_picks: A isn't for a panel now)
	void usePad(world& _world, const gamepad& _pad, double _seconds, bool _picks = true);
	void drawPointer() const;
	ImVec2 pointerAt() const { return pointer; }
	//each frame: the flying keys, for the picked ship in manual (_keysFree: not typing into a text box)
	void readControls(world& _world, bool _keysFree);
	//true if the key flies the picked ship (so it isn't used for anything else while the map is open)
	bool isFlyingKey(sf::Keyboard::Key _key) const;
	//true once after "Go inside" was pressed: main switches the screen to that vessel and closes the map
	bool takeGoInside() { const bool g = goInside; goInside = false; return g; }
	//the ship just sent somewhere (a point, a dock, a parking place, another region), once: main shows it on its
	//way when the map is closed. -1 if none
	int takeSent() { const int n = sent; sent = -1; return n; }
	//after "Walk on it": the terrain's vessel number, once (main puts the player on it); -1 if none
	int takeWalkOn() { const int w = walkOn; walkOn = -1; return w; }

	int picked = 0;    //the vessel picked (its number in the world)
	//the sector map (M, or its button): the regions, where they are from each other, ships in transit between them, and
	//sending a ship to one (travel, world.h). it shows by itself while the screen is on a ship in transit
	bool sector = false;

private:
	//what the details show: as the map does (the nav map's picked body, the sector map's region), or what the list picked
	enum class shows { byMap, body, region };
	shows detail = shows::byMap;
	int elsewhere = -1;             //the body picked, if it is in another region than the one on the map
	int detailBody() const { return elsewhere >= 0 ? elsewhere : picked; }
	void closeButton();
	bool mapOpen = true;
	bool wantMap = false;
	bool closed = false;
	//the sector map: drawn, its panel, and the mouse on it
	void drawSector(world& _world, float _scale, ImFont* _font);
	float drawSectorPanel(world& _world, const uiTheme::pin& _at, float _scale, ImFont* _font);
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
	//at a place on the screen, on whichever map is showing
	void zoomAt(world& _world, ImVec2 _at, double _notches);
	void pickAt(world& _world, ImVec2 _at);
	void sendTo(world& _world, ImVec2 _at);
	ImVec2 pointer = ImVec2(-1.f, -1.f);   //the controller's (-1: not used yet)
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
