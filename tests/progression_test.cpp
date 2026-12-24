// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// the tech tree: read from progression/techtree.toml beside the content files, with what is wrong with it said; what its
// techs unlock is locked until they are learnt (items with their whole menu entry, recipes, materials' names, kinds of
// region), all of it kept in the save. with no tree, and in saves from before there was one, nothing is locked
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include "small_ship.h"
#include "content.h"
#include "decks.h"
#include "gameManager.h"
#include "logistics.h"
#include "materialIcon.h"
#include "processing.h"
#include "progression.h"
#include "repair.h"
#include "simulation.h"
#include "tileCatalogue.h"
#include "world.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << std::endl;
    if (!_ok) failures++;
}
namespace fs = std::filesystem;
static const std::string game = SB_WORK_DIR "/progression_game";
static textureManager tm;

// the content files again, with this tree beside them ("": none)
static void readWith(const std::string& _tree)
{
    fs::create_directories(game + "/progression");
    if (_tree.empty()) fs::remove(game + "/progression/techtree.toml");
    else std::ofstream(game + "/progression/techtree.toml") << _tree;
    content::load(game + "/content");
}
static bool said(const std::string& _text, bool _error)
{
    for (const content::message& m : content::lastReport().messages)
        if (m.error == _error && (m.where + " " + m.text).find(_text) != std::string::npos) return true;
    return false;
}
static int saidOfTree()
{
    int n = 0;
    for (const content::message& m : content::lastReport().messages) n += m.where.find("techtree") != std::string::npos;
    return n;
}
static std::string textOf(const std::string& _file)
{
    std::ifstream in(_file);
    std::stringstream all;
    all << in.rdbuf();
    return all.str();
}

static const char* const tree = R"(
[branch.b]
name = "B"
[tech.basics]
name = "Basics"
branch = "b"
at = [0, 0]
start = true
unlocks.items = ["cable"]
unlocks.materials = ["iron_ore"]
[tech.walls]
name = "Walls"
at = [17, -5]
requires = ["basics"]
minutes = 2.5
cost = { iron = 40 }
found = ["ice"]
unlocks.items = ["wallUL", "riser", "slip_coil"]
unlocks.materials = ["ice", "coolant", "iron"]
unlocks.recipes = ["recycler/Melt ice"]
unlocks.regions = ["ice_field"]
unlocks.events = ["bang"]
[tech.more_walls]
name = "More walls"
unlocks.items = ["wallUL"]
[planned.items.slip_coil]
name = "Slip coil"
)";

