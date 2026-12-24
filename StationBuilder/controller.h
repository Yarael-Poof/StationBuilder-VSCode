#pragma once
#include <array>
#include <memory>
#include <string>
#include "flight.h"

//game controllers: the Xbox One controller, and the Steam Deck's own controls. on Windows they are read through XInput, not
//SFML: SFML reads them through DirectInput, where both triggers share one axis and can't be told apart. Steam shows the
//Deck's controls to a Windows game (run through Proton) as an Xbox controller, so there they come the same way. elsewhere
//SFML reads them.
//the names the buttons go by, and their pictures, are in controllerGlyphs.h
enum class padButton { a, b, x, y, lb, rb, view, menu, leftStick, rightStick, up, down, left, right, count };
const int padButtons = int(padButton::count);

//which names its buttons have on it
enum class padKind { xbox, deck };

//how a controller is held at one moment. sticks -1..1 (right and down are +), triggers 0..1
struct padState
{
	std::array<bool, size_t(padButtons)> down{};
	float leftX = 0.f, leftY = 0.f, rightX = 0.f, rightY = 0.f;
	float leftTrigger = 0.f, rightTrigger = 0.f;
	bool isDown(padButton _button) const { return down[size_t(_button)]; }
	//anything pressed or pushed
	bool any() const;
};

//where controllers are read from (the tests have one of their own)
class padSource
{
public:
	virtual ~padSource() = default;
	virtual int slots() const = 0;
	//the controller in a slot as it is now, with no dead zones taken off. false: none there
	virtual bool read(int _slot, padState& _state) = 0;
	//the computer's own
	static std::unique_ptr<padSource> system();
};

namespace padTuning
{
	const float leftDead = 0.24f, rightDead = 0.265f, triggerDead = 0.12f;   //what a stick or trigger at rest may read (XInput's own)
	const float turnDead = 0.2f;        //(after that) a stick pushed up or down leans to the side a little: not a turn
	const double lookEvery = 1.0;       //s between looks for a controller in an empty slot: asking one is slow
}

class gamepad
{
public:
	explicit gamepad(std::unique_ptr<padSource> _source = padSource::system(), padKind _kind = kindHere());

	//each frame. _seconds since the last one. _listen: the game's window is in front (else nothing counts as held)
	void update(double _seconds, bool _listen = true);
	//a key was pressed: the key names are shown again, until the controller is next touched. (the mouse doesn't do this: the
	//Deck's trackpads move it)
	void keyboardUsed() { shown = false; }

	bool connected() const { return slot >= 0; }
	//the buttons' pictures are to be shown, not the keys: from when it is plugged in
	bool inUse() const { return connected() && shown; }
	padKind kind() const { return which; }
	const padState& now() const { return state; }
	bool held(padButton _button) const { return state.isDown(_button); }
	bool pressed(padButton _button) const { return state.isDown(_button) && !before.isDown(_button); }
	//"controller connected" or "controller disconnected", once
	std::string takeNews();

	//how it flies a ship: right trigger thrust, left trigger back, left stick turn, LB and RB slide
	manualControls flying() const;

	//on a Steam Deck: Steam says so to the games it starts, through Proton too
	static padKind kindHere();

private:
	std::unique_ptr<padSource> source;
	padKind which;
	int slot = -1;
	bool shown = false;
	double untilLook = 0.0;
	padState state, before;
	std::string news;
	//looks in every slot but the one in use: a first controller, or another one that is being pressed
	void look();
};
//both at once: the stronger of the two for each
manualControls together(const manualControls& _a, const manualControls& _b);
