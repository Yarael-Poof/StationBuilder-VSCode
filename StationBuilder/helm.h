#pragma once
#include <string>
#include "flight.h"

class world;
class player;
class tileObject;
struct vessel;
struct ImFont;

//flying a ship by hand: the player, next to a flight console (an item with helm = true) of one of the player's ships, takes
//the helm with E. W, A, S, D, Q and E then fly the ship instead of walking, until it is let go of (Esc).
//taking it changes nothing by itself: an autopilot order goes on until the first flying key. let go of while flying by
//hand, the autopilot brings the ship to a stop
class helmControl
{
public:
	//the flight console within the player's reach, or nullptr
	static const tileObject* consoleNear(world& _world, const player& _player);
	//false, and why, if it can't be taken
	bool take(world& _world, const player& _player, std::string* _whyNot = nullptr);
	void letGo(world& _world);
	//(the world was loaded anew: nothing to let go of)
	void forget() { ship = -1; note.clear(); }
	bool held() const { return ship >= 0; }
	int shipNumber() const { return ship; }
	//the flying keys that are down
	static manualControls keysDown();
	//each frame: the ship steered by _keys (nothing down if the keys are for something else now). it is let go of if the
	//player isn't at the console any more. true while held
	bool update(world& _world, const player& _player, const manualControls& _keys);

	//what the panel's buttons do. each says in the note why it can't
	void leaveDock(world& _world);           //undocks, or leaves where it is parked or landed
	void dockAtNearest(world& _world);       //the autopilot docks it at the nearest dock it fits
	void parkHere(world& _world);           //the autopilot parks it, or lands it (from orbit too)
	void goToOrbit(world& _world);          //up from a planet
	const std::string& lastNote() const { return note; }
	const std::string& notAnswering() const { return trouble; }
	//bottom middle: "E: take the helm" by a console, or the keys and buttons while it is held. _free: nothing else uses the
	//keys (no tool is out). true if "take the helm" was clicked
	bool drawPanel(world& _world, const player& _player, bool _free, float _scale, ImFont* _font);

private:
	int ship = -1;
	manualControls tapped;   //keys pressed since the ship last moved: a quick tap still counts
	double tappedAt = -1.0;  //(game time)
	int pressed = 0;         //ticks a key has been down, to say so if nothing comes of it
	bool waitForE = false;   //the E that took it is still down: not a slide yet
	std::string note, trouble;   //why a button couldn't; what doesn't answer the keys
};
