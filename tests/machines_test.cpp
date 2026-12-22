// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
#include <iostream>
#include <fstream>
#include <filesystem>
#include <cmath>
#include <map>
#include "gameManager.h"
#include "tileCatalogue.h"
#include "content.h"
#include "electricalNetwork.h"
#include "thermalNetwork.h"
#include "fluidNetwork.h"
#include "lineArt.h"
#include "buildMenu.h"
#include "fixed_sizes.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}
static std::string f(double _x, int _d = 3) { char t[48]; snprintf(t, sizeof(t), "%.*f", _d, _x); return t; }
namespace fs = std::filesystem;
static const std::string game = SB_GAME_DIR;
static const std::string cases = SB_WORK_DIR "/machine_cases";
static textureManager tm;

static bool put(station& _st, int _x, int _y, const char* _key, const std::string& _settings = "")
{
    return _st.getIsoLevel(0)->addObjectToTile(sf::Vector2f(float(_x), float(_y)), _key, _settings);
}
static std::vector<tileObject*> on(station& _st, int _x, int _y)
{
    isometricLevel* l = _st.getIsoLevel(0);
    return l->levelTiles[l->coords2TileIndex(_x, _y)].allObjects();
}
static tileObject* find(station& _st, int _x, int _y, const std::string& _key)
{
    for (tileObject* o : on(_st, _x, _y)) if (o->tileTextureKey == _key) return o;
    return nullptr;
}
static int fixtures(station& _st, int _x, int _y)
{
    int n = 0; for (tileObject* o : on(_st, _x, _y)) n += o->layer == tileLayer::fixture; return n;
}
static std::string readFile(const std::string& _path)
{
    std::ifstream in(_path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}
//the game's content plus one more file, in a folder of its own
static std::string withExtra(const std::string& _name, const std::string& _text)
{
    const std::string folder = cases + "/" + _name;
    fs::remove_all(folder);
    fs::create_directories(folder);
    fs::copy(game + "/content", folder, fs::copy_options::recursive);
    std::ofstream(folder + "/extra.toml") << _text;
    return folder;
}
static bool said(const std::string& _where, const std::string& _text)
{
    for (const content::message& m : content::lastReport().messages)
        if (m.error && m.where.find(_where) != std::string::npos && m.text.find(_text) != std::string::npos) return true;
    return false;
}

int main()
{
    if (!fixedSizes::load(SB_WORK_DIR "/machines_sizes")) return 1;   // (its sums are for containers, tanks and tubes of these sizes)
    for (const char* key : { "empty", "floor", "cable", "light", "pipe", "pump", "tank", "largeTank", "largeGenerator", "plateExchanger", "bigPump", "processor" })
        tm.addTexture(key, "no_such_file.png");

    // ---- turning a footprint ----
    {
        using namespace footprint;
        check(turnCell({ 1, 0 }, { 2, 1 }, 1) == sf::Vector2i(0, 1) && turnCell({ 0, 0 }, { 2, 1 }, 1) == sf::Vector2i(0, 0), "2 x 1 turned once: (1,0) -> (0,1), now along y");
        check(turnCell({ 1, 0 }, { 2, 1 }, 2) == sf::Vector2i(0, 0) && turnCell({ 0, 0 }, { 2, 1 }, 2) == sf::Vector2i(1, 0), "turned twice: the ends swap");
        check(turnCell({ 1, 1 }, { 2, 2 }, 4) == sf::Vector2i(1, 1) && turnCell({ 0, 0 }, { 2, 2 }, 1) == sf::Vector2i(1, 0), "four turns: back where it was; 2 x 2 once: (0,0) -> (1,0)");
        check(turnSide(0, 1) == 1 && turnSide(1, 1) == 3 && turnSide(3, 1) == 2 && turnSide(2, 1) == 0 && turnSide(3, 4) == 3, "sides turn UL -> UR -> LR -> LL");
        const tileTypeInfo& gen = *findTileType("largeGenerator");
        check(turnedSize(gen, 0) == sf::Vector2i(2, 1) && turnedSize(gen, 1) == sf::Vector2i(1, 2) && turnedSize(gen, 2) == sf::Vector2i(2, 1), "the large generator: 2 x 1, turned 1 x 2");
        const std::vector<portInfo> p1 = turnedPorts(gen, 1);
        check(p1.size() == 1 && p1[0].cell == sf::Vector2i(0, 1) && p1[0].side == 2 && p1[0].carries == portInfo::kind::power,
            "its power port (unturned at the LR end) turned once: on (0,1), facing LL");
        check(originFor({ 5, 5 }, { 3, 3 }) == sf::Vector2i(4, 4) && originFor({ 5, 5 }, { 2, 2 }) == sf::Vector2i(5, 5) && originFor({ 5, 5 }, { 1, 3 }) == sf::Vector2i(5, 4),
            "placed with the pointed tile at its middle");
    }

    // ---- placing a big machine ----
    {
        station st(&tm); st.appendNewIsoLevel(8, 8, 64, "floor");
        check(put(st, 3, 3, "largeTank"), "a large tank placed pointing at 3,3");
        tileObject* tank = find(st, 4, 4, "largeTank");
        check(tank && !tank->isPart() && tank->origin == sf::Vector2i(3, 3) && tank->cell == sf::Vector2i(1, 1), "the tank itself is on its front tile, 4,4, its origin 3,3");
        const tileObject* part = find(st, 3, 3, "largeTank");
        check(part && part->isPart() && part->owner == tank && part->cell == sf::Vector2i(0, 0) && find(st, 4, 3, "largeTank") && find(st, 3, 4, "largeTank"),
            "a part on each of its other three tiles, pointing at it");
        check(!put(st, 3, 4, "cable") && !put(st, 4, 4, "pipe") && !st.getIsoLevel(0)->canAddToTile(sf::Vector2f(4, 3), "light"), "nothing else goes on its tiles");
        check(!put(st, 4, 4, "largeTank") && !put(st, 2, 2, "largeTank"), "another large tank overlapping it: refused");
        check(put(st, 5, 3, "largeTank"), "one beside it (5,3 to 6,4): fine");
        put(st, 1, 6, "cable");
        check(!put(st, 1, 5, "largeTank") && !put(st, 8, 8, "largeTank"), "over a cable, or hanging off the level: refused");
        check(part->amountOf("water") == 8000 && part->contents().size() == 1 && !part->holdsContents(), "a part reads the tank's contents (8000 L of water) but holds nothing itself");

        // the bulldozer on any of its tiles takes the whole tank
        check(st.getIsoLevel(0)->removeTopObjectFromTile(sf::Vector2f(3, 4)), "bulldozed at 3,4");
        check(fixtures(st, 3, 3) == 0 && fixtures(st, 4, 3) == 0 && fixtures(st, 3, 4) == 0 && fixtures(st, 4, 4) == 0 && fixtures(st, 5, 3) == 1,
            "all four of its tiles are clear; the other tank is still there");
        check(put(st, 3, 3, "cable"), "and a cable can go there again");

        // turned: the large generator a quarter turn is 1 x 2
        check(put(st, 2, 2, "largeGenerator", "r=1") && find(st, 2, 2, "largeGenerator")->isPart() && find(st, 2, 3, "largeGenerator") && !find(st, 2, 3, "largeGenerator")->isPart() &&
            fixtures(st, 3, 2) == 0, "the large generator turned once: on 2,2 and 2,3 (along y), the machine on 2,3");
        check(st.getIsoLevel(0)->canAddToTile(sf::Vector2f(6, 6), "largeGenerator", "r=1") && !st.getIsoLevel(0)->canAddToTile(sf::Vector2f(6, 8), "largeGenerator", "r=1"),
            "canAddToTile checks the turned footprint");
    }

    // ---- saved once, put back together on load ----
    {
        gameManager gm;
        station st(&tm); st.appendNewIsoLevel(6, 6, 64, "floor");
        put(st, 2, 2, "largeTank");
        put(st, 4, 2, "largeGenerator", "r=3");
        find(st, 3, 3, "largeTank")->setContents("water", 5000);
        gm.saveStationToDisc(&st, "testMachineStation");
        const std::string file = readFile("testMachineStation/0.level");
        size_t count = 0;
        for (size_t at = file.find("largeTank"); at != std::string::npos; at = file.find("largeTank", at + 1)) count++;
        check(count == 1 && file.find("largeTank{@water=5000}") != std::string::npos && file.find("largeGenerator{r=3}") != std::string::npos,
            "saved once each: largeTank{@water=5000}, largeGenerator{r=3}");
        station loaded(&tm);
        check(gm.loadStationFromDisc(&loaded, "testMachineStation", &tm), "reload");
        tileObject* tank = find(loaded, 3, 3, "largeTank");
        check(tank && !tank->isPart() && tank->origin == sf::Vector2i(2, 2) && find(loaded, 2, 2, "largeTank")->owner == tank && find(loaded, 3, 2, "largeTank")->owner == tank &&
            find(loaded, 2, 3, "largeTank")->owner == tank && tank->amountOf("water") == 5000, "the tank comes back whole, with its parts and its 5000 L");
        tileObject* gen = find(loaded, 4, 3, "largeGenerator");
        check(gen && gen->turns() == 3 && find(loaded, 4, 2, "largeGenerator") && find(loaded, 4, 2, "largeGenerator")->owner == gen, "the generator turned three times, on 4,2 and 4,3");
        check(!loaded.getIsoLevel(0)->canAddToTile(sf::Vector2f(2, 2), "cable"), "its tiles are taken again");
    }

    // ---- power through a port ----
    {
        station st(&tm); st.appendNewIsoLevel(8, 4, 64, "floor");
        put(st, 2, 2, "largeGenerator");                    // on 2,2 and 3,2; its power port faces LR from 3,2
        for (int x = 4; x <= 6; x++) put(st, x, 2, "cable");
        put(st, 6, 2, "light");
        put(st, 2, 3, "cable"); put(st, 2, 3, "light");     // beside it, but not at its port
        electricalNetwork power(st);
        power.tick(0.1);
        const tileNetwork& net = power.network();
        check(net.nodeAt(0, sf::Vector2i(2, 2)) < 0 && net.nodeAt(0, sf::Vector2i(3, 2)) >= 0, "the generator is on the network only at its power port's tile (3,2)");
        double lit = 0.0, dark = 0.0;
        for (const electricalDevice& d : power.devices())
        {
            if (d.isSource) continue;
            const sf::Vector2i at = net.nodes()[d.node].tile;
            (at == sf::Vector2i(6, 2) ? lit : dark) += d.power.real();
        }
        check(lit > 55.0 && dark == 0.0, "the light down the cable from its port is lit (" + f(lit, 1) + " W); the one beside its other end isn't");
        double heatOn22 = 0.0, heatOn32 = 0.0, total = 0.0;
        power.forEachTileHeat([&](int, sf::Vector2i _tile, double _w) {
            if (_tile == sf::Vector2i(2, 2)) heatOn22 += _w;
            if (_tile == sf::Vector2i(3, 2)) heatOn32 += _w;
            total += _w;
        });
        double nodeTotal = 0.0;
        for (double w : power.nodeHeatWatts()) nodeTotal += w;
        //the port tile also takes its share of the (tiny) loss in the cable link out of it
        check(heatOn22 > 1.0 && heatOn32 > heatOn22 && heatOn32 - heatOn22 < 0.01 && std::abs(total - nodeTotal) < 1e-9 * nodeTotal,
            "its waste heat is shared over both its tiles (" + f(heatOn22, 2) + " W each, the port tile a touch more for its cable), none lost");
        thermalNetwork heat(st, &power);
        heat.update();
        check(std::abs(heat.heatCapacity(heat.network().nodeAt(0, sf::Vector2i(2, 2))) - (5000.0 + 30000.0)) < 1e-6, "its 60 kJ/K of heat capacity is shared over its two tiles");
    }

    // ---- liquid through big machines ----
    {
        // the large tank on 3,2 - 4,3 (ports on the UL face of 3,2 and the LR face of 4,3), pipes up to its UL port, and a
        // pump turned twice (in UL, out LR) on 2,1 that the pipe at 2,2 doesn't line up with
        station st(&tm); st.appendNewIsoLevel(8, 8, 64, "floor");
        put(st, 2, 1, "pump", "r=2");
        put(st, 3, 2, "largeTank");
        put(st, 1, 1, "pipe"); put(st, 1, 2, "pipe"); put(st, 2, 2, "pipe");
        fluidNetwork fl(st, nullptr);
        fl.tick(0.1);
        const tileNetwork& net = fl.network();
        int internal = 0;
        for (const networkEdge& e : net.edges()) internal += e.internal;
        check(internal == 1 && net.nodeAt(0, sf::Vector2i(4, 2)) < 0 && net.nodeAt(0, sf::Vector2i(3, 2)) >= 0 && net.nodeAt(0, sf::Vector2i(4, 3)) >= 0,
            "the large tank: nodes at its two port tiles only, joined inside it");
        check(fl.tanks().size() == 1 && fl.tanks()[0].object == find(st, 4, 3, "largeTank") && fl.tanks()[0].capacity == 8000 && fl.tanks()[0].liquid == findMaterial("water"),
            "one tank, kept on the machine itself: 8000 L of water");
        check(net.nodes()[net.nodeAt(0, sf::Vector2i(3, 2))].linkSides == 1 && net.nodes()[net.nodeAt(0, sf::Vector2i(4, 3))].linkSides == 8, "its port tiles link only on their port sides");
        check(lineArt::linkedSides(st, 0, sf::Vector2i(2, 2), *find(st, 2, 2, "pipe")) == 8 + 1, "the pipe at 2,2 draws arms to the tank's port (LR) and on to 1,2 (UL)");
    }
    {
        // the plate exchanger: in at one end, out at the other: one network through it, and its heat on its first tile
        station st(&tm); st.appendNewIsoLevel(8, 4, 64, "floor");
        put(st, 1, 2, "tank"); put(st, 2, 2, "pipe"); put(st, 3, 2, "plateExchanger"); put(st, 5, 2, "pipe");
        fluidNetwork fl(st, nullptr);
        fl.tick(0.1);
        check(fl.network().islands().size() == 1 && fl.exchangers().size() == 1 && fl.network().nodes()[fl.exchangers()[0].node].tile == sf::Vector2i(3, 2),
            "the pipe on either end and the tank are one network; one exchanger, on its first tile");
    }

    // ---- machines defined just for the test: a 2 x 1 pump, and a processor (liquid ports, no fluid behaviour) ----
    {
        const std::string folder = withExtra("extra",
            "[item.bigPump]\nart = \"tiles/heater.png\"\nfootprint = [2, 1]\nelectrical.load = { watts = 500 }\n"
            "fluid.pump = { kpa = 150, flow = 4, conductance = 1, litres = 20 }\n"
            "ports = [ { tile = [0, 0], side = \"UL\", carries = \"liquid\", flow = \"in\" }, { tile = [1, 0], side = \"LR\", carries = \"liquid\", flow = \"out\" },\n"
            "          { tile = [0, 0], side = \"LL\", carries = \"power\" } ]\n\n"
            "[item.processor]\nart = \"tiles/heater.png\"\nfootprint = [2, 1]\nelectrical.load = { watts = 1000 }\n"
            "ports = [ { tile = [0, 0], side = \"UL\", carries = \"liquid\", flow = \"in\" }, { tile = [1, 0], side = \"LR\", carries = \"liquid\", flow = \"out\" },\n"
            "          { tile = [1, 0], side = \"UR\", carries = \"power\" }, { tile = [0, 0], side = \"LL\", carries = \"items\", flow = \"out\" } ]\n");
        content::load(folder);
        check(content::lastReport().errors() == 0 && findTileType("bigPump") && findTileType("processor"), "two test machines load");
        {
            // a ring through the big pump (3,2-4,2): it pushes from its UL port to its LR one, through itself
            station st(&tm); st.appendNewIsoLevel(8, 6, 64, "floor");
            put(st, 3, 2, "bigPump");
            for (sf::Vector2i p : { sf::Vector2i(2, 2), sf::Vector2i(2, 3), sf::Vector2i(2, 4), sf::Vector2i(3, 4), sf::Vector2i(4, 4), sf::Vector2i(5, 4), sf::Vector2i(5, 3), sf::Vector2i(5, 2) })
                put(st, p.x, p.y, "pipe");
            put(st, 3, 4, "tank");
            fluidNetwork fl(st, nullptr);
            for (int i = 0; i < 50; i++) fl.tick(0.1);
            check(fl.pumps().size() == 1 && fl.pumps()[0].edge >= 0 && fl.network().edges()[fl.pumps()[0].edge].internal && fl.pumps()[0].flow > 0.5,
                "the big pump pushes through the link inside it: " + f(fl.pumps()[0].flow, 2) + " L/s");
            check(fl.islandState(0) == fluidState::filled && fl.network().islands().size() == 1, "one network, full");
        }
        {
            // the processor: its in and out ports stay separate networks (it will move the liquid itself, later)
            station st(&tm); st.appendNewIsoLevel(8, 4, 64, "floor");
            put(st, 3, 2, "processor");
            put(st, 2, 2, "pipe"); put(st, 1, 2, "tank");
            put(st, 5, 2, "pipe"); put(st, 6, 2, "tank");
            fluidNetwork fl(st, nullptr);
            fl.tick(0.1);
            const tileNetwork& net = fl.network();
            check(net.islands().size() == 2 && net.nodes()[net.nodeAt(0, sf::Vector2i(3, 2))].island != net.nodes()[net.nodeAt(0, sf::Vector2i(4, 2))].island,
                "the processor's in and out ports: two separate networks");
            electricalNetwork power(st);
            power.update();
            check(power.network().nodeAt(0, sf::Vector2i(4, 2)) >= 0 && power.network().nodeAt(0, sf::Vector2i(3, 2)) < 0, "its power port is on its second tile");
        }
        // the build menu turns it, and the ghost's settings carry the turn
        buildMenu menu;
        menu.select("bigPump");
        menu.rotate();
        check(menu.placementKey() == "bigPump" && menu.placementSettings() == "r=1", "R on a machine: r=1");
        menu.rotate(); menu.rotate(); menu.rotate();
        check(menu.placementSettings().empty(), "four turns: back to unturned");
    }

    // ---- what the content files say about ports ----
    {
        const std::string folder = withExtra("bad",
            "[item.inward]\nart = \"tiles/heater.png\"\nfootprint = [2, 1]\nports = [ { tile = [0, 0], side = \"LR\", carries = \"liquid\" } ]\n\n"
            "[item.outside]\nart = \"tiles/heater.png\"\nfootprint = [2, 1]\nports = [ { tile = [2, 0], side = \"LR\", carries = \"liquid\" } ]\n\n"
            "[item.unpowered]\nart = \"tiles/heater.png\"\nfootprint = [2, 2]\nelectrical.load = { watts = 100 }\n\n"
            "[item.twoPower]\nart = \"tiles/heater.png\"\nelectrical.load = { watts = 100 }\nports = [ { side = \"UL\", carries = \"power\" }, { side = \"LR\", carries = \"power\" } ]\n\n"
            "[item.oddPump]\nart = \"tiles/heater.png\"\nfluid.pump = { kpa = 10, flow = 1, conductance = 1 }\nports = [ { side = \"UL\", carries = \"liquid\" } ]\n\n"
            "[item.cablePort]\nart = \"tiles/cable.png\"\nelectrical.conductor = { ohms = 0.01 }\nports = [ { side = \"UL\", carries = \"power\" } ]\n\n"
            "[item.badSize]\nart = \"tiles/heater.png\"\nfootprint = [0, 3]\n\n"
            "[item.badArt]\nart = [\"tiles/heater.png\", \"tiles/heater.png\"]\nrotates = true\n\n"
            "[aliases]\noldThing = \"nothingAtAll\"\ncable = \"pipe\"\n");
        content::load(folder);
        check(said("[item.inward]", "faces another tile of the machine"), "a port facing into the machine");
        check(said("[item.outside]", "isn't a tile of its 2 x 1 footprint"), "a port on a tile outside the footprint");
        check(said("[item.unpowered]", "uses power through a power port"), "a big machine using power with no power port");
        check(said("[item.twoPower]", "one power port at most"), "two power ports");
        check(said("[item.oddPump]", "a pump needs one liquid port with flow = \"in\""), "a pump without an in and an out port");
        check(said("[item.cablePort]", "connect by their shape, not ports"), "a cable with ports");
        check(said("[item.badSize]", "footprint: must be [w, h]"), "a footprint of 0 tiles");
        check(said("[item.badArt]", "art: give one picture, a list of 4"), "art: a list of 2");
        check(said("[aliases]", "\"nothingAtAll\" isn't an item") && said("[aliases]", "cable: is an item of its own"), "aliases to nothing, or of a real item");
        check(!findTileType("inward") && !findTileType("unpowered") && !findTileType("oddPump"), "the items with errors are left out");
    }

    fixedSizes::load(SB_WORK_DIR "/machines_sizes");
    check(content::lastReport().errors() == 0, "back to the game's own content");

    // ---- the picture: drawn from the front tile, mirrored when turned a quarter ----
    {
        // (the game's own has a picture for each turn: here it has only the one)
        tileTypeInfo* generator = const_cast<tileTypeInfo*>(findTileType("largeGenerator"));
        const tileTypeInfo own = *generator;
        generator->turnArt.clear();
        generator->diagonalArt.clear();
        textureManager arts;
        const fs::path before = fs::current_path();
        fs::current_path(game);
        content::loadArt(arts);
        fs::current_path(before);
        station st(&arts); st.appendNewIsoLevel(6, 6, 64, "floor");
        isometricLevel* l = st.getIsoLevel(0);
        l->addObjectToTile(sf::Vector2f(2, 2), "largeGenerator");
        l->addObjectToTile(sf::Vector2f(2, 4), "largeGenerator", "r=1");
        tileObject* plain = find(st, 3, 2, "largeGenerator");
        tileObject* turned = find(st, 2, 5, "largeGenerator");
        const sf::Vector2u size = arts.getTexture("largeGenerator")->getSize();
        const sf::Vector2f frontRoot = l->tileWorldPosition(sf::Vector2f(3, 2));
        check(plain && plain->getScale().x == 1.f && plain->getPosition() == frontRoot + sf::Vector2f(32.f - 64.f, 64.f - float(size.y)),
            "unturned: its art's lower corner on its front tile's (art " + std::to_string(size.x) + " x " + std::to_string(size.y) + ")");
        check(turned && turned->getScale().x == -1.f && turned->getOrigin().x == float(size.x), "a quarter turn of a 2 x 1: the art mirrored");
        *generator = own;
        l->addObjectToTile(sf::Vector2f(5, 2), "pump", "r=2");
        check(find(st, 5, 2, "pump")->getTexture() == arts.getTexture("pump@2"), "the pump turned twice shows its own picture for that turn");
    }

    std::cout << (failures ? "FAILURES: " : "ALL PASSED, failures=") << failures << "\n";
    return failures;
}
