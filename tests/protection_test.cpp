// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
#include <iostream>
#include <cstdio>
#include "gameManager.h"
#include "tileCatalogue.h"
#include "electricalNetwork.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}
static std::string f(double _x, int _digits = 3) { char t[48]; snprintf(t, sizeof(t), "%.*f", _digits, _x); return t; }

static textureManager tm;
const double dt = simulationManager::tickLength;

// the n-th generator device (in devices() order)
static int generatorDevice(const electricalNetwork& _p, int _n = 0)
{
    for (int d = 0; d < int(_p.devices().size()); d++)
        if (_p.devices()[d].isSource && _n-- == 0) return d;
    return -1;
}
static double heaterWatts(const electricalNetwork& _p)
{
    double w = 0;
    for (const electricalDevice& d : _p.devices()) if (!d.isSource && d.type->key == "heater") w += d.power.real();
    return w;
}
static void run(electricalNetwork& _p, double _seconds) { for (int i = 0; i < int(std::lround(_seconds / dt)); i++) _p.tick(dt); }

// a generator with a cable at (1,1) and _heaters heaters on the same tile
static void powerTile(station& _st, int _heaters)
{
    _st.appendNewIsoLevel(8, 4, 64, "floor");
    isometricLevel* l = _st.getIsoLevel(0);
    l->addObjectToTile(sf::Vector2f(1, 1), "cable");
    l->addObjectToTile(sf::Vector2f(1, 1), "generator");
    for (int i = 0; i < _heaters; i++) l->addObjectToTile(sf::Vector2f(1, 1), "heater");
}

