// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
#include <iostream>
#include <cstdio>
#include "gameManager.h"
#include "tileCatalogue.h"
#include "electricalNetwork.h"
#include "powerView.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}
static std::string col(sf::Color _c) { return "(" + std::to_string(_c.r) + "," + std::to_string(_c.g) + "," + std::to_string(_c.b) + ")"; }
static textureManager tm;

// the sprite of the n-th object with this key on a tile
static tileObject* spriteOn(station& _st, int _x, int _y, const std::string& _key, int _n = 0)
{
    isometricLevel* l = _st.getIsoLevel(0);
    for (tileObject* o : l->levelTiles[l->coords2TileIndex(_x, _y)].allObjects())
        if (o->tileTextureKey == _key && _n-- == 0) return o;
    return nullptr;
}

int main()
{
    using namespace powerView;
    // ---- colour scales ----
    check(voltageColour(1.0) == sf::Color(60, 220, 110) && voltageColour(1.2) == sf::Color(60, 220, 110), "100% and over: green " + col(voltageColour(1.0)));
    check(voltageColour(0.93) == sf::Color(245, 215, 50), "93%: yellow " + col(voltageColour(0.93)));
    check(voltageColour(0.85) == sf::Color(255, 140, 30), "85%: orange");
    check(voltageColour(0.70) == sf::Color(220, 40, 40) && voltageColour(0.2) == sf::Color(220, 40, 40), "70% and under: red");
    const sf::Color mid = voltageColour(0.95);
    check(mid.r > 90 && mid.r < 245, "95% blends between yellow and green " + col(mid));
    check(currentColour(0.0) == sf::Color(40, 90, 200) && currentColour(1.0) == sf::Color(255, 140, 30) && currentColour(3.0) == sf::Color(230, 40, 40),
        "cables: blue at 0%, orange at 100%, red well over");

    // ---- brightness ----
    check(loadBrightness(60, 60) == 1.0 && loadBrightness(30, 60) == 0.5 && loadBrightness(0, 60) == 0.0 && loadBrightness(75, 60) == 1.0, "brightness = power / rating, 0..1");
    check(loadColour(1.0) == sf::Color(255, 255, 255), "full power: white sprite");
    check(loadColour(0.0) == sf::Color(65, 65, 75), "no power: dark grey sprite");
    check(loadColour(0.5).r > 110 && loadColour(0.5).r < 135, "half power: about half-dark " + col(loadColour(0.5)));
    check(loadColour(0.03).r > 65, "barely powered is still brighter than off");
    check(std::abs(electrical::ratedLoadWatts(findTileType("light")->electrical) - 60) < 1e-9 && std::abs(electrical::ratedLoadWatts(findTileType("heater")->electrical) - 2000) < 1e-9,
        "rated watts: light 60, heater 2000");
    check(std::abs(electrical::ratedLoadWatts(electrical::load(20, 15 / (2 * 3.141592653589793 * 50))) - 1692.8) < 0.05, "rated watts of a 20+j15 ohm motor: 1692.8 W");
    check(electrical::ratedLoadWatts(findTileType("generator")->electrical) == 0.0, "a generator has no load rating");

    for (const char* key : { "empty", "floor", "wallUL", "wallUR", "wallLL", "wallLR", "light", "cable", "generator", "generator60", "heater" })
        tm.addTexture(key, "no_such_file.png");

    {   // ---- cable link ratings ----
        station st(&tm); st.appendNewIsoLevel(6, 2, 64, "floor");
        isometricLevel* l = st.getIsoLevel(0);
        for (int x = 1; x <= 3; x++) l->addObjectToTile(sf::Vector2f(float(x), 1), "cable");
        check(!l->addObjectToTile(sf::Vector2f(1, 1), "cable"), "a second cable on a tile is refused");

        electricalNetwork p(st); p.update();
        const int e12 = 0, e23 = 1;   // links in tile order: 1,1-2,1 then 2,1-3,1
        check(linkRating(p, e12) == 32.0, "a link between two cable tiles: rated 32 A");
        check(linkRating(p, e23) == 32.0, "and the next one too");
    }
    {   // ---- loads dim with their supply ----
        station st(&tm); st.appendNewIsoLevel(8, 6, 64, "floor");
        isometricLevel* l = st.getIsoLevel(0);
        l->addObjectToTile(sf::Vector2f(1, 1), "cable");
        l->addObjectToTile(sf::Vector2f(1, 1), "generator");
        l->addObjectToTile(sf::Vector2f(1, 1), "light");
        l->addObjectToTile(sf::Vector2f(4, 4), "cable");    // a light with no generator
        l->addObjectToTile(sf::Vector2f(4, 4), "light");
        l->addObjectToTile(sf::Vector2f(6, 2), "light");    // a light with no cable at all
        electricalNetwork p(st);
        p.tick(0.1);
        st.highlightAllTiles(sf::Color::White);
        applyDeviceShading(p, st, 0);
        const sf::Color lit = spriteOn(st, 1, 1, "light")->getColor();
        check(lit.r >= 250, "powered light: bright " + col(lit));
        check(spriteOn(st, 4, 4, "light")->getColor() == sf::Color(65, 65, 75), "light on a network with no generator: dark");
        check(spriteOn(st, 6, 2, "light")->getColor() == sf::Color(65, 65, 75), "light with no cable: dark");
        check(spriteOn(st, 1, 1, "generator")->getColor() == sf::Color::White && spriteOn(st, 1, 1, "cable")->getColor() == sf::Color::White,
            "generator and cable sprites are left alone");

        // a wall on the light's tile changes the station but not the network: the light must still be found
        l->addObjectToTile(sf::Vector2f(1, 1), "wallUL");
        p.update();
        st.highlightAllTiles(sf::Color::White);
        spriteOn(st, 1, 1, "light")->setColor(sf::Color::Red);   // something to overwrite
        applyDeviceShading(p, st, 0);
        check(spriteOn(st, 1, 1, "light")->getColor().r >= 250 && spriteOn(st, 1, 1, "light")->getColor().g >= 250, "after a wall is added on its tile, the light is still found and coloured");

        // overload the generator with heaters: everything dims as it sags
        for (int i = 0; i < 3; i++) l->addObjectToTile(sf::Vector2f(1, 1), "heater");
        for (int i = 0; i < 20; i++) p.tick(0.1);   // 2 s: sagged, not yet tripped
        st.highlightAllTiles(sf::Color::White);
        applyDeviceShading(p, st, 0);
        const sf::Color dimLight = spriteOn(st, 1, 1, "light")->getColor();
        const sf::Color dimHeater = spriteOn(st, 1, 1, "heater", 2)->getColor();
        check(dimLight.r < lit.r - 30 && dimLight.r > 150, "sagging generator: the light visibly dims " + col(lit) + " -> " + col(dimLight));
        check(dimHeater == dimLight, "the heaters dim the same way (same supply, same fraction of their rating)");
        for (int i = 0; i < 10; i++) p.tick(0.1);   // 3 s: tripped
        st.highlightAllTiles(sf::Color::White);
        applyDeviceShading(p, st, 0);
        check(spriteOn(st, 1, 1, "light")->getColor() == sf::Color(65, 65, 75), "generator tripped: the light goes dark");
        check(spriteOn(st, 1, 1, "generator")->getColor() == generatorOffColour, "...and the tripped generator is drawn dark");
        p.resetGenerators(0, sf::Vector2i(1, 1));
        st.highlightAllTiles(sf::Color::White);
        applyDeviceShading(p, st, 0);
        check(spriteOn(st, 1, 1, "light")->getColor().r > 240, "reset: lit again straight away");
        check(spriteOn(st, 1, 1, "generator")->getColor() == sf::Color::White, "a running generator keeps its normal look");

        // switched off from its settings: dark generator, dark light
        l->changeObjectSetting(spriteOn(st, 1, 1, "generator"), "on", 0);
        p.update();
        st.highlightAllTiles(sf::Color::White);
        applyDeviceShading(p, st, 0);
        check(spriteOn(st, 1, 1, "generator")->getColor() == generatorOffColour && spriteOn(st, 1, 1, "light")->getColor() == sf::Color(65, 65, 75),
            "generator switched off: it and its light are drawn dark");
    }

    std::cout << (failures ? "FAILURES: " : "ALL PASSED, failures=") << failures << "\n";
    return failures;
}
