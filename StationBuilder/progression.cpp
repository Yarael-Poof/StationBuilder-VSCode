#include "progression.h"
#include "tileCatalogue.h"
#include <toml++/toml.hpp>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <functional>

namespace
{
	using progression::techInfo;

	std::vector<techInfo> tree;
	bool treeRead = false;                  //there is a file (even one that can't be read)
	//what each locked thing is unlocked by: its key, and the techs
	using lockMap = std::map<std::string, std::vector<std::string>>;
	lockMap lockedItems, lockedMaterials, lockedRecipes, lockedRegions;

	bool allKnown = true;                   //until a new game says otherwise (tests, tools)
	std::set<std::string> learnt;           //kept even if the tree loses a tech, in case it comes back
	int real = 0;                           //realNames about

	//the item that stands for its menu entry
	std::string entryOf(const std::string& _item)
	{
		if (const rotationFamily* family = familyOf(_item))
			return family->keys.front();
		if (const kindFamily* kinds = kindFamilyOf(_item))
			return kinds->keys.front();
		return _item;
	}

	bool unlocked(const lockMap& _locks, const std::string& _key)
	{
		if (allKnown)
			return true;
		const auto lock = _locks.find(_key);
		return lock == _locks.end() || std::any_of(lock->second.begin(), lock->second.end(), progression::knows);
	}

	void setLocks()
	{
		lockedItems.clear();
		lockedMaterials.clear();
		lockedRecipes.clear();
		lockedRegions.clear();
		for (const techInfo& t : tree)
		{
			for (const std::string& key : t.items)
				lockedItems[entryOf(key)].push_back(t.key);
			for (const std::string& key : t.materials)
				lockedMaterials[key].push_back(t.key);
			for (const std::string& key : t.recipes)
				lockedRecipes[key].push_back(t.key);
			for (const std::string& key : t.regions)
				lockedRegions[key].push_back(t.key);
		}
	}

	std::string quoted(const std::string& _text)
	{
		std::string out = "\"";
		for (const char c : _text)
		{
			if (c == '"' || c == '\\')
				out += '\\';
			out += c;
		}
		return out + "\"";
	}

	//reads one tech. what is wrong with a field is said, and the field left out
	class techReader
	{
	public:
		techReader(const toml::table& _table, const std::string& _where, std::vector<content::message>& _out) : table(_table), where(_where), out(_out) {}

		void error(const std::string& _text) { out.push_back({ true, where, _text }); }
		void warn(const std::string& _text) { out.push_back({ false, where, _text }); }

		std::string text(const char* _field, const std::string& _fallback)
		{
			return value<std::string>(table, _field, _field, _fallback, "text in quotes");
		}
		bool flag(const char* _field) { return value<bool>(table, _field, _field, false, "true or false"); }
		double number(const char* _field)
		{
			const double n = value<double>(table, _field, _field, 0.0, "a number");
			if (std::isfinite(n) && n >= 0.0)
				return n;
			error(std::string(_field) + ": must be 0 or more");
			return 0.0;
		}
		std::vector<std::string> list(const toml::table& _in, const char* _field, const std::string& _path)
		{
			std::vector<std::string> all;
			const toml::node* node = _in.get(_field);
			if (!node)
				return all;
			const toml::array* array = node->as_array();
			if (!array)
			{
				error(_path + ": must be a list of keys, e.g. [\"cable\"]");
				return all;
			}
			for (const toml::node& each : *array)
			{
				const std::string key = each.value<std::string>().value_or("");
				if (key.empty())
					error(_path + ": must hold only keys in quotes");
				else if (std::find(all.begin(), all.end(), key) == all.end())
					all.push_back(key);
			}
			return all;
		}
		void unknownFields(const toml::table& _in, const std::set<std::string>& _known, const std::string& _path)
		{
			for (auto&& [key, node] : _in)
				if (!_known.count(std::string(key.str())))
					warn(_path + std::string(key.str()) + ": not a field a tech has, ignored");
		}

	private:
		template <typename T> T value(const toml::table& _in, const char* _field, const std::string& _path, const T& _fallback, const char* _wanted)
		{
			const toml::node* node = _in.get(_field);
			if (!node)
				return _fallback;
			const auto found = node->value<T>();
			if (!found)
				error(_path + ": must be " + _wanted);
			return found.value_or(_fallback);
		}

		const toml::table& table;
		const std::string where;
		std::vector<content::message>& out;
	};
}

