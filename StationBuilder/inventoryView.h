#pragma once

class player;
struct ImFont;

//the player's inventory on screen: the hotbar, always there in the bottom right, and the inventory itself (Tab).
//a stack is dragged from one slot to another: onto an empty slot it moves, onto the same solid it tops that up, onto
//another solid the two swap. right click splits a stack in half
namespace inventoryView
{
	//the hotbar: its 5 slots with the keys 1-5 over them, the one in hand lit (a click picks it too), what is in hand,
	//and whether the torch is on. returns the screen y of its top edge
	float drawHotbar(player& _player, float _scale, ImFont* _font);
	//the inventory: the pack's 8 x 4 slots, the hotbar's 5 under them, and what it all weighs. _open: Tab, or its x
	void drawInventory(player& _player, bool& _open, float _scale, ImFont* _font);
}
