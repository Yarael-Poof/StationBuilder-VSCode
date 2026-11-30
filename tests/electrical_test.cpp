// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
#include <iostream>
#include <chrono>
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
static bool close(complexd _a, complexd _b, double _rel = 1e-9) { return std::abs(_a - _b) <= _rel * std::max(1.0, std::abs(_b)); }
static bool close(double _a, double _b, double _rel = 1e-9) { return std::abs(_a - _b) <= _rel * std::max(1.0, std::abs(_b)); }
static std::string fmt(complexd _z)
{
    char t[96]; snprintf(t, sizeof(t), "%.6g%+.6gj (|%.6g| %.3f deg)", _z.real(), _z.imag(), std::abs(_z), std::arg(_z) * 57.29577951308232);
    return t;
}
static std::string fmt(double _x) { char t[48]; snprintf(t, sizeof(t), "%.6g", _x); return t; }

const double w50 = 2 * 3.141592653589793 * 50;
// the catalogue's numbers
const double E = 230, Rs = 0.1, Ls = 0.6e-3, Rc = 0.01, Lc = 0.5e-6;
const double Rlight = 230.0 * 230.0 / 60.0, Rheater = 26.45;
const complexd Zs(Rs, w50 * Ls), Zc(Rc, w50 * Lc);

static acCircuit::source gen(int _node, double _hz = 50) { acCircuit::source s; s.node = _node; s.emf = E; s.frequency = _hz; s.ratedPower = 5000; s.resistance = Rs; s.inductance = Ls; return s; }
static acCircuit::load resistor(int _node, double _r) { acCircuit::load l; l.node = _node; l.resistance = _r; return l; }
static acCircuit chain(int _nodes)   // a straight cable run of _nodes tiles
{
    acCircuit c;
    c.nodeConductors.assign(_nodes, { acCircuit::seriesRL{ Rc, Lc } });
    for (int n = 0; n + 1 < _nodes; n++) c.branches.push_back({ n, n + 1 });
    return c;
}
static bool balanced(const acSolution& _s) { return close(_s.generatedWatts, _s.consumedWatts + _s.lossWatts, 1e-9); }

static textureManager tm;

