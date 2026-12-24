// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// gases in the pipes: what gas tanks hold and save, spreading out (none made or lost), pressure and warmth, compressors,
// gas kept apart from liquids and other gases, machines that take and give gases, the loader's checks, and a ship that
// burns a gas and takes more on through its dock
#include <algorithm>
#include <iostream>
#include <fstream>
#include <filesystem>
#include <cmath>
#include "gameManager.h"
#include "tileCatalogue.h"
#include "content.h"
#include "contentWriter.h"
#include "decks.h"
#include "electricalNetwork.h"
#include "fluidNetwork.h"
#include "processing.h"
#include "simulation.h"
#include "small_ship.h"
#include "world.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}
static std::string f(double _x, int _d = 3) { char t[48]; snprintf(t, sizeof(t), "%.*f", _d, _x); return t; }
namespace fs = std::filesystem;
static const std::string game = SB_GAME_DIR;
static const std::string cases = SB_WORK_DIR "/gas_cases";
static textureManager tm;
const double dt = 0.1;

static bool put(station& _st, int _x, int _y, const char* _key, const std::string& _settings = "")
{
    return _st.getIsoLevel(0)->addObjectToTile(sf::Vector2f(float(_x), float(_y)), _key, _settings);
}
static tileObject* on(station& _st, int _x, int _y, const std::string& _key)
{
    isometricLevel* l = _st.getIsoLevel(0);
    for (tileObject* o : l->levelTiles[l->coords2TileIndex(_x, _y)].allObjects()) if (o->tileTextureKey == _key) return &o->machine();
    return nullptr;
}
static void hold(station& _st, int _x, int _y, const std::string& _key, const std::string& _material, double _amount)
{
    on(_st, _x, _y, _key)->setContents(_material, _amount);
    _st.getIsoLevel(0)->markChanged();
}
static double total(const fluidNetwork& _net)
{
    double kg = 0.0;
    for (const fluidTank& t : _net.tanks()) kg += t.gas ? t.contents : 0.0;
    return kg;
}
// a copy of the game's content with one more file, and (in every file) some text changed
static std::string folder(const std::string& _name, const std::string& _more, const std::vector<std::pair<std::string, std::string>>& _changes = {})
{
    const std::string path = cases + "/" + _name;
    fs::remove_all(path);
    fs::create_directories(path);
    for (const fs::directory_entry& entry : fs::directory_iterator(game + "/content"))
    {
        if (entry.path().extension() != ".toml") continue;
        std::ifstream in(entry.path(), std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());   //(its changes look across lines)
        for (const auto& [from, to] : _changes)
            for (size_t i = text.find(from); i != std::string::npos; i = text.find(from, i + to.size())) text.replace(i, from.size(), to);
        std::ofstream(path + "/" + entry.path().filename().string(), std::ios::binary) << text;
    }
    std::ofstream(path + "/test_gas.toml") << _more;
    return path;
}
static bool says(const std::string& _item, const std::string& _text, bool _error = true)
{
    tileTypeInfo read;
    for (const content::message& m : content::readItemText("[item.x]\nname = \"X\"\nart = \"a.png\"\n" + _item + "\n", "x", "test", read))
        if (m.error == _error && m.text.find(_text) != std::string::npos) return true;
    return false;
}

