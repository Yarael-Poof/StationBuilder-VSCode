// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
#include <iostream>
#include <cstdio>
#include "gameManager.h"
#include "tileCatalogue.h"
#include "electricalNetwork.h"
#include "thermalNetwork.h"
#include "fluidNetwork.h"
#include "fixed_sizes.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}
static std::string f(double _x, int _d = 3) { char t[48]; snprintf(t, sizeof(t), "%.*f", _d, _x); return t; }
static textureManager tm;
const double dt = 0.1, c = fluidTuning::heatPerLitre;

static void put(station& _st, int _x, int _y, const char* _key) { _st.getIsoLevel(0)->addObjectToTile(sf::Vector2f(float(_x), float(_y)), _key); }
static tileObject* objectOn(station& _st, int _x, int _y, const std::string& _key)
{
    isometricLevel* l = _st.getIsoLevel(0);
    for (tileObject* o : l->levelTiles[l->coords2TileIndex(_x, _y)].allObjects()) if (o->tileTextureKey == _key) return o;
    return nullptr;
}
// the edge between two tiles' fluid nodes, and the flow from the first to the second along it
static double flowBetween(const fluidNetwork& _f, sf::Vector2i _a, sf::Vector2i _b)
{
    const int a = _f.network().nodeAt(0, _a), b = _f.network().nodeAt(0, _b);
    for (int e = 0; e < int(_f.network().edges().size()); e++)
    {
        const networkEdge& edge = _f.network().edges()[e];
        if (edge.a == a && edge.b == b) return _f.flow(e);
        if (edge.a == b && edge.b == a) return -_f.flow(e);
    }
    return std::nan("");
}
// a ring of 10 tiles round a 4x3 block: (1..4,1), (4,2), (4..1,3), (1,2). a pump on (2,1) pushing to (3,1), a tank on (1,2)
static const sf::Vector2i ring[10] = { {1,1},{2,1},{3,1},{4,1},{4,2},{4,3},{3,3},{2,3},{1,3},{1,2} };
static void buildRing(station& _st, const char* _tankTile = "tank")
{
    _st.appendNewIsoLevel(6, 5, 64, "floor");
    for (const sf::Vector2i& t : ring)
    {
        if (t == sf::Vector2i(2, 1)) put(_st, 2, 1, "pumpLR");
        else if (t == sf::Vector2i(1, 2)) put(_st, 1, 2, _tankTile);
        else put(_st, t.x, t.y, "pipe");
    }
}

