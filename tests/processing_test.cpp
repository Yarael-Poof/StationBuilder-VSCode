// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
#include <iostream>
#include <fstream>
#include <filesystem>
#include <cmath>
#include "gameManager.h"
#include "tileCatalogue.h"
#include "content.h"
#include "logistics.h"
#include "electricalNetwork.h"
#include "fluidNetwork.h"
#include "thermalNetwork.h"
#include "processing.h"
#include "old_smelter.h"
#include "fixed_sizes.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}
static bool near(double _a, double _b, double _tol = 1e-6) { return std::abs(_a - _b) <= _tol * std::max(1.0, std::abs(_b)); }
static std::string f(double _x, int _d = 2) { char t[48]; snprintf(t, sizeof(t), "%.*f", _d, _x); return t; }
namespace fs = std::filesystem;
static const std::string real = SB_GAME_DIR "/content";
static const std::string cases = SB_WORK_DIR "/processing_cases";
static textureManager tm;
const double dt = 0.1;

static bool put(station& _st, int _x, int _y, const char* _key, int _level = 0)
{
    return _st.getIsoLevel(float(_level))->addObjectToTile(sf::Vector2f(float(_x), float(_y)), _key);
}
static tileObject* find(station& _st, int _x, int _y, const std::string& _key, int _level = 0)
{
    isometricLevel* l = _st.getIsoLevel(float(_level));
    for (tileObject* o : l->levelTiles[l->coords2TileIndex(_x, _y)].allObjects()) if (o->tileTextureKey == _key) return &o->machine();
    return nullptr;
}
static double amountIn(const std::vector<tileObject::heldMaterial>& _list, const std::string& _key)
{
    for (const tileObject::heldMaterial& h : _list) if (h.material == _key) return h.amount;
    return 0.0;
}
//the game's content files, plus some of a test's own
static std::string folder(const std::string& _name, const std::vector<std::pair<std::string, std::string>>& _files, bool _withGame = true)
{
    const std::string path = cases + "/" + _name;
    fs::remove_all(path);
    fs::create_directories(path);
    for (const fs::directory_entry& entry : fs::directory_iterator(real))
        if (entry.path().extension() == ".toml" && (_withGame || entry.path().filename() == "structure.toml" || entry.path().filename() == "materials.toml"))
            fs::copy_file(entry.path(), path + "/" + entry.path().filename().string());
    for (const auto& [file, text] : _files)
        std::ofstream(path + "/" + file) << text;
    return path;
}
static bool said(const std::string& _where, const std::string& _text, bool _error = true)
{
    for (const content::message& m : content::lastReport().messages)
        if (m.error == _error && m.where.find(_where) != std::string::npos && m.text.find(_text) != std::string::npos) return true;
    return false;
}