int main()
{
    fs::remove_all(game);
    fs::create_directories(game);
    fs::copy(SB_GAME_DIR "/content", game + "/content", fs::copy_options::recursive);

    content::load(game + "/content");
    content::loadArt(tm);

    // ---- a material's icon, which only shows once it is learnt ----
    sf::Texture picture;
    picture.create(8, 8);
    materialInfo shown = *findMaterial("ice");
    shown.iconTexture = &picture;

    // ---- no tree ----
    readWith("");
    progression::newGame();
    check(progression::techs().empty() && progression::canBuild("wallUL") && progression::knowsMaterial("ice") && progression::knowsPlace("ice_field") &&
        progression::knowsRecipe("recycler", "Melt ice") && progression::nameOf("ice") == "Ice", "no tree: nothing is locked");
    check(progression::toText().empty(), "and there is nothing to save");

    // ---- read ----
    readWith(tree);
    check(saidOfTree() == 0 && progression::techs().size() == 3 && progression::techs()[0].key == "basics", "a tree is read, in order, with nothing wrong (planned things aren't mistakes)");
    const progression::techInfo* walls = progression::find("walls");
    check(walls && walls->name == "Walls" && walls->minutes == 2.5 && walls->cost.size() == 1 && walls->cost[0].first == "iron" && walls->cost[0].second == 40.0 &&
        walls->found.size() == 1 && walls->requires_.size() == 1 && walls->events.size() == 1 && walls->at == sf::Vector2i(17, -5), "a tech's fields");

    // ---- locked ----
    progression::newGame();
    check(progression::knows("basics") && !progression::knows("walls") && progression::canBuild("cable") && progression::canBuild("floor"),
        "a new game: the start's techs, and what no tech unlocks");
    check(!progression::canBuild("wallUL") && !progression::canBuild("wallLR") && !progression::canBuild("riserPipe") && progression::techFor("wallLR") == "Walls",
        "a wall locked on every edge, a riser in every kind, with the tech they need");
    check(!progression::knowsRecipe("recycler", "Melt ice") && progression::knowsRecipe("recycler", "Recycle waste") && !progression::knowsPlace("ice_field"), "a recipe and a kind of region locked");
    check(progression::nameOf("iron_ore") == "Iron ore" && progression::nameOf("ice") == "Unknown ore" && progression::nameOf("coolant") == "Unknown liquid" &&
        progression::nameOf("iron") == "Unknown material" && progression::nameOf("slag") == "Slag", "materials not learnt are unknown; iron ore is known");
    {
        const progression::realNames plain;
        check(progression::nameOf("ice") == "Ice", "the content panel still has their real names");
    }
    check(recipes::describe({ { "ice", 10.0 } }) == "10 kg Unknown ore", "in a recipe too");
    {
        const bool before = materialIcon::pictured(shown);
        progression::realNames real;
        check(!before && materialIcon::pictured(shown), "an icon is hidden until its material is learnt; the content panel shows it");
    }

    // ---- a machine on a recipe that isn't learnt ----
    {
        const tileTypeInfo* recycler = findTileType("recycler");
        int melt = 0;
        while (recycler->recipes[size_t(melt)].name != "Melt ice") melt++;
        station st(&tm);
        st.appendNewIsoLevel(12, 12, 64, "floor");
        isometricLevel& level = *st.getIsoLevel(0.f);
        check(level.addObjectToTile(sf::Vector2f(5.f, 5.f), "recycler", "rc=" + std::to_string(melt)), "a recycler set to melt ice");
        processingSystem machines(st, nullptr, nullptr, nullptr);
        machines.tick(0.1);
        const processorState& state = machines.machines().front();
        check(state.status == machineStatus::noRecipe && processingSystem::describe(state) == "Its recipe hasn't been learnt yet", "it doesn't run");
        progression::learn("walls");
        machines.tick(0.1);
        check(state.status == machineStatus::waiting, "until the recipe is learnt");
    }
    check(progression::canBuild("wallLR") && progression::nameOf("ice") == "Ice" && progression::knowsPlace("ice_field"), "and the rest with it");
    progression::forget("walls");
    progression::learn("more_walls");
    check(progression::canBuild("wallUL") && !progression::canBuild("riser"), "an item two techs unlock needs just one");
    progression::setEverything(true);
    check(progression::canBuild("riser") && progression::knows("walls"), "everything unlocked (testing)");
    progression::setEverything(false);
    check(!progression::canBuild("riser") && progression::knows("more_walls"), "and back to what was learnt");

    // ---- the world: places, and saving ----
    {
        simulationManager sim;
        world w(tm, sim);
        const std::string name = "progressionTest";
        vessel& home = w.add(name, false);
        decks::derelictStation(home.layout);
        progression::newGame();
        bool ice = false;
        for (std::uint32_t seed = 0; seed < 12; seed++) w.startingRegions(seed);
        for (int i = 0; i < w.regionCount(); i++) ice = ice || w.regionAt(i).kind == "ice_field";
        check(!ice && w.regionCount() > 12, "new games' regions leave out a kind that is locked");
        progression::learn("walls");
        const int place = w.chart("ice_field", 5);
        check(place > 0 && w.regionAt(place).kind == "ice_field" && !w.regionAt(place).generated && w.chart("ice_field", 6) == -1 && w.chart("nowhere", 1) == -1,
            "a kind learnt: one place of it on the sector map");

        gameManager files;
        worldFiles::save(w, files);
        progression::newGame();
        check(worldFiles::load(w, files, tm) && progression::knows("walls") && !progression::knows("more_walls") && !progression::everything(), "saved and loaded: the techs learnt");
        std::string saved = textOf(name + ".world");
        progression::setEverything(true);
        worldFiles::save(w, files);
        progression::newGame();
        worldFiles::load(w, files, tm);
        check(progression::everything(), "everything unlocked is kept too");
        saved.erase(saved.find("[progress]"));
        std::ofstream(name + ".world") << saved;
        progression::newGame();
        worldFiles::load(w, files, tm);
        check(progression::everything(), "a save from before the tech tree: everything unlocked");
    }

    // ---- F5 while playing: the content files and the tree, as the designer saves them ----
    {
        station st(&tm);
        st.appendNewIsoLevel(4, 4, 64, "floor");
        st.getIsoLevel(0)->addObjectToTile(sf::Vector2f(1, 1), "bigHeater");
        progression::newGame();
        progression::learn("walls");
        const std::string power = textOf(game + "/content/power.toml");
        std::string hotter = power;
        const size_t at = hotter.find("watts = 5000");
        check(at != std::string::npos, "(the big heater is there to change)");
        hotter.replace(at, 12, "watts = 9000");
        std::ofstream(game + "/content/power.toml", std::ios::binary) << hotter;
        std::ofstream(game + "/progression/techtree.toml") << tree << "\n[tech.hot]\nname = \"Hot\"\nunlocks.items = [\"bigHeater\"]\n";
        content::reload(game + "/content", st, tm);
        const tileTypeInfo* heater = findTileType("bigHeater");
        check(heater && std::abs(230.0 * 230.0 / heater->electrical.loadResistance - 9000.0) < 0.1, "F5: the item has its new power");
        check(progression::techs().size() == 4 && !progression::canBuild("bigHeater") && progression::knows("walls"), "and the new tech locks it, keeping what was learnt");
        check(content::summaryLine(content::lastReport()).find("4 techs") != std::string::npos, "the notice counts the techs: " + content::summaryLine(content::lastReport()));
        std::ofstream(game + "/content/power.toml", std::ios::binary) << power;
        readWith(tree);
    }

    // ---- what is wrong with a file ----
    progression::newGame();
    readWith("[tech.a]\nrequires = [\"b\"]\nunlocks.items = [\"cabel\"]\nminuts = 3\n[tech.b]\nrequires = [\"a\", \"gone\"]\nminutes = -1\ncost = { iron = \"x\" }\n");
    check(said("\"cabel\" isn't an item", false) && said("minuts: not a field", false), "warnings: an item that isn't there, an unknown field");
    check(said("need each other", true) && said("\"gone\" isn't a tech", true) && said("minutes: must be 0 or more", true) && said("cost.iron: must be kg", true),
        "errors: techs that need each other, one that isn't there, bad numbers");
    readWith(tree);
    readWith("[tech.a\n");
    check(said("can't read the file", true) && progression::techs().size() == 3 && !progression::canBuild("riser"), "a file that can't be read leaves the tree as it was");
    readWith("");
    check(progression::techs().empty() && progression::canBuild("riser"), "the file gone: nothing is locked");

    std::cout << (failures == 0 ? "ALL PASSED" : std::to_string(failures) + " FAILED") << std::endl;
    return failures == 0 ? 0 : 1;
}