namespace progression
{
	std::vector<content::message> load(const std::string& _folder, bool& _read)
	{
		namespace fs = std::filesystem;
		std::vector<content::message> out;
		const std::string file = "progression/techtree.toml";
		const fs::path path = fs::path(_folder) / "techtree.toml";
		std::error_code problem;
		_read = treeRead = fs::is_regular_file(path, problem);
		if (!_read)
		{
			tree.clear();
			setLocks();
			return out;
		}
		toml::table all;
		try
		{
			all = toml::parse_file(path.string());
		}
		catch (const toml::parse_error& error)
		{
			out.push_back({ true, file + ":" + std::to_string(error.source().begin.line), "can't read the file: " + std::string(error.description()) +
				(tree.empty() ? " (there is no tech tree: nothing is locked)" : " (the tech tree stays as it was)") });
			setLocks();   //(the items' families may have changed)
			return out;
		}

		//what isn't in the game yet, but is meant to be: not a mistake to name it
		auto planned = [&](const char* _kind, const std::string& _key) {
			const toml::table* kinds = all["planned"].as_table();
			const toml::table* list = kinds ? (*kinds)[_kind].as_table() : nullptr;
			return list && list->contains(_key);
		};

		//the techs, in the order they are in the file
		struct entry { std::string key; const toml::node* node; toml::source_index line; };
		std::vector<entry> entries;
		if (const toml::table* list = all["tech"].as_table())
			for (auto&& [key, node] : *list)
				entries.push_back({ std::string(key.str()), &node, node.source().begin.line });
		std::sort(entries.begin(), entries.end(), [](const entry& _a, const entry& _b) { return _a.line < _b.line; });
		std::vector<techInfo> fresh;
		std::map<std::string, std::string> places;
		for (const entry& e : entries)
		{
			const std::string where = places[e.key] = file + ":" + std::to_string(e.line) + " [tech." + e.key + "]";
			const toml::table* t = e.node->as_table();
			if (!t)
			{
				out.push_back({ true, where, "must be a table: [tech." + e.key + "] followed by its fields" });
				continue;
			}
			techReader r(*t, where, out);
			techInfo tech;
			tech.key = e.key;
			tech.name = r.text("name", e.key);
			tech.text = r.text("text", "");
			tech.branch = r.text("branch", "");
			if (const toml::array* at = (*t)["at"].as_array(); at && at->size() == 2)
				tech.at = sf::Vector2i(int((*at)[0].value<double>().value_or(0.0)), int((*at)[1].value<double>().value_or(0.0)));
			tech.start = r.flag("start");
			tech.any = r.flag("any");
			tech.minutes = r.number("minutes");
			tech.requires_ = r.list(*t, "requires", "requires");
			tech.found = r.list(*t, "found", "found");
			if (const toml::node* cost = t->get("cost"))
			{
				if (!cost->is_table())
					r.error("cost: must be kg of materials, e.g. { iron = 100 }");
				else
					for (auto&& [key, kg] : *cost->as_table())
					{
						const double amount = kg.value<double>().value_or(-1.0);
						if (std::isfinite(amount) && amount >= 0.0)
							tech.cost.push_back({ std::string(key.str()), amount });
						else
							r.error("cost." + std::string(key.str()) + ": must be kg, 0 or more");
					}
			}
			if (const toml::node* unlocks = t->get("unlocks"))
			{
				if (!unlocks->is_table())
					r.error("unlocks: must be lists of keys, e.g. unlocks.items = [\"cable\"]");
				else
				{
					const toml::table& u = *unlocks->as_table();
					tech.items = r.list(u, "items", "unlocks.items");
					tech.materials = r.list(u, "materials", "unlocks.materials");
					tech.recipes = r.list(u, "recipes", "unlocks.recipes");
					tech.regions = r.list(u, "regions", "unlocks.regions");
					tech.abilities = r.list(u, "abilities", "unlocks.abilities");
					tech.events = r.list(u, "events", "unlocks.events");
					r.unknownFields(u, { "items", "materials", "recipes", "regions", "abilities", "events" }, "unlocks.");
				}
			}
			r.unknownFields(*t, { "name", "text", "branch", "at", "start", "any", "minutes", "requires", "found", "cost", "unlocks" }, "");

			//what it names has to be there (or planned)
			auto materialThere = [&](const std::string& _key) {
				const materialInfo* m = findMaterial(_key);
				return (m && !m->removed) || planned("materials", _key);
			};
			for (const std::string& key : tech.items)
			{
				const tileTypeInfo* type = findTileType(key);
				if ((!type || type->removed) && !planned("items", key))
					r.warn("unlocks.items: \"" + key + "\" isn't an item");
			}
			for (const std::string& key : tech.materials)
				if (!materialThere(key))
					r.warn("unlocks.materials: \"" + key + "\" isn't a material");
			for (const std::string& key : tech.found)
				if (!materialThere(key))
					r.warn("found: \"" + key + "\" isn't a material");
			for (const auto& [key, kg] : tech.cost)
				if (!materialThere(key))
					r.warn("cost: \"" + key + "\" isn't a material");
			for (const std::string& key : tech.regions)
				if (!findRegionKind(key) && !planned("regions", key))
					r.warn("unlocks.regions: \"" + key + "\" isn't a kind of region");
			for (const std::string& key : tech.recipes)
			{
				const size_t slash = key.find('/');
				const tileTypeInfo* type = findTileType(key.substr(0, slash));
				const bool there = type && !type->removed && slash != std::string::npos && std::any_of(type->recipes.begin(), type->recipes.end(),
					[&](const recipeInfo& _r) { return _r.name == key.substr(slash + 1); });
				if (!there && !planned("recipes", key))
					r.warn("unlocks.recipes: \"" + key + "\" isn't a machine's recipe (\"smelter/Smelt iron\")");
			}
			fresh.push_back(tech);
		}

		//techs that need one another can't be learnt; nor can one that needs a tech that isn't there
		auto index = [&](const std::string& _key) {
			return int(std::find_if(fresh.begin(), fresh.end(), [&](const techInfo& _t) { return _t.key == _key; }) - fresh.begin());
		};
		std::vector<int> seen(fresh.size(), 0);   //1: on the way through it, 2: done
		std::function<void(int)> walk = [&](int _i) {
			seen[size_t(_i)] = 1;
			for (const std::string& need : fresh[size_t(_i)].requires_)
			{
				const int n = index(need);
				const std::string& where = places[fresh[size_t(_i)].key];
				if (n == int(fresh.size()))
					out.push_back({ true, where, "requires: \"" + need + "\" isn't a tech" });
				else if (seen[size_t(n)] == 1)
					out.push_back({ true, where, "requires: it and \"" + need + "\" need each other, so neither can be learnt" });
				else if (seen[size_t(n)] == 0)
					walk(n);
			}
			seen[size_t(_i)] = 2;
		};
		for (int i = 0; i < int(fresh.size()); i++)
			if (seen[size_t(i)] == 0)
				walk(i);

		tree = std::move(fresh);
		setLocks();
		return out;
	}

