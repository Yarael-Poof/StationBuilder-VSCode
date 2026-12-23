#pragma once
#include <string>
#include <utility>
#include <vector>

//how long the parts of drawing a frame take, to where the graphics card has finished each (tools/renders/woodland_render
//turns it on). off, a mark does nothing: waiting for the card slows a frame down
namespace frameTiming
{
	extern bool on;
	//waits until the card has done all it was given. its name, as the driver gives it
	void finish();
	std::string card();
	//the time since the last mark goes to _part (nullptr: to none, a frame starts)
	void mark(const char* _part);
	//each part's time so far, ms, in the order first marked; and started again
	std::vector<std::pair<std::string, double>> taken();
}
