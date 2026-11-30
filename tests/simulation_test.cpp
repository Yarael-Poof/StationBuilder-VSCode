// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
#include <iostream>
#include <cmath>
#include "gameManager.h"
#include "simulation.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}

struct countingSystem : simulationSystem
{
    int ticks = 0;
    double totalTime = 0.0;
    bool badDt = false;
    void tick(double _dt) override
    {
        ticks++;
        totalTime += _dt;
        if (std::abs(_dt - 0.1) > 1e-12) badDt = true;
    }
};

// run _seconds of real time as frames of _frame seconds; returns ticks run
static int runFrames(simulationManager& _sim, double _seconds, double _frame)
{
    int ticks = 0;
    for (int i = 0; i < int(std::lround(_seconds / _frame)); i++)
        ticks += _sim.update(_frame);
    return ticks;
}

int main()
{
    // ---- the clock ----
    {
        simulationManager sim;
        countingSystem a, b;
        sim.addSystem(&a);
        sim.addSystem(&b);
        sim.addSystem(&a);   // adding twice must not step it twice
        const int t = runFrames(sim, 10.0, 1.0 / 60.0);
        check(t >= 99 && t <= 100, "1x at 60 fps: 10 s real -> ~100 ticks (got " + std::to_string(t) + ")");
        check(a.ticks == t && b.ticks == t, "each system ticked once per tick, a added twice still once");
        check(!a.badDt, "every tick passes dt = 0.1 s");
        check(std::abs(sim.getSimTime() - t * 0.1) < 1e-9, "sim time = ticks x 0.1 s");

        const int slow = runFrames(sim, 10.0, 1.0 / 7.0);
        check(slow >= 99 && slow <= 100, "1x at 7 fps: still ~100 ticks in 10 s (got " + std::to_string(slow) + ")");

        sim.setSpeed(4);
        const int fast = runFrames(sim, 10.0, 1.0 / 60.0);
        check(fast >= 399 && fast <= 400, "4x at 60 fps: ~400 ticks in 10 s (got " + std::to_string(fast) + ")");
        sim.setSpeed(3);
        check(sim.getSpeed() == 4, "speed 3 is ignored, stays 4x");
        sim.setSpeed(2);
        const int two = runFrames(sim, 10.0, 1.0 / 60.0);
        check(two >= 199 && two <= 200, "2x: ~200 ticks in 10 s (got " + std::to_string(two) + ")");

        sim.setPaused(true);
        check(runFrames(sim, 5.0, 1.0 / 60.0) == 0, "paused: no ticks");
        const auto before = sim.getTickCount();
        sim.step();
        check(sim.getTickCount() == before + 1, "step() runs one tick while paused");
        sim.togglePaused();
        check(!sim.isPaused(), "togglePaused unpauses");

        sim.setSpeed(1);
        int stall = sim.update(5.0);
        // 0.25 s plus whatever was left over (< 1 tick) from before
        check((stall == 2 || stall == 3) && !sim.isFallingBehind(), "a 5 s stalled frame at 1x counts as 0.25 s -> 2-3 ticks (got " + std::to_string(stall) + ")");
        sim.setSpeed(4);
        sim.update(0.0);
        stall = sim.update(0.25);
        check(stall == simulationManager::maxTicksPerFrame && sim.isFallingBehind(), "4x with a 0.25 s frame hits the 8 tick cap and reports falling behind");
        stall = sim.update(1.0 / 60.0);
        check(stall <= 1 && !sim.isFallingBehind(), "the backlog is dropped, next frame is normal");

        sim.removeSystem(&b);
        const int bBefore = b.ticks;
        runFrames(sim, 1.0, 1.0 / 60.0);
        check(b.ticks == bBefore && a.ticks > bBefore, "removed system is no longer ticked");
    }

    // ---- revision tracking ----
    {
        textureManager tm;
        for (const char* key : { "empty", "floor", "wallUL", "wallUR", "wallLL", "wallLR", "light", "cable" })
            tm.addTexture(key, "no_such_file.png");

        station st(&tm);
        st.appendNewIsoLevel(4, 4, 64);
        st.appendNewIsoLevel(4, 4, 64, "floor");
        std::uint64_t r = st.getRevision();

        check(st.getIsoLevel(0)->addObjectToTile(sf::Vector2f(2, 2), "floor"), "place a floor");
        check(st.getRevision() > r, "placing an object changes the station revision"); r = st.getRevision();

        check(!st.getIsoLevel(0)->addObjectToTile(sf::Vector2f(2, 2), "floor"), "second floor refused");
        check(st.getRevision() == r, "a refused placement leaves the revision alone");

        check(st.getIsoLevel(1)->addObjectToTile(sf::Vector2f(1, 1), "light"), "place a light on the upper level");
        check(st.getRevision() > r, "a change on another level changes the station revision too"); r = st.getRevision();

        check(st.getIsoLevel(0)->removeTopObjectFromTile(sf::Vector2f(2, 2)), "remove the floor");
        check(st.getRevision() > r, "removing an object changes the revision"); r = st.getRevision();
        check(!st.getIsoLevel(0)->removeTopObjectFromTile(sf::Vector2f(2, 2)), "nothing left to remove");
        check(st.getRevision() == r, "a removal that did nothing leaves the revision alone");

        gameManager gm;
        gm.saveStationToDisc(&st, "testRevStation");
        check(gm.loadStationFromDisc(&st, "testRevStation", &tm), "reload the station");
        check(st.getRevision() > r, "loading changes the revision"); r = st.getRevision();

        st.deleteIsoLevel(1);
        check(st.getRevision() > r, "deleting a level changes the revision"); r = st.getRevision();
        st.deleteAllLevels();
        check(st.getRevision() > r, "deleting every level changes the revision"); r = st.getRevision();
        st.appendNewIsoLevel(2, 2, 64);
        check(st.getRevision() > r, "adding a level changes the revision");
        check(st.getRevision() == st.getRevision(), "reading the revision doesn't change it");
    }

    std::cout << (failures ? "FAILURES: " : "ALL PASSED, failures=") << failures << "\n";
    return failures;
}