	const std::vector<techInfo>& techs() { return tree; }

	const techInfo* find(const std::string& _tech)
	{
		const auto found = std::find_if(tree.begin(), tree.end(), [&](const techInfo& _t) { return _t.key == _tech; });
		return found == tree.end() ? nullptr : &*found;
	}

	void newGame()
	{
		learnt.clear();
		allKnown = false;
	}

	void setEverything(bool _on) { allKnown = _on; }
	bool everything() { return allKnown; }

	bool knows(const std::string& _tech)
	{
		if (allKnown || learnt.count(_tech))
			return true;
		const techInfo* t = find(_tech);
		return t && t->start;
	}

	void learn(const std::string& _tech) { learnt.insert(_tech); }
	void forget(const std::string& _tech) { learnt.erase(_tech); }

	bool canBuild(const std::string& _item) { return allKnown || unlocked(lockedItems, entryOf(_item)); }

	std::string techFor(const std::string& _item)
	{
		if (canBuild(_item))
			return "";
		const techInfo* t = find(lockedItems[entryOf(_item)].front());
		return t ? t->name : "";
	}

	bool knowsRecipe(const std::string& _item, const std::string& _recipe) { return unlocked(lockedRecipes, _item + "/" + _recipe); }
	bool knowsMaterial(const std::string& _material) { return unlocked(lockedMaterials, _material); }
	bool knowsPlace(const std::string& _regionKind) { return unlocked(lockedRegions, _regionKind); }

	bool showsReal(const materialInfo& _material) { return real > 0 || knowsMaterial(_material.key); }

	std::string nameOf(const materialInfo& _material)
	{
		if (showsReal(_material))
			return _material.name;
		if (_material.state == materialInfo::phase::liquid)
			return "Unknown liquid";
		if (_material.state == materialInfo::phase::gas)
			return "Unknown gas";
		//what comes out of the ground is an ore; anything else has been made from one
		const std::vector<groundInfo>& grounds = groundCatalogue();
		const bool dug = std::any_of(grounds.begin(), grounds.end(), [&](const groundInfo& _g) { return _g.yields == _material.key; });
		return dug || _material.key.find("ore") != std::string::npos ? "Unknown ore" : "Unknown material";
	}

	std::string nameOf(const std::string& _material)
	{
		const materialInfo* m = findMaterial(_material);
		return m ? nameOf(*m) : _material;
	}

	realNames::realNames() { real++; }
	realNames::~realNames() { real--; }

	std::string toText()
	{
		//with no tree there is nothing to keep: a tree made later starts with everything unlocked in this save
		if (!treeRead && learnt.empty())
			return "";
		std::string text = "\n[progress]\n";
		if (allKnown)
			text += "everything = true\n";
		text += "techs = [";
		for (const std::string& key : learnt)
			text += (text.back() == '[' ? "" : ", ") + quoted(key);
		return text + "]\n";
	}

	void restore(bool _everything, const std::vector<std::string>& _techs)
	{
		allKnown = _everything;
		learnt = std::set<std::string>(_techs.begin(), _techs.end());
	}
}