int main()
{
    // sizes of the test's own, so the game's gas tank and compressor can be rebalanced. an electrolyser and a machine that
    // turns oxygen and iron into waste
    const std::string more = R"(
[item.testTank]
name = "Test tank"
art = "a.png"
fluid.tank = { litres = 1000, conductance = 5, gas = "oxygen", kpa = 1000, full = false }
[item.testFull]
name = "Test full tank"
art = "a.png"
fluid.tank = { litres = 1000, conductance = 5, gas = "oxygen", kpa = 1000 }
[item.testCompressor]
name = "Test compressor"
art = "a.png"
fluid.pump = { kpa = 800, flow = 100, conductance = 0.5, litres = 10 }
ports = [ { side = "UL", carries = "liquid", flow = "in" }, { side = "LR", carries = "liquid", flow = "out" } ]
[item.splitter]
name = "Splitter"
art = "a.png"
footprint = [2, 1]
ports = [
    { tile = [0, 0], side = "UL", carries = "liquid", flow = "in" },
    { tile = [1, 0], side = "LR", carries = "liquid", flow = "out", only = "oxygen" },
    { tile = [1, 0], side = "UR", carries = "items", flow = "both" },
    { tile = [0, 0], side = "LL", carries = "items", flow = "out" },
]
[[item.splitter.recipe]]
name = "Split"
time = 1
in = { water = 0.9 }
out = { oxygen = 0.8, waste = 0.1 }
[item.burner]
name = "Burner"
art = "a.png"
ports = [ { side = "UL", carries = "liquid", flow = "in" }, { side = "LR", carries = "items", flow = "both" } ]
[[item.burner.recipe]]
name = "Rust"
time = 1
in = { oxygen = 0.3 }
out = { waste = 0.3 }
[item.twoGases]
name = "Two gases"
art = "a.png"
footprint = [2, 1]
ports = [
    { tile = [0, 0], side = "LL", carries = "liquid", flow = "out", only = "hydrogen" },
    { tile = [1, 0], side = "LL", carries = "liquid", flow = "out", only = "oxygen" },
]
[[item.twoGases.recipe]]
name = "Both"
time = 1
out = { hydrogen = 0.01, oxygen = 0.08 }
)";
    const content::report& report = content::load(folder("machines", more));
    for (const content::message& m : report.messages) std::cout << "  " << (m.error ? "error " : "warning ") << m.where << ": " << m.text << "\n";
    check(report.errors() == 0, "the test's gas machines load");
    for (const char* key : { "empty", "floor", "pipe", "tank", "exchanger", "gasTank", "compressor", "testTank", "testFull", "testCompressor", "splitter", "burner", "twoGases" })
        tm.addTexture(key, "no_such_file.png");
    const materialInfo& oxygen = *findMaterial("oxygen");
    const materialInfo& hydrogen = *findMaterial("hydrogen");
    const double fullKg = oxygen.density * 10.0;   // 1000 L at 1000 kPa: ten times what is in it at 100 kPa

    // ---- what a gas tank holds, and saves ----
    {
        tileObject full(&tm, "testFull"), empty(&tm, "testTank");
        check(std::abs(full.amountOf("oxygen") - fullKg) < 1e-6 && empty.contents().empty() && full.settingsText().empty() && empty.settingsText().empty(),
            "placed full (" + f(full.amountOf("oxygen")) + " kg at 1000 kPa) or empty, as its item says: nothing to save");
        const bool read = empty.applySettingsText("@hydrogen=0.25");
        check(read && empty.amountOf("hydrogen") == 0.25 && empty.settingsText() == "@hydrogen=0.25", "any gas goes in, and it saves in kg: '" + empty.settingsText() + "'");
        check(!empty.applySettingsText("@water=5") && empty.amountOf("water") == 0.0, "but no liquid");
        tileObject tank(&tm, "tank");
        check(!tank.applySettingsText("@oxygen=5") && tank.amountOf("oxygen") == 0.0, "and a liquid tank takes no gas");
        check(std::abs(fluid::gasPressure(oxygen, 1000.0, fluid::gasKg(oxygen, 1000.0, 640.0, 85.0), 85.0) - 640.0) < 1e-9, "kg to kPa and back");
        std::string text = contentWriter::itemText(*findTileType("testTank"));
        tileTypeInfo again;
        content::readItemText(text, "testTank", "test", again);
        check(again.fluid.gas && again.fluid.liquid == "oxygen" && again.fluid.fullPressure == 1000.0 && !again.fluid.placedFull, "a gas tank's fields write and read back");
        text = contentWriter::itemText(*findTileType("twoGases"));
        content::readItemText(text, "twoGases", "test", again);
        check(again.ports.size() == 2 && again.ports[0].only == "hydrogen" && again.ports[1].only == "oxygen", "so does what a port passes");
    }

    // ---- spreading out ----
    for (const double start : { fullKg, 0.001 })
    {
        station st(&tm); st.appendNewIsoLevel(12, 3, 64, "floor");
        put(st, 1, 1, "testTank"); put(st, 12, 1, "testTank");
        for (int x = 2; x < 12; x++) put(st, x, 1, "pipe");
        hold(st, 1, 1, "testTank", "oxygen", start);
        fluidNetwork net(st, nullptr);
        net.tick(dt);
        const double first = net.flow(5);
        double least = 1e9, worst = 0.0;
        for (int i = 0; i < 6000; i++)
        {
            net.tick(dt);
            worst = std::max(worst, std::abs(total(net) - start));
            for (int n = 0; n < int(net.network().nodes().size()); n++) least = std::min(least, net.pressure(n));
        }
        check(net.islandState(0) == fluidState::filled && first > 0.0, f(start) + " kg in one tank of two: it flows at once (" + net.flowText(0, first) + ")");
        check(std::abs(net.tanks()[0].contents - net.tanks()[1].contents) < 0.01 * start, "until both hold the same: " + f(net.tanks()[0].contents, 5) + " and " + f(net.tanks()[1].contents, 5) + " kg");
        check(worst < 1e-6 * start && least >= 0.0, "none made or lost (at most " + f(worst / start * 1e9) + " parts in a thousand million), never below 0 kPa");
        const double expected = fluid::gasPressure(oxygen, 2000.0 + 100.0, start);   // the ten pipes' 10 L each count too
        check(std::abs(net.tanks()[0].pressure - expected) < 0.01 * expected, "at the pressure of all their litres: " + f(net.tanks()[0].pressure) + " kPa");
    }

    // ---- warmth ----
    {
        station st(&tm); st.appendNewIsoLevel(3, 3, 64, "floor");
        put(st, 1, 1, "testFull"); put(st, 2, 1, "pipe");
        fluidNetwork net(st, nullptr);
        net.tick(dt);
        const double cool = net.tanks()[0].pressure;
        net.setLiquidTemperature(0, 313.0); net.setLiquidTemperature(1, 313.0);
        net.tick(dt);
        check(std::abs(net.tanks()[0].pressure / cool - 586.15 / 293.15) < 0.01, "twice as hot, twice the pressure: " + f(cool, 1) + " to " + f(net.tanks()[0].pressure, 1) + " kPa");
        put(st, 3, 1, "exchanger");
        for (int i = 0; i < 6000; i++) net.tick(dt);
        check(std::abs(total(net) - fullKg) < 1e-9, "an exchanger added: no gas lost to the change");
    }

    // ---- a compressor ----
    for (const int away : { 1, 8 })
    {
        station st(&tm); st.appendNewIsoLevel(14, 3, 64, "floor");
        put(st, 1, 1, "testTank");
        for (int x = 2; x <= away + 1; x++) put(st, x, 1, "pipe");
        put(st, away + 2, 1, "testCompressor"); put(st, away + 3, 1, "pipe"); put(st, away + 4, 1, "testTank");
        hold(st, 1, 1, "testTank", "oxygen", fullKg * 0.3);
        fluidNetwork net(st, nullptr);
        double worst = 0.0, least = 1e9, back = 0.0, jump = 0.0, before = 0.0;
        for (int i = 0; i < 20000; i++)
        {
            net.tick(dt);
            worst = std::max(worst, std::abs(total(net) - fullKg * 0.3));
            back = std::min(back, net.pumps()[0].flow);
            if (i > 5) jump = std::max(jump, std::abs(net.pumps()[0].flow - before));
            before = net.pumps()[0].flow;
            for (int n = 0; n < int(net.network().nodes().size()); n++) least = std::min(least, net.pressure(n));
        }
        const double low = net.tanks()[0].pressure, high = net.tanks()[1].pressure;
        check(high > 250.0 && high < low * 51.5 && low < high * 0.05, "a compressor " + std::to_string(away) + " tiles from its tank packs one tank into the other: " + f(low, 1) + " and " + f(high, 1) + " kPa");
        check(worst < 1e-6 * fullKg && least >= 0.0 && back >= 0.0 && jump < 0.02, "none lost, nothing below 0 kPa, never backwards, and steady (jumps of " + f(jump * 1000.0) + " g/s at most)");
        // switched off, it holds what it packed
        const double packed = net.tanks()[1].contents;
        station off(&tm); off.appendNewIsoLevel(6, 3, 64, "floor");
        put(off, 1, 1, "testTank"); put(off, 2, 1, "pipe"); put(off, 3, 1, "testCompressor"); put(off, 4, 1, "pipe"); put(off, 5, 1, "testTank");
        hold(off, 5, 1, "testTank", "oxygen", packed);
        electricalNetwork dead(off);
        fluidNetwork still(off, &dead);
        for (int i = 0; i < 1000; i++) still.tick(dt);
        check(std::abs(still.tanks()[1].contents - packed) < 1e-9, "with no power it holds what is past it: nothing runs back");
    }

    // ---- a full tank ----
    {
        station st(&tm); st.appendNewIsoLevel(6, 3, 64, "floor");
        put(st, 1, 1, "testFull"); put(st, 2, 1, "pipe"); put(st, 3, 1, "testCompressor"); put(st, 4, 1, "pipe"); put(st, 5, 1, "testTank");
        hold(st, 5, 1, "testTank", "oxygen", fullKg * 0.9);
        fluidNetwork net(st, nullptr);
        double most = 0.0;
        for (int i = 0; i < 5000; i++) { net.tick(dt); most = std::max(most, net.tanks()[1].pressure); }
        check(most < 1020.0 && net.tanks()[1].pressure > 990.0 && std::abs(total(net) - fullKg * 1.9) < 1e-6, "a tank stops at its full pressure (" + f(most, 1) + " kPa at most, of 1000)");
        check(net.takeLiquid(net.network().nodeAt(0, { 1, 1 }), oxygen, 3.0) > 2.999, "a machine takes 3 kg");
        const double inFirst = net.tanks()[0].contents, inSecond = net.tanks()[1].contents;
        check(std::abs(inFirst - (fullKg * 1.9 - inSecond - 3.0)) < 1e-6 && inSecond > fullKg * 0.9, "from its own side of the compressor");
        check(net.putLiquid(net.network().nodeAt(0, { 5, 1 }), oxygen, 50.0) < 0.6 && net.tanks()[0].contents == inFirst, "one giving gas past the compressor can't fill the tank before it");
        check(net.putLiquid(net.network().nodeAt(0, { 1, 1 }), *findMaterial("water"), 5.0) == 0.0 && net.putLiquid(net.network().nodeAt(0, { 1, 1 }), hydrogen, 5.0) == 0.0, "no water or hydrogen goes into an oxygen network");
    }

    // ---- kept apart ----
    {
        station st(&tm); st.appendNewIsoLevel(4, 3, 64, "floor");
        put(st, 1, 1, "testFull"); put(st, 2, 1, "pipe"); put(st, 3, 1, "tank");
        const double water = on(st, 3, 1, "tank")->amountOf("water");
        fluidNetwork net(st, nullptr);
        for (int i = 0; i < 50; i++) net.tick(dt);
        check(net.islandState(0) == fluidState::mixed && std::abs(total(net) - fullKg) < 1e-9 && on(st, 3, 1, "tank")->amountOf("water") == water, "oxygen joined to water: mixed, and nothing moves");
        on(st, 3, 1, "tank")->clearContents(); st.getIsoLevel(0)->markChanged();
        for (int i = 0; i < 50; i++) net.tick(dt);
        check(net.islandHoldsGas(0) && on(st, 3, 1, "tank")->contents().empty() && std::abs(total(net) - fullKg) < 1e-9, "the water drained: a gas network, and the empty liquid tank takes none of it");
        on(st, 1, 1, "testFull")->clearContents(); hold(st, 3, 1, "tank", "water", 500.0);
        for (int i = 0; i < 50; i++) net.tick(dt);
        check(net.islandState(0) == fluidState::filled && !net.islandHoldsGas(0) && on(st, 1, 1, "testFull")->contents().empty() && std::abs(net.totalLiquid() - 500.0) < 1e-6, "the other way round: a water network, and the empty gas tank takes none of it");
        hold(st, 1, 1, "testFull", "hydrogen", 0.1); on(st, 3, 1, "tank")->clearContents(); put(st, 2, 2, "testFull");
        for (int i = 0; i < 5; i++) net.tick(dt);
        check(net.islandState(0) == fluidState::mixed, "two gases joined: mixed");
    }

    // ---- machines ----
    {
        station st(&tm); st.appendNewIsoLevel(8, 4, 64, "floor");
        put(st, 1, 1, "tank"); put(st, 2, 1, "pipe"); put(st, 3, 1, "splitter"); put(st, 5, 1, "pipe"); put(st, 6, 1, "testTank"); put(st, 7, 1, "burner");
        fluidNetwork net(st, nullptr);
        processingSystem machines(st, nullptr, &net, nullptr);
        double seen = 0.0;
        for (int i = 0; i < 300; i++)
        {
            net.tick(dt); machines.tick(dt);
            seen = std::max(seen, total(net));
        }
        tileObject* splitter = on(st, 3, 1, "splitter");
        tileObject* burner = on(st, 7, 1, "burner");
        double made = 0.0, burnt = 0.0;
        for (const auto& h : splitter->outputs()) if (h.material == "waste") made = h.amount;
        for (const auto& h : burner->outputs()) if (h.material == "waste") burnt = h.amount;
        check(made > 0.1 && burnt > 0.2 && seen > 0.1, "water split into oxygen, piped to the next machine and made into something solid (" + f(made) + ", " + f(burnt) + " kg waiting)");
    }
    {
        // two gases to two tanks apart: the pipes side by side, each joining only its own way
        station st(&tm); st.appendNewIsoLevel(4, 5, 64, "floor");
        put(st, 1, 1, "twoGases");
        put(st, 1, 2, "pipe", "c=6"); put(st, 1, 3, "testTank"); put(st, 2, 2, "pipe", "c=10"); put(st, 3, 2, "testTank");
        fluidNetwork net(st, nullptr);
        processingSystem machines(st, nullptr, &net, nullptr);
        for (int i = 0; i < 300; i++) { net.tick(dt); machines.tick(dt); }
        tileObject* a = on(st, 1, 3, "testTank");
        tileObject* b = on(st, 3, 2, "testTank");
        check(a->amountOf("hydrogen") > 0.2 && b->amountOf("oxygen") > 2.0 && a->contents().size() == 1 && b->contents().size() == 1,
            "a machine giving two gases sends each out of its own port: " + f(a->amountOf("hydrogen")) + " kg of hydrogen, " + f(b->amountOf("oxygen")) + " kg of oxygen");
    }

    // ---- the loader ----
    check(says("fluid.tank = { litres = 10, conductance = 1, gas = \"oxygen\", liquid = \"water\" }", "not both"), "a tank with a gas and a liquid: refused");
    check(says("fluid.tank = { litres = 10, conductance = 1, gas = \"water\" }", "isn't a gas material"), "a gas tank of water: refused");
    check(says("fluid.tank = { litres = 10, conductance = 1, liquid = \"oxygen\" }", "isn't a liquid material"), "a liquid tank of oxygen: refused");
    check(says("fluid.tank = { litres = 10, conductance = 1, kpa = 50 }", "only a gas tank"), "kpa on a liquid tank: refused");
    check(says("ports = [ { side = \"UL\", carries = \"power\", only = \"oxygen\" } ]", "only liquid ports"), "only on a power port: refused");
    check(says("ports = [ { side = \"UL\", carries = \"liquid\", only = \"iron\" } ]", "isn't a liquid or gas"), "a port that passes only iron: refused");
    check(says("ports = [ { side = \"UL\", carries = \"liquid\", flow = \"out\", only = \"hydrogen\" } ]\n[[item.x.recipe]]\ntime = 1\nout = { oxygen = 1 }", "needs a liquid port"), "a recipe whose gas no port passes: refused");
    check(says("ports = [ { side = \"UL\", carries = \"liquid\", flow = \"out\" } ]\n[[item.x.recipe]]\ntime = 1\nout = { oxygen = 1, hydrogen = 1 }", "more than one liquid or gas", false), "two gases out of a port that passes anything: a warning");

    // ---- a ship that burns a gas ----
    // (its propellant made a gas that is as heavy at its tank's pressure, so everything else about the ship is the same)
    const content::report& ships = content::load(folder("ship", "", {
        { "fluid.tank = { litres = 4000, conductance = 5, liquid = \"propellant\" }", "fluid.tank = { litres = 4000, conductance = 5, gas = \"propellant\", kpa = 1000 }" },
        { "liquid = \"propellant\"", "gas = \"propellant\"" }, { "colour = \"#b0e05a\"     # green-yellow\ndensity = 1100", "colour = \"#b0e05a\"\ndensity = 110" },
        { "phase = \"liquid\"\ncolour = \"#b0e05a\"", "phase = \"gas\"\ncolour = \"#b0e05a\"" } }));
    for (const content::message& m : ships.messages) if (m.error) std::cout << "  error " << m.where << ": " << m.text << "\n";
    check(ships.errors() == 0 && findMaterial("propellant")->state == materialInfo::phase::gas, "engines and thrusters load with a gas for fuel");
    {
        fs::current_path(game);
        content::loadArt(tm);
        fs::current_path(cases);
        simulationManager sim;
        world w(tm, sim);
        vessel& port = w.add("gasStation", false);
        decks::startingStation(port.layout);
        put(port.layout, 31, 24, "dockingJetty");
        for (const sf::Vector2i at : { sf::Vector2i(30, 22), sf::Vector2i(30, 23), sf::Vector2i(31, 22), sf::Vector2i(32, 22), sf::Vector2i(31, 23), sf::Vector2i(32, 23) })
            put(port.layout, at.x, at.y, "frame");
        check(put(port.layout, 30, 22, "pipe") && put(port.layout, 30, 23, "pipe") && put(port.layout, 31, 22, "propellantTank"), "a tank of it piped to the station's jetty");
        vessel& ship = w.newShip(smallShip::layout);
        for (int i = 0; i < 10; i++) sim.step();
        const double full = ship.flight.status().fuelKg;
        check(std::abs(full - 4400.0) < 5.0, "its fuel weighs what the gas does: " + f(full, 1) + " kg");
        ship.flight.setManual(true);
        ship.flight.controls.thrust = 1.0;
        for (int i = 0; i < 50; i++) sim.step();
        ship.flight.controls.thrust = 0.0;
        const double burnt = full - ship.flight.status().fuelKg;
        check(std::abs(burnt - 120000.0 / 9000.0 * 4.9) < 3.0, "5 s of full thrust burns " + f(burnt, 1) + " kg (13.3 kg/s)");
        ship.flight.setManual(false);
        std::string why;
        const std::vector<world::dockChoice> choices = w.dockChoices(ship);
        check(!choices.empty() && w.startDocking(ship, choices[0].dock, &why), "Dock: " + why);
        for (int i = 0; i < 8000 && !(w.linkOf(ship) && w.linkOf(ship)->docked); i++) sim.step();
        dockLink* link = w.linkOf(ship);
        check(link && link->docked, "docked");
        if (link)
        {
            const double low = ship.flight.status().fuelKg;
            link->liquid = 1;
            for (int i = 0; i < 100; i++) sim.step();
            check(ship.flight.status().fuelKg > low + 20.0 && link->movesGas, "gas taken on through the dock: " + f(ship.flight.status().fuelKg - low, 1) + " kg (" + link->liquidNote + ")");
        }
    }

    std::cout << (failures == 0 ? "ALL PASS\n" : std::to_string(failures) + " FAILED\n");
    return failures == 0 ? 0 : 1;
}