int main()
{
    if (!fixedSizes::load(SB_WORK_DIR "/fluid_sizes")) return 1;   // (its sums are for containers, tanks and tubes of these sizes)
    for (const char* key : { "empty", "floor", "wallUL", "wallUR", "wallLL", "wallLR", "light", "cable", "riser", "generator", "generator60", "heater",
                             "pipe", "pumpUL", "pumpUR", "pumpLL", "pumpLR", "tank", "exchanger" })
        tm.addTexture(key, "no_such_file.png");

    // ---- the catalogue ----
    const tileTypeInfo* pump = findTileType("pump");
    check(findTileType("pipe")->fluid.carriesLiquid && findTileType("pipe")->fluid.volume == 10 && pump && pump->fluid.pump && pump->ports.size() == 2 &&
          pump->fluid.pumpHead == 150 && pump->fluid.pumpFlow == 2 && pump->electrical.load && findSetting(*pump, "s"),
        "pipe holds 10 L; the pump: in and out ports, 150 kPa / 2 L/s, needs power, has a Speed setting");
    check(findTileType("tank")->fluid.tank && findTileType("tank")->fluid.capacity == 1000 && findTileType("exchanger")->fluid.exchange == 300,
        "tank holds 1000 L; heat exchanger 300 W/K");
    check(fluid::summary(findTileType("tank")->fluid) == "Tank: holds 1000 L (placed full)", "tank summary: " + fluid::summary(findTileType("tank")->fluid));

    {   // filling: no tank = no liquid; not enough in the tanks = nothing flows
        station st(&tm); st.appendNewIsoLevel(14, 14, 64, "floor");
        for (int y = 1; y <= 12; y++) for (int x = 1; x <= 12; x++) put(st, x, y, "pipe");   // 144 pipe tiles: 1440 L
        fluidNetwork fl(st, nullptr); fl.tick(dt);
        check(fl.islandState(0) == fluidState::noLiquid, "pipes with no tank: no liquid");
        put(st, 13, 1, "pipe"); put(st, 13, 1, "tank");
        fl.tick(dt);
        check(fl.islandState(0) == fluidState::notEnough && std::abs(fl.islandNeeds(0) - 1450) < 1e-9 && fl.islandLiquid(0) == 1000,
            "one tank (1000 L) for 1450 L of pipe: not enough liquid");
        put(st, 13, 2, "pipe"); put(st, 13, 2, "tank");
        fl.tick(dt);
        check(fl.islandState(0) == fluidState::filled && std::abs(fl.totalLiquid() - 2000) < 1e-3, "a second tank: full");
    }
    {   // a pumped loop: flow = head / total resistance round the ring
        station st(&tm); buildRing(st);
        fluidNetwork fl(st, nullptr);
        for (int i = 0; i < 3; i++) fl.tick(dt);
        // links: pipe-pipe 0.5 (1/0.5 + 1/0.5) = 2, pipe-tank 0.5 (1/0.5 + 1/5) = 1.1 (two of them), the pump's own 150/2 = 75
        const double expected = 150.0 / (8 * 2.0 + 2 * 1.1 + 75.0);
        bool everyLink = true;
        for (int i = 0; i < 10; i++)
            everyLink = everyLink && std::abs(flowBetween(fl, ring[i], ring[(i + 1) % 10]) - expected) < 1e-5 * expected;
        check(fl.islandState(0) == fluidState::filled && everyLink, "ring with one pump: " + f(expected) + " L/s on every link, the same way round");
        check(std::abs(fl.pumps()[0].flow - expected) < 1e-5 * expected && fl.pumps()[0].edge >= 0, "the pump reports that flow");
        check(std::abs(fl.tanks()[0].outflow) < 1e-4 && std::abs(fl.tanks()[0].contents - 1000) < 1e-3, "the tank just sits in the loop: nothing in or out");
        st.getIsoLevel(0)->changeObjectSetting(objectOn(st, 2, 1, "pump"), "s", 50);
        fl.tick(dt);
        check(std::abs(flowBetween(fl, ring[1], ring[2]) - expected / 2) < 1e-6, "speed 50%: half the flow");
        st.getIsoLevel(0)->changeObjectSetting(objectOn(st, 2, 1, "pump"), "on", 0);
        fl.tick(dt);
        check(std::abs(flowBetween(fl, ring[1], ring[2])) < 1e-6, "pump switched off: still");
    }
    {   // a pump facing a tile with no pipe does nothing
        station st(&tm); st.appendNewIsoLevel(6, 5, 64, "floor");
        put(st, 1, 1, "tank"); put(st, 2, 1, "pipe"); put(st, 2, 1, "pumpLL");   // pushes to (2,2): nothing there
        put(st, 3, 1, "pipe");
        fluidNetwork fl(st, nullptr); fl.tick(dt);
        check(fl.pumps()[0].edge == -1 && std::abs(fl.flow(0)) < 1e-6, "pump pointing at a tile with no pipe: no link, no flow");
    }
    {   // pumps need electricity
        station st(&tm); buildRing(st);
        electricalNetwork power(st);
        fluidNetwork fl(st, &power);
        power.tick(dt); fl.tick(dt);
        check(fl.pumps()[0].powerFraction == 0.0 && std::abs(fl.pumps()[0].flow) < 1e-6, "no cable on the pump's tile: no power, no flow");
        put(st, 2, 1, "cable"); put(st, 2, 2, "cable"); put(st, 2, 2, "generator");   // a generator next door
        power.tick(dt); fl.tick(dt);
        check(fl.pumps()[0].powerFraction > 0.99 && fl.pumps()[0].flow > 1.5, "cabled to a generator: " + f(100 * fl.pumps()[0].powerFraction, 2) + "% power, " + f(fl.pumps()[0].flow) + " L/s");
    }
    {   // tanks: liquid runs from a fuller tank to an emptier one; a pump moves it; nothing is lost; an empty tank stops giving
        station st(&tm); st.appendNewIsoLevel(8, 3, 64, "floor");
        put(st, 1, 1, "tank"); put(st, 2, 1, "pipe"); put(st, 3, 1, "pipe"); put(st, 4, 1, "tank");
        fluidNetwork fl(st, nullptr); fl.tick(dt);
        fl.setTankContents(1, 200);
        const double total = fl.totalLiquid();
        for (int i = 0; i < 6000; i++) fl.tick(dt);
        check(std::abs(fl.totalLiquid() - total) < 1e-3, "10 minutes later: still " + f(total, 0) + " L in the two tanks, none lost");
        check(std::abs(fl.tanks()[0].contents - fl.tanks()[1].contents) < 1.0, "no pump: they level out (" + f(fl.tanks()[0].contents, 1) + " and " + f(fl.tanks()[1].contents, 1) + " L)");

        station st2(&tm); st2.appendNewIsoLevel(8, 3, 64, "floor");
        put(st2, 1, 1, "tank"); put(st2, 2, 1, "pumpLR"); put(st2, 3, 1, "pipe"); put(st2, 4, 1, "tank");
        fluidNetwork fl2(st2, nullptr); fl2.tick(dt);
        fl2.setTankContents(0, 600);
        fl2.setTankContents(1, 100);
        const double total2 = fl2.totalLiquid();
        double worst = 0.0;
        for (int i = 0; i < 12000; i++) { fl2.tick(dt); worst = std::max(worst, std::abs(fl2.totalLiquid() - total2)); }
        check(worst < 1e-3, "a pump moving it from tank 1 to tank 2: the total never changes");
        const fluidTank& from = fl2.tanks()[0];
        const fluidTank& to = fl2.tanks()[1];
        check(to.contents > 680 && from.free < 1.0, "20 minutes on: tank 2 has " + f(to.contents, 0) + " L, tank 1 is down to its share of the pipes (" + f(from.contents, 1) + " L)");
        check(std::abs(fl2.pumps()[0].flow) < 0.05, "and the flow has stopped: an empty tank can't give (" + f(fl2.pumps()[0].flow, 4) + " L/s)");
    }
    {   // heat carried round a loop between two exchangers: steady state matches the formula
        station st(&tm); st.appendNewIsoLevel(6, 5, 64, "floor");
        for (const sf::Vector2i& t : ring)
        {
            if (t == sf::Vector2i(2, 1)) put(st, 2, 1, "pumpLR");
            else if (t == sf::Vector2i(4, 2)) put(st, 4, 2, "exchanger");      // the hot side
            else if (t == sf::Vector2i(1, 2)) put(st, 1, 2, "exchanger");      // the cold side
            else put(st, t.x, t.y, "pipe");
        }
        put(st, 5, 1, "pipe"); put(st, 5, 1, "tank");                          // the tank on a dead end off (4,1): no flow through it
        thermalNetwork heat(st, nullptr);
        heat.update();
        const double hot = 40.0, cold = 0.0;
        heat.setTemperature(heat.network().nodeAt(0, sf::Vector2i(4, 2)), hot);
        heat.setTemperature(heat.network().nodeAt(0, sf::Vector2i(1, 2)), cold);   // the air stays put: the thermal side isn't ticked
        fluidNetwork fl(st, nullptr);
        fl.setTemperatureSource(&heat);
        fl.tick(dt);
        const double q = std::abs(flowBetween(fl, { 2, 1 }, { 3, 1 }));
        // energy check on one tick: what the liquid stored = what the exchangers put in
        std::vector<double> before; for (int n = 0; n < int(fl.network().nodes().size()); n++) before.push_back(fl.liquidTemperature(n));
        fl.tick(dt);
        double stored = 0.0, fromAir = 0.0;
        for (int n = 0; n < int(before.size()); n++) stored += c * std::max(fl.liquidOnNode(n), 1.0) * (fl.liquidTemperature(n) - before[n]) / dt;
        for (const fluidExchanger& x : fl.exchangers()) fromAir -= x.heatToAir;
        check(std::abs(stored - fromAir) < 1e-6 * std::max(1.0, std::abs(fromAir)), "one tick: heat stored in the liquid = heat the exchangers took from the air (" + f(fromAir, 2) + " W)");
        for (int i = 0; i < 60000; i++) fl.tick(dt);   // 100 minutes to settle
        const double ua = 300.0, mc = q * c, a = mc / (mc + ua), b = ua / (mc + ua);
        const double afterHot = b * (hot + a * cold) / (1 - a * a);
        const double moved = ua * (hot - afterHot);
        double taken = 0.0, given = 0.0;
        for (const fluidExchanger& x : fl.exchangers()) { if (x.heatToAir < 0) taken -= x.heatToAir; else given += x.heatToAir; }
        check(std::abs(taken - moved) < 0.01 * moved, "settled: " + f(taken, 1) + " W taken from the 40 C air, the formula says " + f(moved, 1) + " W");
        check(std::abs(taken - given) < 0.01 * moved, "and " + f(given, 1) + " W given to the 0 C air: what goes in comes out");
        double tankT = fl.liquidTemperature(fl.network().nodeAt(0, sf::Vector2i(5, 1)));
        check(std::abs(tankT - 20.0) < 1e-6, "the tank on its dead end has no flow through it: still " + f(tankT, 2) + " C");
    }
    {   // not enough liquid: no flow, the exchangers do nothing
        station st(&tm); st.appendNewIsoLevel(6, 5, 64, "floor");
        for (const sf::Vector2i& t : ring) put(st, t.x, t.y, t == sf::Vector2i(2, 1) ? "pumpLR" : (t == sf::Vector2i(4, 2) ? "exchanger" : "pipe"));
        fluidNetwork fl(st, nullptr);
        fl.tick(dt);
        check(fl.islandState(0) == fluidState::noLiquid && fl.exchangers()[0].heatToAir == 0.0 && std::abs(fl.pumps()[0].flow) < 1e-9,
            "a ring with no tank: no liquid, no flow, the exchanger idle");
    }
    {   // the whole thing: a generator room cooled by a loop to a cold area, against the same room with the pump off
        double result[2];
        for (int run = 0; run < 2; run++)
        {
            station st(&tm); st.appendNewIsoLevel(12, 8, 64);
            auto room = [&](int x0, int y0, int x1, int y1) {
                for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) put(st, x, y, "floor");
                for (int y = y0; y <= y1; y++) { put(st, x0, y, "wallUL"); put(st, x1, y, "wallLR"); }
                for (int x = x0; x <= x1; x++) { put(st, x, y0, "wallUR"); put(st, x, y1, "wallLL"); }
            };
            room(2, 2, 3, 4);                                                   // the sealed generator room, 2 x 3
            for (int x = 4; x <= 10; x++) for (int y = 2; y <= 4; y++) put(st, x, y, "floor");   // a corridor out to an open, cold area
            // a pipe loop: out along y = 2, down at x = 9, back along y = 4, up at x = 2 (rows 2 and 4 aren't neighbours)
            for (int x = 2; x <= 9; x++) { put(st, x, 2, "pipe"); put(st, x, 4, "pipe"); }
            put(st, 2, 3, "pipe"); put(st, 9, 3, "pipe");
            put(st, 3, 2, "exchanger");                                          // the hot exchanger, in the generator room
            put(st, 9, 3, "exchanger");                                          // the cold one, at the far end, open to space
            put(st, 10, 2, "pipe"); put(st, 10, 2, "tank");                      // the tank on a dead end off (9,2)
            put(st, 5, 2, "pumpLR");                                             // pushing out along y = 2
            // the generator in the room; its load (two heaters, ~4 kW: ~1.3 kW of waste heat) out in the corridor, and the pump
            put(st, 3, 3, "cable"); put(st, 3, 3, "generator");
            for (int x = 4; x <= 6; x++) put(st, x, 3, "cable");
            put(st, 5, 2, "cable");
            // the heaters on a tile with only a wall: no air, so their thermostats can't sense and they run steadily
            put(st, 6, 4, "cable"); put(st, 6, 5, "wallUL"); put(st, 6, 5, "cable");
            put(st, 6, 5, "heater"); put(st, 6, 5, "heater");
            if (run == 1) st.getIsoLevel(0)->changeObjectSetting(objectOn(st, 5, 2, "pump"), "on", 0);
            electricalNetwork power(st);
            fluidNetwork fl(st, &power);
            thermalNetwork heat(st, &power);
            heat.addHeatSource(&fl);
            power.setTemperatureSource(&heat);
            fl.setTemperatureSource(&heat);
            simulationManager sim; sim.addSystem(&power); sim.addSystem(&fl); sim.addSystem(&heat);
            for (int i = 0; i < 18000; i++) sim.step();   // 30 minutes
            result[run] = heat.temperatureAt(0, sf::Vector2i(3, 3));
            if (run == 0)
            {
                double cooling = 0.0; for (const fluidExchanger& x : fl.exchangers()) if (x.heatToAir < 0) cooling -= x.heatToAir;
                std::cout << "  cooled: generator tile " << f(result[0], 1) << " C, the loop takes " << f(cooling, 0) << " W out of the room at "
                          << f(fl.pumps()[0].flow, 2) << " L/s\n";
                check(fl.islandState(0) == fluidState::filled && fl.pumps()[0].flow > 0.5 && cooling > 300, "the loop runs and carries heat out of the generator room");
            }
        }
        std::cout << "  same room, pump off: " << f(result[1], 1) << " C\n";
        check(result[0] < result[1] - 5.0, "cooling makes the generator room clearly cooler (" + f(result[0], 1) + " vs " + f(result[1], 1) + " C)");
    }

    std::cout << (failures ? "FAILURES: " : "ALL PASSED, failures=") << failures << "\n";
    return failures;
}
