#pragma once
#include "controller.h"

//moving through the GUI's panels with a controller. the D-pad moves a highlight over the buttons, lists and tabs of a panel
//(Dear ImGui's own gamepad navigation), and off its edge onto the next panel that way; A presses what is highlighted; the
//View button goes from panel to panel; B puts the highlight away. there is none until the D-pad or View is pressed
namespace padMenu
{
	//for a panel's window flags, in place of ImGuiWindowFlags_NoNav: a panel can be moved to only while a controller is in use.
	//(one that has ImGuiWindowFlags_NoNav itself never can)
	int windowFlags();

	//each frame, before ImGui::SFML::Update. _keepWithStick: the left stick doesn't put the highlight away (it is flying a ship).
	//_first: the window the highlight comes up in, if it is showing, or else _orElse
	void update(const gamepad& _pad, float _seconds, bool _keepWithStick, const char* _first, const char* _orElse);
	//the highlight is up: A is for what it is on
	bool active();
	//B: closes an open list or question, or puts the highlight away. false if there was nothing of the kind
	bool back();
	//how far the right stick scrolls what it is for, this frame (px)
	float scroll();
}