int main()
{
    check(oldSmelter::load(cases + "/old_smelter"), "the game's content loads with the old smelter");
    check(fixedSizes::write(cases + "/old_smelter") && content::load(cases + "/old_smelter").errors() == 0, "and with containers, tanks and tubes of fixed sizes");
    for (const char* key : { "empty", "floor", "tube", "crate", "cable", "generator", "pipe", "tank", "miningIntake", "smelter", "recycler", "freezer" })
        tm.addTexture(key, "no_such_file.png");
    const materialInfo& ore = *findMaterial("iron_ore");
    const materialInfo& ice = *findMaterial("ice");

    // ---- the catalogue ----
    const tileTypeInfo* smelter = findTileType("smelter");
    const tileTypeInfo* intake = findTileType("miningIntake");
    const tileTypeInfo* recycler = findTileType("recycler");
    check(smelter && intake && recycler && recipes::isProcessor(*smelter) && recipes::isProcessor(*intake) && !recipes::isProcessor(*findTileType("crate")),
        "the smelter, mining intake and recycler make things; a crate doesn't");
    const recipeInfo& smelt = smelter->recipes[0];
    check(smelter->recipes.size() == 1 && smelt.name == "Smelt iron" && near(smelt.seconds, 8) && smelt.inputs.size() == 1 && smelt.inputs[0].first == "iron_ore" &&
        near(smelt.inputs[0].second, 10) && smelt.outputs.size() == 2 && near(recipes::outputPerCycle(smelt, "iron"), 6) && near(recipes::outputPerCycle(smelt, "slag"), 4) &&
        near(smelt.heat, 2000) && near(smelter->maxTemperature, 60), "Smelt iron: 10 kg ore -> 6 iron + 4 slag in 8 s, 2000 W, stops above 60 C");
    const itemSetting* rc = findSetting(*intake, "rc");
    check(rc && rc->hidden && rc->minimum == 0 && rc->maximum == 1 && intake->recipes.size() == 2 && intake->recipes[1].inputs.empty(),
        "the mining intake: two recipes (hidden rc 0..1), no inputs");
    check(recipes::summary(*intake) == "Makes: Mine iron ore (10 s), Mine ice (10 s)", "summary: " + recipes::summary(*intake));
    check(recipes::describe(smelt.outputs) == "6 kg Iron + 4 kg Slag" && recipes::describe(recycler->recipes[0].outputs) == "3 L Water + 2 kg Slag",
        "describe: " + recipes::describe(recycler->recipes[0].outputs));

    // ---- the buffers on their own ----
    {
        tileObject m(&tm, "smelter");
        check(near(recipes::inputRoom(m, ore), 20) && recipes::inputRoom(m, ice) == 0.0, "room for two cycles of ore (20 kg), none for ice");
        check(near(recipes::putInput(m, ore, 25), 20) && near(m.amountOf("iron_ore"), 20) && recipes::inputRoom(m, ore) == 0.0, "putting 25 kg in: 20 fit");
        check(recipes::missingInput(m, smelt).empty() && recipes::fullOutput(m, smelt).empty(), "a cycle's worth in, room out");
        recipes::runCycle(m, smelt);
        recipes::runCycle(m, smelt);
        check(m.contents().empty() && near(amountIn(m.outputs(), "iron"), 12) && near(amountIn(m.outputs(), "slag"), 8), "two cycles: ore used, 12 iron + 8 slag out");
        check(recipes::missingInput(m, smelt) == "iron_ore" && recipes::fullOutput(m, smelt) == "iron", "now it is missing ore, and its output is full (iron first)");
        check(near(recipes::takeOutput(m, "iron", 100), 12) && recipes::fullOutput(m, smelt) == "slag", "taking the iron out: then the slag is what's full");
        // saving: the buffers and the recipe
        tileObject r(&tm, "recycler");
        recipes::choose(r, 1);
        recipes::putInput(r, ice, 5);
        r.outputsToChange().push_back({ "water", 3 });
        const std::string text = r.settingsText();
        tileObject back(&tm, "recycler");
        check(back.applySettingsText(text) && recipes::currentIndex(back) == 1 && near(back.amountOf("ice"), 5) && near(amountIn(back.outputs(), "water"), 3),
            "saved and read back: " + text);
        // changing the recipe sends what the new one doesn't use back out
        recipes::choose(back, 0);
        check(back.contents().empty() && near(amountIn(back.outputs(), "ice"), 5) && near(amountIn(back.outputs(), "water"), 3) && back.progress == 0.0,
            "back to Recycle waste: the ice moves to the output buffer, to go out again");
    }

    // ---- a mining intake feeding a smelter feeding a crate, by tube (no power network: full speed) ----
    {
        station st(&tm); st.appendNewIsoLevel(12, 7, 64, "floor");
        check(put(st, 2, 2, "miningIntake"), "a mining intake on 2,2 - 3,3 (its out port on 3,3 LR)");
        put(st, 4, 3, "tube"); put(st, 5, 3, "tube");
        check(put(st, 6, 3, "smelter"), "a smelter on 6,3 - 7,4 (in on 6,3 UL, out on 7,4 LR)");
        put(st, 8, 4, "tube");
        put(st, 9, 4, "crate");
        tileObject* mine = find(st, 3, 3, "miningIntake");
        tileObject* furnace = find(st, 7, 4, "smelter");
        tileObject* crate = find(st, 9, 4, "crate");
        logisticsNetwork items(st);
        processingSystem machines(st, nullptr, nullptr, nullptr);
        items.update();
        machines.update();
        check(machines.machines().size() == 2 && machines.stateOf(*find(st, 2, 2, "miningIntake")) == machines.stateOf(*mine), "two machines; any of its tiles finds it");
        int endpoints = 0;
        for (const logisticsEndpoint& e : items.endpoints()) endpoints += e.processor;
        check(endpoints == 3, "three machine item ports on the tubes (the intake's out, the smelter's in and out)");
        for (int i = 0; i < 50; i++) { items.tick(dt); machines.tick(dt); }
        check(machines.stateOf(*furnace)->status == machineStatus::waiting && machines.stateOf(*furnace)->about == "iron_ore" &&
            machines.stateOf(*mine)->status == machineStatus::working && near(mine->progress, 0.5, 1e-3), "after 5 s: the intake is half way through its first cycle, the smelter waits for ore");
        for (int i = 0; i < 120; i++) { items.tick(dt); machines.tick(dt); }
        check(machines.stateOf(*furnace)->status == machineStatus::working, "after 17 s: ore has come down the tube and the smelter is working");
        for (int i = 0; i < 430; i++) { items.tick(dt); machines.tick(dt); }
        const double iron = storage::amountOf(*crate, "iron") + amountIn(furnace->outputs(), "iron");
        const double slag = storage::amountOf(*crate, "slag") + amountIn(furnace->outputs(), "slag");
        check(storage::amountOf(*crate, "iron") >= 18.0 && storage::amountOf(*crate, "slag") >= 12.0, "after 60 s the crate has iron (" + f(storage::amountOf(*crate, "iron")) +
            " kg) and slag (" + f(storage::amountOf(*crate, "slag")) + " kg)");
        const int cycles = int(std::round(iron / 6.0));
        check(near(iron, 6.0 * cycles, 1e-6) && near(slag, 4.0 * cycles, 1e-6), "whole cycles: " + std::to_string(cycles) + " x (6 iron + 4 slag)");
        const double oreMade = amountIn(mine->outputs(), "iron_ore") + furnace->amountOf("iron_ore") + 10.0 * cycles;
        check(std::abs(oreMade / 20.0 - std::round(oreMade / 20.0)) < 1e-6 && oreMade >= 60.0, "no ore lost (the intake only makes what the smelter takes): " + f(oreMade, 1) + " kg made, in whole 20 kg cycles");
        // nowhere for the products: the crate full of iron, the smelter's output fills and it stops
        storage::put(*crate, *findMaterial("iron"), 5000);
        for (int i = 0; i < 400; i++) { items.tick(dt); machines.tick(dt); }
        check(machines.stateOf(*furnace)->status == machineStatus::outputFull && machines.stateOf(*furnace)->idle, "the crate full: the smelter's output fills, it stops (" +
            processingSystem::describe(*machines.stateOf(*furnace)) + ")");
    }

    // ---- power: it runs at its power's speed, and switches off while it waits ----
    {
        station st(&tm); st.appendNewIsoLevel(9, 7, 64, "floor");
        put(st, 3, 3, "smelter");                               // 3,3 - 4,4: its power port on 4,3 UR, across from 4,2
        put(st, 4, 2, "cable"); put(st, 5, 2, "cable"); put(st, 5, 2, "generator");
        tileObject* furnace = find(st, 4, 4, "smelter");
        electricalNetwork power(st);
        processingSystem machines(st, &power, nullptr, nullptr);
        auto step = [&](int _ticks) { for (int i = 0; i < _ticks; i++) { power.tick(dt); machines.tick(dt); } };
        auto smelterDevice = [&]() { return power.deviceAt(0, sf::Vector2i(4, 3), 0); };
        step(3);
        const processorState* state = machines.stateOf(*furnace);   //good until the station changes (the list is rebuilt)
        check(state->status == machineStatus::waiting && state->idle && smelterDevice() >= 0 && power.loadIdle(smelterDevice()) &&
            std::abs(power.devices()[smelterDevice()].power.real()) < 1.0, "with no ore it waits, its power switched off (" + f(power.devices()[smelterDevice()].power.real()) + " W)");
        recipes::putInput(*furnace, ore, 20);
        step(1);
        check(state->status == machineStatus::starting && !state->idle, "ore in: it starts (its power comes on next tick)");
        step(1);
        check(state->status == machineStatus::working && state->powerFraction > 0.9 && power.devices()[smelterDevice()].power.real() > 3600.0,
            "working on " + f(state->powerFraction * 100.0, 1) + "% power (" + f(power.devices()[smelterDevice()].power.real(), 0) + " W)");
        const double speed = state->speed;
        step(int(std::ceil(8.0 / speed / dt)) + 1);
        check(near(amountIn(furnace->outputs(), "iron"), 6) && near(furnace->amountOf("iron_ore"), 10), "one cycle in 8 s at " + f(speed * 100.0, 1) + "% speed: 6 kg iron");
        double heat = 0.0;
        int tiles = 0;
        machines.forEachTileHeat([&](int, sf::Vector2i, double _w) { heat += _w; tiles++; });
        check(tiles == 4 && near(heat, 2000.0 * speed, 1e-6), "its smelting heat, " + f(heat, 0) + " W, over its 4 tiles");
        // switched off
        st.getIsoLevel(0)->changeObjectSetting(furnace, "on", 0.0);
        step(2);
        state = machines.stateOf(*furnace);
        check(state->status == machineStatus::off && std::abs(power.devices()[smelterDevice()].power.real()) < 1.0, "switched off: no power, no work");
        st.getIsoLevel(0)->changeObjectSetting(furnace, "on", 1.0);
        // no generator: no power
        st.getIsoLevel(0)->removeTopObjectFromTile(sf::Vector2f(5, 2));
        check(!find(st, 5, 2, "generator"), "the generator removed");
        step(3);
        state = machines.stateOf(*furnace);
        check(state && state->status == machineStatus::noPower && !state->idle, "no generator: it wants power and gets none (" + processingSystem::describe(*state) + ")");
    }

    // ---- too hot: it stops above its max_temperature, and starts again 2 C below ----
    {
        station st(&tm); st.appendNewIsoLevel(8, 6, 64, "floor");
        put(st, 3, 3, "smelter");
        tileObject* furnace = find(st, 4, 4, "smelter");
        thermalNetwork heat(st, nullptr);
        heat.update();
        processingSystem machines(st, nullptr, nullptr, &heat);
        recipes::putInput(*furnace, ore, 20);
        const int node = heat.network().nodeAt(0, sf::Vector2i(3, 4));
        heat.setTemperature(node, 61.0);
        machines.tick(dt);
        check(machines.stateOf(*furnace)->status == machineStatus::tooHot && near(machines.stateOf(*furnace)->temperature, 61.0), "61 C on one of its tiles: too hot");
        heat.setTemperature(node, 59.0);
        machines.tick(dt);
        check(machines.stateOf(*furnace)->status == machineStatus::tooHot, "59 C: still stopped (it waits until 58)");
        heat.setTemperature(node, 57.0);
        machines.tick(dt);
        check(machines.stateOf(*furnace)->status == machineStatus::working, "57 C: working again");
    }

    // ---- liquids out: the recycler melts ice into a tank ----
    {
        station st(&tm); st.appendNewIsoLevel(9, 5, 64, "floor");
        put(st, 2, 2, "recycler");                              // 2,2 - 3,2: liquid out on 3,2 LR
        put(st, 4, 2, "pipe"); put(st, 5, 2, "tank");
        tileObject* unit = find(st, 3, 2, "recycler");
        tileObject* tank = find(st, 5, 2, "tank");
        tank->clearContents();
        st.getIsoLevel(0)->markChanged();
        recipes::choose(*unit, 1);                              // Melt ice
        recipes::putInput(*unit, ice, 20);
        fluidNetwork liquid(st, nullptr);
        processingSystem machines(st, nullptr, &liquid, nullptr);
        for (int i = 0; i < 120; i++) { liquid.tick(dt); machines.tick(dt); }
        const double inTank = tank->amountOf("water");
        check(inTank >= 12.0 && near(inTank + amountIn(unit->outputs(), "water"), 20.0, 1e-6), "12 s: two cycles (20 L of water), " + f(inTank, 1) + " L already in the tank");
        check(machines.stateOf(*unit)->status == machineStatus::waiting && near(machines.stateOf(*unit)->liquidOut, 2.0), "out of ice: it waits; water goes out at 2 L/s");
        // a tank of coolant won't take water: its output fills and it stops
        tank->setContents("coolant", 500);
        st.getIsoLevel(0)->markChanged();
        unit->outputsToChange().clear();
        recipes::putInput(*unit, ice, 20);
        for (int i = 0; i < 120; i++) { liquid.tick(dt); machines.tick(dt); }
        recipes::putInput(*unit, ice, 20);
        liquid.tick(dt); machines.tick(dt);
        check(machines.stateOf(*unit)->status == machineStatus::outputFull && near(amountIn(unit->outputs(), "water"), 20.0) && near(tank->amountOf("coolant"), 500.0, 1e-3),
            "a coolant network takes no water: the output fills (20 L) and it stops");
    }

    // ---- liquids in, and a machine defined here: a freezer takes water from a tank, gives ice to a crate ----
    {
        const std::string path = folder("freezer", { { "freezer.toml",
            "[item.freezer]\nart = \"tiles/heater.png\"\nfootprint = [2, 1]\n"
            "ports = [ { tile = [0, 0], side = \"UL\", carries = \"liquid\", flow = \"in\" }, { tile = [1, 0], side = \"LR\", carries = \"items\", flow = \"out\" } ]\n"
            "[[item.freezer.recipe]]\nname = \"Freeze\"\ntime = 2\nin = { water = 4 }\nout = { ice = 4 }\nheat = -500\n" } });
        fixedSizes::write(path);
        content::load(path);
        check(content::lastReport().errors() == 0 && findTileType("freezer") && recipes::isProcessor(*findTileType("freezer")), "a freezer defined in a test file loads");
        station st(&tm); st.appendNewIsoLevel(9, 5, 64, "floor");
        put(st, 1, 2, "tank"); put(st, 2, 2, "pipe");
        put(st, 3, 2, "freezer");                               // 3,2 - 4,2: water in on 3,2 UL, ice out on 4,2 LR
        put(st, 5, 2, "crate");
        tileObject* tank = find(st, 1, 2, "tank");
        tileObject* crate = find(st, 5, 2, "crate");
        fluidNetwork liquid(st, nullptr);
        logisticsNetwork items(st);
        processingSystem machines(st, nullptr, &liquid, nullptr);
        for (int i = 0; i < 100; i++) { liquid.tick(dt); items.tick(dt); machines.tick(dt); }
        const double frozen = storage::amountOf(*crate, "ice") + amountIn(find(st, 4, 2, "freezer")->outputs(), "ice");
        check(frozen >= 11.99 && std::abs(frozen / 4.0 - std::round(frozen / 4.0)) < 1e-6, "10 s: " + f(frozen, 0) + " kg of ice made, " + f(storage::amountOf(*crate, "ice"), 1) + " kg in the crate");
        check(tank->amountOf("water") < 1000.0 - frozen + 1e-6, "the water came out of the tank (" + f(tank->amountOf("water"), 1) + " L left)");
        double heat = 0.0;
        machines.forEachTileHeat([&](int, sf::Vector2i, double _w) { heat += _w; });
        const processorState* freezer = machines.stateOf(*find(st, 4, 2, "freezer"));
        check(freezer->status == machineStatus::working ? near(heat, -500.0) : heat == 0.0, "a negative heat cools: " + f(heat, 0) + " W while " +
            machineStatusName(freezer->status));
    }

    // ---- problems in a recipe are told clearly ----
    {
        content::load(folder("bad", { { "bad.toml",
            "[item.noPort]\nart = \"tiles/heater.png\"\nfootprint = [2, 1]\nports = [ { tile = [1, 0], side = \"LR\", carries = \"items\", flow = \"out\" } ]\n"
            "[[item.noPort.recipe]]\ntime = 2\nin = { iron_ore = 4 }\nout = { iron = 2 }\n\n"
            "[item.badMaterial]\nart = \"tiles/heater.png\"\nports = [ { side = \"LR\", carries = \"items\" } ]\n"
            "[[item.badMaterial.recipe]]\ntime = 2\nin = { unobtainium = 4 }\nout = { iron = 0 }\n\n"
            "[item.boxMaker]\nart = \"tiles/heater.png\"\nstorage = { litres = 100 }\nports = [ { side = \"LR\", carries = \"items\" } ]\n"
            "[[item.boxMaker.recipe]]\nin = { iron = 1 }\n\n"
            "[item.hotThing]\nart = \"tiles/heater.png\"\nmax_temperature = 50\n" } }, false));
        check(said("[item.noPort]", "recipe[0].in: Iron ore is a solid: the machine needs an item port with flow = \"in\" or \"both\""), "a solid input with no item port in");
        check(said("[item.badMaterial]", "\"unobtainium\" isn't a material") && said("[item.badMaterial]", "out.iron: must be a number above 0"), "an unknown material; an amount of 0");
        check(said("[item.boxMaker]", "makes things or stores them") && said("[item.boxMaker]", "recipe[0].time: missing"), "storage that makes things; a recipe with no time");
        check(said("[item.hotThing]", "max_temperature: only machines that make things", false), "max_temperature on something that makes nothing: a warning");
        check(!findTileType("noPort") && !findTileType("boxMaker"), "items with errors are left out");
    }

    // ---- crafted parts: one machine makes them, a crate keeps them, another machine uses them ----
    {
        const std::string ports = "ports = [ { tile = [0, 0], side = \"UL\", carries = \"items\", flow = \"in\" }, { tile = [0, 0], side = \"LR\", carries = \"items\", flow = \"out\" } ]\n";
        content::load(folder("parts", { { "parts.toml",
            "[material.chips]\nname = \"Electronic components\"\nphase = \"solid\"\nicon = \"tiles/crate.png\"\ndensity = 900\nheat_capacity = 800\n\n"
            "[item.press]\nart = \"tiles/crate.png\"\n" + ports + "[[item.press.recipe]]\ntime = 2\nin = { iron = 4 }\nout = { chips = 1 }\n\n"
            "[item.bench]\nart = \"tiles/crate.png\"\n" + ports + "[[item.bench.recipe]]\ntime = 2\nin = { chips = 2 }\nout = { slag = 2 }\n" } }));
        check(content::lastReport().errors() == 0, "a part and the machines that make and use it load");
        for (const char* key : { "press", "bench" }) tm.addTexture(key, "no_such_file.png");
        station st(&tm); st.appendNewIsoLevel(12, 5, 64, "floor");
        put(st, 1, 2, "crate"); put(st, 2, 2, "tube"); put(st, 3, 2, "press"); put(st, 4, 2, "tube"); put(st, 5, 2, "bench"); put(st, 6, 2, "tube"); put(st, 7, 2, "crate");
        tileObject* from = find(st, 1, 2, "crate");
        tileObject* to = find(st, 7, 2, "crate");
        storage::put(*from, *findMaterial("iron"), 40);
        logisticsNetwork items(st);
        processingSystem machines(st, nullptr, nullptr, nullptr);
        items.update(); machines.update();
        for (int i = 0; i < 1500; i++) { items.tick(dt); machines.tick(dt); }
        //(a machine on one tile joins the tubes either side of it, so what it makes goes to both crates)
        const double made = storage::amountOf(*to, "slag") + storage::amountOf(*from, "slag");
        check(near(made, 10, 1e-3) && storage::amountOf(*from, "iron") == 0.0, "40 kg of iron, through 10 kg of components, to 10 kg of what they are used for: " + f(made));
        check(near(storage::put(*to, *findMaterial("chips"), 5), 5) && near(storage::amountOf(*to, "chips"), 5), "a crate keeps components");
    }

    std::cout << (failures == 0 ? "all passed" : std::to_string(failures) + " failed") << "\n";
    return failures == 0 ? 0 : 1;
}