int main()
{
    for (const char* key : { "empty", "floor", "wallUL", "wallUR", "wallLL", "wallLR", "light", "cable", "generator", "generator60", "heater" })
        tm.addTexture(key, "no_such_file.png");

    {   // 1. overload: sag to the rating, then trip at 3 s
        station st(&tm); powerTile(st, 3);   // ~6 kW of heaters on a 5 kVA generator
        electricalNetwork p(st);
        p.tick(dt);
        const int g = generatorDevice(p);
        const double demand = p.generatorStatus(g)->demand;
        check(demand > 1.1 && demand < 1.25, "3 heaters ask for " + f(100 * demand, 1) + "% of the generator's rating");
        const double fullHeat = heaterWatts(p);
        run(p, 1.9);   // 2.0 s in
        const generatorState* s = p.generatorStatus(g);
        const double loading = std::abs(p.devices()[g].power) / 5000.0;
        check(!s->tripped && loading > 0.98 && loading < 1.02, "after 2 s: sagged to its rating (" + f(100 * loading, 1) + "% of 5 kVA), EMF at " + f(100 * s->emfScale, 1) + "%");
        check(std::abs(s->emfScale - 1 / std::sqrt(demand)) < 0.02, "EMF settles at 1/sqrt(demand) = " + f(100 / std::sqrt(demand), 1) + "%");
        check(heaterWatts(p) < fullHeat * 0.9, "the heaters get less: " + f(heaterWatts(p), 0) + " W instead of " + f(fullHeat, 0) + " W");
        check(std::abs(s->overloadSeconds - 2.0) < 1e-6, "overload count 2.0 s");
        run(p, 0.9);   // 2.9 s
        check(!p.generatorStatus(g)->tripped, "still on at 2.9 s");
        p.tick(dt);    // 3.0 s
        check(p.generatorStatus(g)->tripped, "tripped at 3.0 s");
        check(p.islandSolution(0).state == islandState::dead && heaterWatts(p) == 0.0, "tripped: the network is dead, heaters 0 W");
        run(p, 5.0);
        check(p.generatorStatus(g)->tripped, "stays tripped");

        // 2. reset with the overload still there: back on, trips again 3 s later
        check(p.resetGenerators(0, sf::Vector2i(1, 1)) == 1, "reset: 1 generator back on line");
        check(!p.generatorStatus(g)->tripped && p.islandSolution(0).state == islandState::live && heaterWatts(p) > 5000, "after reset: live, full voltage straight away");
        check(p.resetGenerators(0, sf::Vector2i(1, 1)) == 0, "resetting a running generator does nothing");
        run(p, 2.9);
        check(!p.generatorStatus(g)->tripped, "2.9 s after the reset: still on");
        p.tick(dt);
        check(p.generatorStatus(g)->tripped, "3.0 s after the reset: tripped again (the overload never went away)");

        // 3. take a heater off, reset: it runs
        st.getIsoLevel(0)->removeTopObjectFromTile(sf::Vector2f(1, 1));   // removes a heater (the last fixture)
        p.tick(dt);
        const int g2 = generatorDevice(p);
        check(p.generatorStatus(g2)->tripped, "a heater removed: the network was rebuilt but the generator is still tripped");
        p.resetGenerators(0, sf::Vector2i(1, 1));
        run(p, 10.0);
        const generatorState* s2 = p.generatorStatus(g2);
        check(!s2->tripped && s2->emfScale == 1.0 && s2->overloadSeconds == 0.0, "2 heaters (" + f(100 * s2->demand, 1) + "%): full EMF, no overload, no trip in 10 s");
    }
    {   // 4. a short overload recovers
        station st(&tm); powerTile(st, 3);
        electricalNetwork p(st);
        run(p, 1.5);
        const int g = generatorDevice(p);
        check(p.generatorStatus(g)->emfScale < 0.95 && std::abs(p.generatorStatus(g)->overloadSeconds - 1.5) < 1e-6, "1.5 s of overload: sagging, count 1.5 s");
        st.getIsoLevel(0)->removeTopObjectFromTile(sf::Vector2f(1, 1));
        run(p, 2.0);
        const generatorState* s = p.generatorStatus(generatorDevice(p));
        check(s->emfScale > 0.999 && s->overloadSeconds == 0.0 && !s->tripped, "heater removed: back to full EMF " + f(100 * s->emfScale, 2) + "%, count drained to 0 within 2 s");
    }
    {   // 5. state survives rebuilds, and goes with the generator
        station st(&tm); powerTile(st, 3);
        electricalNetwork p(st);
        run(p, 3.0);
        check(p.generatorStatus(generatorDevice(p))->tripped, "tripped");
        isometricLevel* l = st.getIsoLevel(0);
        l->addObjectToTile(sf::Vector2f(5, 3), "cable");    // somewhere else: new node, rebuild
        l->addObjectToTile(sf::Vector2f(5, 3), "light");
        l->addObjectToTile(sf::Vector2f(1, 1), "light");    // on the generator's own tile
        p.tick(dt);
        check(p.devices().size() == 6 && p.generatorStatus(generatorDevice(p))->tripped, "after other edits (and a light on its tile): still tripped");
        for (int i = 0; i < 4; i++) l->removeTopObjectFromTile(sf::Vector2f(1, 1));   // light, 3 heaters
        l->removeTopObjectFromTile(sf::Vector2f(1, 1));                               // the generator
        p.tick(dt);
        check(generatorDevice(p) < 0, "generator bulldozed");
        l->addObjectToTile(sf::Vector2f(1, 1), "generator");
        p.tick(dt);
        check(!p.generatorStatus(generatorDevice(p))->tripped, "a new generator on the same tile starts fresh, not tripped");
    }
    {   // 6. just over the rating but inside the 5% margin: sags, never trips
        station st(&tm); powerTile(st, 2);
        electricalNetwork p(st);
        p.tick(dt);
        int lights = 0;
        while (p.generatorStatus(generatorDevice(p))->demand < 1.01 && lights < 40)
        {
            st.getIsoLevel(0)->addObjectToTile(sf::Vector2f(1, 1), "light");
            lights++;
            p.tick(dt);
        }
        const double demand = p.generatorStatus(generatorDevice(p))->demand;
        check(demand > 1.0 && demand < 1.05, "2 heaters + " + std::to_string(lights) + " lights ask for " + f(100 * demand, 1) + "%");
        run(p, 10.0);
        const generatorState* s = p.generatorStatus(generatorDevice(p));
        const double loading = std::abs(p.devices()[generatorDevice(p)].power) / 5000.0;
        check(!s->tripped && s->overloadSeconds == 0.0 && loading < 1.005 && loading > 0.99, "10 s later: held at its rating (" + f(100 * loading, 2) + "%), no overload count, no trip");
    }
    {   // 7. two generators share 3 heaters: no sag
        station st(&tm); st.appendNewIsoLevel(8, 4, 64, "floor");
        isometricLevel* l = st.getIsoLevel(0);
        for (int x = 1; x <= 3; x++) l->addObjectToTile(sf::Vector2f(float(x), 1), "cable");
        l->addObjectToTile(sf::Vector2f(1, 1), "generator");
        l->addObjectToTile(sf::Vector2f(3, 1), "generator");
        for (int i = 0; i < 3; i++) l->addObjectToTile(sf::Vector2f(2, 1), "heater");
        electricalNetwork p(st);
        run(p, 5.0);
        const generatorState* a = p.generatorStatus(generatorDevice(p, 0));
        const generatorState* b = p.generatorStatus(generatorDevice(p, 1));
        check(a->emfScale == 1.0 && b->emfScale == 1.0 && !a->tripped && !b->tripped, "two generators, 3 heaters: each at " + f(100 * a->demand, 1) + "%, no sag");
        // 8. one trips (bulldoze the other): the survivor takes it all and trips in turn
        l->removeTopObjectFromTile(sf::Vector2f(3, 1));   // the second generator
        run(p, 2.0);
        check(p.generatorStatus(generatorDevice(p))->emfScale < 0.95, "second generator removed: the first sags under all 3 heaters");
        run(p, 1.0);
        check(p.generatorStatus(generatorDevice(p))->tripped, "...and trips after 3 s");
    }
    {   // 9. frequency mismatch from the catalogue: 50 Hz and 60 Hz generators on one run
        station st(&tm); st.appendNewIsoLevel(8, 4, 64, "floor");
        isometricLevel* l = st.getIsoLevel(0);
        for (int x = 1; x <= 5; x++) l->addObjectToTile(sf::Vector2f(float(x), 1), "cable");
        l->addObjectToTile(sf::Vector2f(1, 1), "generator");
        l->addObjectToTile(sf::Vector2f(5, 1), "generator60");
        l->addObjectToTile(sf::Vector2f(2, 1), "heater");
        electricalNetwork p(st);
        run(p, 5.0);
        check(p.islandSolution(0).state == islandState::frequencyMismatch && heaterWatts(p) == 0, "50 Hz + 60 Hz: frequency mismatch, heater gets nothing");
        check(p.generatorStatus(generatorDevice(p, 0))->overloadSeconds == 0 && !p.generatorStatus(generatorDevice(p, 1))->tripped, "a faulted network doesn't overload or trip its generators");
        l->removeTopObjectFromTile(sf::Vector2f(4, 1));   // cut the cable between them
        p.tick(dt);
        int live = 0; for (int i = 0; i < int(p.network().islands().size()); i++) live += p.islandSolution(i).state == islandState::live;
        check(live == 2 && heaterWatts(p) > 1900, "cable cut between them: two live networks, heater on the 50 Hz side gets " + f(heaterWatts(p), 0) + " W");
        int n60 = p.network().nodeAt(0, sf::Vector2i(5, 1));
        check(p.islandSolution(p.network().nodes()[n60].island).frequency == 60, "the 60 Hz side runs at 60 Hz");
    }
    {   // 10. energy and heat
        station st(&tm); st.appendNewIsoLevel(8, 4, 64, "floor");
        isometricLevel* l = st.getIsoLevel(0);
        for (int x = 1; x <= 6; x++) l->addObjectToTile(sf::Vector2f(float(x), 1), "cable");
        l->addObjectToTile(sf::Vector2f(1, 1), "generator");
        l->addObjectToTile(sf::Vector2f(6, 1), "heater");
        electricalNetwork p(st);
        p.tick(dt);
        const acSolution& s = p.islandSolution(0);
        const double consumed = s.consumedWatts, lost = s.lossWatts, generated = s.generatedWatts;
        run(p, 9.9);   // 100 ticks = 10 s in all
        const energyTotals& e = p.energy();
        check(std::abs(e.consumedJoules - consumed * 10.0) < 1e-6 * consumed * 10.0, "10 s at " + f(consumed, 1) + " W: " + f(e.consumedJoules, 0) + " J used");
        check(std::abs(e.generatedJoules - (e.consumedJoules + e.lostJoules)) < 1e-6 * e.generatedJoules, "energy generated = used + lost in cables (" + f(e.lostJoules, 1) + " J)");
        check(std::abs(e.generatedJoules - generated * 10.0) < 1e-6 * generated * 10.0, "generated " + f(e.generatedJoules / 3.6e6, 6) + " kWh");
        double heat = 0; for (double h : p.nodeHeatWatts()) heat += h;
        const electricalDevice& gen = p.devices()[generatorDevice(p)];
        const double internal = std::norm(gen.current) * 0.1;
        const double waste = gen.power.real() * (1.0 / 0.75 - 1.0);   //75% efficient: a third of its output again as heat
        check(std::abs(heat - (consumed + lost + internal + waste)) < 1e-9 * heat,
            "heat on the tiles = heater + cables + generator's own losses + its waste heat = " + f(heat, 2) + " W");
        const int heaterNode = p.network().nodeAt(0, sf::Vector2i(6, 1));
        check(p.nodeHeatWatts()[heaterNode] > consumed && p.nodeHeatWatts()[heaterNode] < consumed + lost, "heater tile: the heater plus half its cable link");
        l->removeTopObjectFromTile(sf::Vector2f(3, 1));   // cut: heater side dead
        const double before = p.energy().consumedJoules;
        run(p, 5.0);
        check(p.energy().consumedJoules == before, "nothing used while the heater is cut off");
    }

    std::cout << (failures ? "FAILURES: " : "ALL PASSED, failures=") << failures << "\n";
    return failures;
}