int main()
{
    // =========================== circuits by hand ===========================
    {   // 1. one node: generator + light, a voltage divider
        acCircuit c; c.nodeConductors.resize(1);
        c.sources.push_back(gen(0)); c.loads.push_back(resistor(0, Rlight));
        acSolver solver; solver.setCircuit(c);
        const acSolution& s = solver.solve();
        const complexd Zl(Rlight, 0), V = E * Zl / (Zs + Zl), I = V / Zl;
        check(s.state == islandState::live && s.frequency == 50, "divider: live at 50 Hz");
        check(close(s.nodeVoltage[0], V), "divider: V = E Zl/(Zs+Zl) = " + fmt(V) + ", got " + fmt(s.nodeVoltage[0]));
        check(close(s.loadCurrent[0], I) && close(s.sourceCurrent[0], I), "divider: load and generator current " + fmt(I));
        check(close(s.loadPower[0], V * std::conj(I)), "divider: light takes " + fmt(s.loadPower[0].real()) + " W (just under 60, the generator's impedance drops a little)");
        check(s.loadPower[0].real() < 60.0 && s.loadPower[0].real() > 59.9, "divider: 59.9 .. 60 W");
        check(balanced(s), "divider: generated = consumed + losses");
    }
    {   // 2. two loads in parallel on one node
        acCircuit c; c.nodeConductors.resize(1);
        c.sources.push_back(gen(0)); c.loads.push_back(resistor(0, Rlight)); c.loads.push_back(resistor(0, Rheater));
        acSolver solver; solver.setCircuit(c);
        const acSolution& s = solver.solve();
        const complexd Zp = 1.0 / (1.0 / Rlight + 1.0 / Rheater), V = E * Zp / (Zs + Zp);
        check(close(s.nodeVoltage[0], V), "parallel light + heater: V = E Zp/(Zs+Zp) = " + fmt(V));
        check(close(s.loadCurrent[0] + s.loadCurrent[1], s.sourceCurrent[0]), "parallel: load currents add up to the generator current");
        check(close(s.loadPower[1].real() / s.loadPower[0].real(), Rlight / Rheater), "parallel: power splits by 1/R (heater/light = " + fmt(Rlight / Rheater) + ")");
        check(balanced(s), "parallel: balanced");
    }
    {   // 3. a long cable: generator at one end, heater at the other, 10 tiles
        acCircuit c = chain(10);
        c.sources.push_back(gen(0)); c.loads.push_back(resistor(9, Rheater));
        acSolver solver; solver.setCircuit(c);
        const acSolution& s = solver.solve();
        const complexd I = E / (Zs + 9.0 * Zc + complexd(Rheater, 0));
        bool every = true;
        for (int k = 0; k < 10; k++) every = every && close(s.nodeVoltage[k], E - I * (Zs + double(k) * Zc));
        check(every, "long cable: V at tile k = E - I (Zs + k Zc) on all 10 tiles");
        bool sameCurrent = true;
        for (const complexd& b : s.branchCurrent) sameCurrent = sameCurrent && close(b, I);
        check(sameCurrent, "long cable: the same current " + fmt(I) + " in every link");
        check(close(s.lossWatts, std::norm(I) * 9 * Rc), "long cable: loss = |I|^2 x 9 x 0.01 = " + fmt(s.lossWatts) + " W");
        check(std::abs(s.nodeVoltage[0]) > std::abs(s.nodeVoltage[9]), "long cable: voltage falls along the run (" + fmt(std::abs(s.nodeVoltage[0])) + " -> " + fmt(std::abs(s.nodeVoltage[9])) + " V)");
        check(balanced(s), "long cable: balanced");
    }
    {   // 4. inductive and capacitive loads: power factor
        acCircuit c; c.nodeConductors.resize(1);
        c.sources.push_back(gen(0));
        acCircuit::load motor; motor.node = 0; motor.resistance = 20; motor.inductance = 15 / w50;   // Z = 20 + j15, pf 0.8
        c.loads.push_back(motor);
        acSolver solver; solver.setCircuit(c);
        const acSolution& s = solver.solve();
        const complexd Zm(20, 15), V = E * Zm / (Zs + Zm), S = std::norm(V) / std::conj(Zm);
        check(close(s.loadPower[0], S), "motor 20+j15: S = |V|^2 / conj(Z) = " + fmt(S));
        const double pf = s.loadPower[0].real() / std::abs(s.loadPower[0]);
        check(close(pf, 0.8, 1e-12), "motor: power factor 0.8 (got " + fmt(pf) + ")");
        check(s.loadPower[0].imag() > 0, "motor: inductive, Q > 0 (" + fmt(s.loadPower[0].imag()) + " var)");
        check(std::abs(std::arg(s.loadCurrent[0]) - std::arg(s.nodeVoltage[0]) + std::atan2(15.0, 20.0)) < 1e-9, "motor: current lags voltage by atan(15/20) = 36.87 deg");

        acCircuit c2; c2.nodeConductors.resize(1);
        c2.sources.push_back(gen(0));
        acCircuit::load cap; cap.node = 0; cap.resistance = 50; cap.capacitance = 100e-6;   // Xc = -31.83 ohm
        c2.loads.push_back(cap);
        acSolver solver2; solver2.setCircuit(c2);
        const acSolution& s2 = solver2.solve();
        check(s2.loadPower[0].imag() < 0, "capacitive load: Q < 0 (" + fmt(s2.loadPower[0].imag()) + " var)");
        check(close(ac::loadImpedance(50, 0, 100e-6, w50), complexd(50, -1 / (w50 * 100e-6))), "loadImpedance: 50 - j/(wC)");
        check(balanced(s) && balanced(s2), "pf cases balanced (reactive power doesn't count as watts)");
    }
    {   // 5. two generators sharing a load, not symmetric: gen A at 0, heater at 2, gen B at 6
        acCircuit c = chain(7);
        c.sources.push_back(gen(0)); c.sources.push_back(gen(6)); c.loads.push_back(resistor(2, Rheater));
        acSolver solver; solver.setCircuit(c);
        const acSolution& s = solver.solve();
        const complexd Z1 = Zs + 2.0 * Zc, Z2 = Zs + 4.0 * Zc, Zl(Rheater, 0);
        const complexd V = E * (1.0 / Z1 + 1.0 / Z2) / (1.0 / Z1 + 1.0 / Z2 + 1.0 / Zl);
        const complexd I1 = (E - V) / Z1, I2 = (E - V) / Z2;
        check(close(s.nodeVoltage[2], V), "two generators: V at the heater " + fmt(V));
        check(close(s.sourceCurrent[0], I1) && close(s.sourceCurrent[1], I2), "two generators: currents " + fmt(std::abs(I1)) + " A and " + fmt(std::abs(I2)) + " A");
        check(std::abs(I1) > std::abs(I2), "two generators: the nearer one supplies more");
        check(balanced(s), "two generators: balanced");

        acCircuit sym = chain(5);
        sym.sources.push_back(gen(0)); sym.sources.push_back(gen(4)); sym.loads.push_back(resistor(2, Rheater));
        acSolver symSolver; symSolver.setCircuit(sym);
        const acSolution& ss = symSolver.solve();
        check(close(ss.sourceCurrent[0], ss.sourceCurrent[1]), "two generators, heater in the middle: equal shares");
    }
    {   // 6. frequency: mismatch faults, disconnecting one clears it; no generator = dead
        acCircuit c = chain(3);
        c.sources.push_back(gen(0, 50)); c.sources.push_back(gen(2, 60)); c.loads.push_back(resistor(1, Rlight));
        acSolver solver; solver.setCircuit(c);
        const acSolution& s = solver.solve();
        check(s.state == islandState::frequencyMismatch, std::string("50 Hz + 60 Hz on one network: ") + islandStateName(s.state));
        check(std::abs(s.nodeVoltage[1]) == 0 && s.loadPower[0] == complexd(0, 0) && s.generatedWatts == 0, "mismatch: everything at 0");
        solver.circuit().sources[1].connected = false;
        const acSolution& s2 = solver.solve();
        check(s2.state == islandState::live && s2.frequency == 50, "60 Hz one switched off: live at 50 Hz");

        acCircuit d = chain(3); d.loads.push_back(resistor(1, Rlight));
        acSolver dead; dead.setCircuit(d);
        check(dead.solve().state == islandState::dead && dead.solution().nodeVoltage.size() == 3, "no generator: dead, results sized and zero");
    }
    {   // 7. the factorisation is kept: EMF changes are cheap, connection changes refactorise
        acCircuit c = chain(4);
        c.sources.push_back(gen(0)); c.sources.push_back(gen(3)); c.loads.push_back(resistor(1, Rheater));
        acSolver solver; solver.setCircuit(c);
        const complexd v1 = solver.solve().nodeVoltage[1];
        const double p1 = solver.solution().loadPower[0].real();
        solver.solve(); solver.solve();
        check(solver.factorisations() == 1, "three solves, one factorisation");
        solver.circuit().sources[0].emfScale = 0.5; solver.circuit().sources[1].emfScale = 0.5;
        const acSolution& half = solver.solve();
        check(solver.factorisations() == 1, "EMF scaled: still one factorisation");
        check(close(half.nodeVoltage[1], 0.5 * v1) && close(half.loadPower[0].real(), 0.25 * p1), "both EMFs halved: V halves, power quarters");
        solver.circuit().sources[1].connected = false;
        solver.solve();
        check(solver.factorisations() == 2, "a generator disconnected: refactorised");
        check(balanced(solver.solution()), "after disconnect: balanced");
    }
    {   // 8. dead short: no crash, finite and huge
        acCircuit c; c.nodeConductors.resize(1);
        c.sources.push_back(gen(0)); c.loads.push_back(resistor(0, 0.0));
        acSolver solver; solver.setCircuit(c);
        const acSolution& s = solver.solve();
        check(s.state == islandState::live && std::isfinite(std::abs(s.sourceCurrent[0])) && std::abs(s.sourceCurrent[0]) > 1000,
            "short circuit: live, finite, " + fmt(std::abs(s.sourceCurrent[0])) + " A (limited by the generator's own impedance)");
    }

    // =========================== through the station ===========================
    for (const char* key : { "empty", "floor", "wallUL", "wallUR", "wallLL", "wallLR", "light", "cable", "generator", "heater" })
        tm.addTexture(key, "no_such_file.png");
    {   // 9. generator + cable + light on one tile
        station st(&tm); st.appendNewIsoLevel(6, 6, 64, "floor");
        isometricLevel* l = st.getIsoLevel(0);
        l->addObjectToTile(sf::Vector2f(2, 2), "cable");
        l->addObjectToTile(sf::Vector2f(2, 2), "generator");
        l->addObjectToTile(sf::Vector2f(2, 2), "light");
        electricalNetwork power(st);
        power.update();
        const int node = power.network().nodeAt(0, sf::Vector2i(2, 2));
        const complexd Zl(Rlight, 0), V = E * Zl / (Zs + Zl);
        check(close(power.nodeVoltage(node), V), "station: one tile, V matches the divider " + fmt(V));
        check(power.devices().size() == 2 && power.devicesOnNode(node).size() == 2, "station: 2 devices on that tile (generator, light)");
        double lightW = 0; for (const electricalDevice& d : power.devices()) if (!d.isSource) lightW = d.power.real();
        check(close(lightW, std::norm(V) / Rlight), "station: light power " + fmt(lightW) + " W");
    }
    {   // 10. a cable run on the map, generator at (1,1), heater at (10,1)
        station st(&tm); st.appendNewIsoLevel(12, 4, 64, "floor");
        isometricLevel* l = st.getIsoLevel(0);
        for (int x = 1; x <= 10; x++) l->addObjectToTile(sf::Vector2f(float(x), 1), "cable");
        l->addObjectToTile(sf::Vector2f(1, 1), "generator");
        l->addObjectToTile(sf::Vector2f(10, 1), "heater");
        l->addObjectToTile(sf::Vector2f(3, 3), "cable");          // a separate dead stub with a light
        l->addObjectToTile(sf::Vector2f(3, 3), "light");
        electricalNetwork power(st);
        simulationManager sim; sim.addSystem(&power);
        sim.step();   // solved by a tick
        const complexd I = E / (Zs + 9.0 * Zc + complexd(Rheater, 0));
        bool every = true;
        for (int x = 1; x <= 10; x++) every = every && close(power.nodeVoltage(power.network().nodeAt(0, sf::Vector2i(x, 1))), E - I * (Zs + double(x - 1) * Zc));
        check(every, "station run: every tile's voltage matches the chain formula");
        bool currents = true;
        for (int e = 0; e < int(power.network().edges().size()); e++)
        {
            const networkEdge& edge = power.network().edges()[e];
            if (power.network().nodes()[edge.a].tile.y == 1) currents = currents && close(power.edgeCurrent(e), I);
        }
        check(currents, "station run: link currents all " + fmt(std::abs(I)) + " A, flowing away from the generator");
        const int stub = power.network().nodes()[power.network().nodeAt(0, sf::Vector2i(3, 3))].island;
        check(power.islandSolution(stub).state == islandState::dead && power.nodeVoltage(power.network().nodeAt(0, sf::Vector2i(3, 3))) == complexd(0, 0),
            "station: the light on its own stub is dead, 0 V");
        // remove the middle cable: the heater is cut off
        l->removeTopObjectFromTile(sf::Vector2f(5, 1));
        sim.step();
        const int heaterNode = power.network().nodeAt(0, sf::Vector2i(10, 1));
        check(power.nodeVoltage(heaterNode) == complexd(0, 0), "cable cut at (5,1): the heater end goes dead next tick");
        check(std::abs(power.nodeVoltage(power.network().nodeAt(0, sf::Vector2i(4, 1))) - E) < 1e-9, "the generator end now has no load: full 230 V");
    }
    {   // 11. two catalogue generators either side of a heater
        station st(&tm); st.appendNewIsoLevel(8, 2, 64, "floor");
        isometricLevel* l = st.getIsoLevel(0);
        for (int x = 1; x <= 5; x++) l->addObjectToTile(sf::Vector2f(float(x), 1), "cable");
        l->addObjectToTile(sf::Vector2f(1, 1), "generator");
        l->addObjectToTile(sf::Vector2f(5, 1), "generator");
        l->addObjectToTile(sf::Vector2f(3, 1), "heater");
        electricalNetwork power(st); power.update();
        std::vector<double> share;
        for (const electricalDevice& d : power.devices()) if (d.isSource) share.push_back(d.power.real());
        check(share.size() == 2 && close(share[0], share[1]), "station: two generators share the heater equally (" + fmt(share.size() == 2 ? share[0] : 0) + " W each)");
    }
    {   // 12. big: 40x40 all cable, generator in a corner, 40 lights and a heater spread around (~4.4 kW, inside
        //     the generator's 5 kVA, so protection leaves it alone and the sag is all cable drop)
        station st(&tm); st.appendNewIsoLevel(40, 40, 64, "floor");
        isometricLevel* l = st.getIsoLevel(0);
        for (int y = 1; y <= 40; y++) for (int x = 1; x <= 40; x++) l->addObjectToTile(sf::Vector2f(float(x), float(y)), "cable");
        l->addObjectToTile(sf::Vector2f(1, 1), "generator");
        for (int i = 0; i < 40; i++) l->addObjectToTile(sf::Vector2f(float(1 + (i * 7) % 40), float(1 + (i * 13) % 40)), "light");
        l->addObjectToTile(sf::Vector2f(37, 14), "heater");
        electricalNetwork power(st);
        auto t0 = std::chrono::steady_clock::now();
        power.update();
        auto t1 = std::chrono::steady_clock::now();
        for (int i = 0; i < 10; i++) power.tick(0.1);
        auto t2 = std::chrono::steady_clock::now();
        const acSolution& s = power.islandSolution(0);
        const double buildMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
        const double tickMs = std::chrono::duration<double, std::milli>(t2 - t1).count() / 10;
        std::cout << "  40x40: rebuild + factorise + solve " << buildMs << " ms, each later tick " << tickMs << " ms (debug build)\n";
        check(s.state == islandState::live && balanced(s), "40x40 grid: live and balanced (gen " + fmt(s.generatedWatts) + " W, loads " + fmt(s.consumedWatts) + " W, cables " + fmt(s.lossWatts) + " W)");
        double minV = 1e9; for (const complexd& v : s.nodeVoltage) minV = std::min(minV, std::abs(v));
        check(minV > 200 && minV < 230, "40x40 grid: lowest voltage " + fmt(minV) + " V (sags with distance and load)");
    }

    std::cout << (failures ? "FAILURES: " : "ALL PASSED, failures=") << failures << "\n";
    return failures;
}
