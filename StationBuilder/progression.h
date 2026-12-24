#pragma once
#include <SFML/System/Vector2.hpp>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include "content.h"

struct materialInfo;

//the technology tree, and what the player knows of it. the tree is progression/techtree.toml, made with the designer
//(tools/techtree/, its README describes the file), read whenever the content files are. what a tech unlocks is locked until
//it is learnt; anything no tech unlocks is there from the start, and with no tree there is nothing locked at all
namespace progression
{
	//one tech, as in the file
	struct techInfo
	{
		std::string key;
		std::string name;
		std::string text;                    //what the player reads
		std::string branch;
		sf::Vector2i at;                     //its place in the tree, in the designer's steps of 20 px
		bool start = false;                  //known in a new game
		bool any = false;                    //one of requires is enough
		std::vector<std::string> requires_;  //techs to learn first
		std::vector<std::string> found;      //materials the player must have come across first
		double minutes = 0.0;
		std::vector<std::pair<std::string, double>> cost;   //kg of each material
		std::vector<std::string> items, materials, recipes, regions, abilities, events;   //what it unlocks
	};

	//reads _folder/techtree.toml (no such file: no tree). gives the problems found; a file that can't be read leaves the
	//tree as it was. _read: whether there was a file. content::load calls it once the items and materials are in
	std::vector<content::message> load(const std::string& _folder, bool& _read);
	const std::vector<techInfo>& techs();
	const techInfo* find(const std::string& _tech);

	//---- what the player knows ----
	//a new game: just the techs known from the start
	void newGame();
	//everything unlocked, whatever has been learnt (testing, and saves from before there was a tree)
	void setEverything(bool _on);
	bool everything();
	bool knows(const std::string& _tech);
	void learn(const std::string& _tech);
	void forget(const std::string& _tech);

	//an item can be built. the items that share a menu entry (a wall's four edges, a riser's kinds) go together
	bool canBuild(const std::string& _item);
	//the first tech that would unlock an item, by name: "" if it isn't locked
	std::string techFor(const std::string& _item);
	bool knowsRecipe(const std::string& _item, const std::string& _recipe);
	bool knowsMaterial(const std::string& _material);
	bool knowsPlace(const std::string& _regionKind);

	//what to call a material: its name, or "Unknown ore", "Unknown material", "Unknown liquid" until it is learnt
	std::string nameOf(const materialInfo& _material);
	//the same by key (the key itself if there is no such material)
	std::string nameOf(const std::string& _material);
	//its real name (and icon) can be shown
	bool showsReal(const materialInfo& _material);
	//while one of these is about, nameOf gives every material's real name (the content panel and editor)
	struct realNames
	{
		realNames();
		~realNames();
		realNames(const realNames&) = delete;
		realNames& operator=(const realNames&) = delete;
	};

	//---- saving ----
	//the [progress] table of a .world file, "" if there is nothing to keep
	std::string toText();
	//as saved. a save without the table: everything unlocked
	void restore(bool _everything, const std::vector<std::string>& _techs);
}
