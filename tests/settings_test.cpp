// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
#include <iostream>
#include <fstream>
#include <cmath>
#include "gameManager.h"
#include "tileCatalogue.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}
static textureManager tm;

static tileObject* find(const tile& _t, const std::string& _key, int _n = 0)
{
    for (tileObject* o : _t.allObjects()) if (o->tileTextureKey == _key && _n-- == 0) return o;
    return nullptr;
}
static std::string readFile(const std::string& _path)
{
    std::ifstream f(_path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

int main()
{
    for (const char* key : { "empty", "floor", "wallUL", "wallUR", "wallLL", "wallLR", "light", "cable", "generator", "generator60", "heater" })
        tm.addTexture(key, "no_such_file.png");

    // ---- the catalogue ----
    const tileTypeInfo* gen = findTileType("generator");
    check(gen->settings.size() == 2 && findTileType("generator60")->settings.size() == 2, "both generators have 2 settings");
    const itemSetting* on = findSetting(*gen, "on");
    const itemSetting* volts = findSetting(*gen, "v");
    check(on && on->type == itemSetting::kind::toggle && on->defaultValue == 1.0 && on->label == "Running", "'on': a toggle, default on, labelled Running");
    check(volts && volts->type == itemSetting::kind::number && volts->defaultValue == 230 && volts->minimum == 210 && volts->maximum == 250 && volts->unit == "V",
        "'v': a number, 230 V default, 210..250 V");
    {
        const tileTypeInfo* cable = findTileType("cable");
        bool allHidden = true;
        for (const itemSetting& s : cable->settings) allHidden = allHidden && s.hidden;
        check(findTileType("light")->settings.empty() && cable->settings.size() == 2 && allHidden && findSetting(*cable, "c") && findSetting(*cable, "u") &&
            findSetting(*gen, "hz") == nullptr, "lights have no settings, cables only their hidden shape and under-floor flag; no 'hz' setting");
    }

    // ---- one object ----
    {
        tileObject g(&tm, "generator");
        check(g.getSetting("on") == 1.0 && g.getSetting("v") == 230.0, "a new generator: running at 230 V");
        check(g.settingsText().empty(), "all defaults: nothing to save");
        check(g.setSetting("v", 240) && g.getSetting("v") == 240, "set 240 V");
        check(g.setSetting("on", 0) && g.getSetting("on") == 0, "switch off");
        check(g.settingsText() == "on=0;v=240", "saved as 'on=0;v=240' (got '" + g.settingsText() + "')");
        g.setSetting("v", 300);
        check(g.getSetting("v") == 250, "300 V is clamped to 250");
        g.setSetting("v", 100);
        check(g.getSetting("v") == 210, "100 V is clamped to 210");
        g.setSetting("on", 7);
        check(g.getSetting("on") == 1.0, "a toggle set to 7 becomes 1");
        g.setSetting("v", 232.5);
        check(g.settingsText() == "v=232.5", "232.5 V, back on: saved as 'v=232.5' (got '" + g.settingsText() + "')");
        check(!g.setSetting("hz", 60) && !g.setSetting("v", std::nan("")), "unknown setting or NaN refused");
        check(g.getSetting("hz") == 0.0, "unknown setting reads as 0");

        tileObject h(&tm, "generator");
        check(h.applySettingsText("on=0;v=240") && h.getSetting("on") == 0 && h.getSetting("v") == 240, "applySettingsText reads it back");
        tileObject k(&tm, "generator");
        check(!k.applySettingsText("v=abc;on=0;hz=60;v=245x;=3;v") && k.getSetting("on") == 0 && k.getSetting("v") == 230,
            "bad entries are skipped (and reported), good ones still applied");
        tileObject l(&tm, "light");
        check(!l.applySettingsText("on=0") && l.settingsText().empty(), "settings on an item with none: ignored");
    }

    // ---- the tile text ----
    {
        tile t(sf::Vector2f(0, 0), &tm, "empty,floor,cable,generator{on=0;v=240},generator60{v=220},light");
        tileObject* g50 = find(t, "generator");
        tileObject* g60 = find(t, "generator60");
        check(g50 && g50->getSetting("on") == 0 && g50->getSetting("v") == 240, "generator{on=0;v=240} loads switched off at 240 V");
        check(g60 && g60->getSetting("on") == 1 && g60->getSetting("v") == 220, "generator60{v=220}: running (default) at 220 V");
        check(find(t, "light") != nullptr && find(t, "cable") != nullptr, "the items after them still load");
    }
    {
        tile legacy(sf::Vector2f(0, 0), &tm, "emptyfloor,cable,generator,");
        check(find(legacy, "generator") && find(legacy, "generator")->getSetting("v") == 230, "old save text (and the old comma-misplaced format) still loads, with defaults");
        tile broken(sf::Vector2f(0, 0), &tm, "floor,generator{on=0,light");
        check(find(broken, "generator") && find(broken, "generator")->getSetting("on") == 1 && !find(broken, "light"),
            "no closing brace: the generator is placed with defaults, the rest of the tile is skipped");
        tile empty(sf::Vector2f(0, 0), &tm, "floor,cable,generator{}");
        check(find(empty, "generator") && find(empty, "generator")->getSetting("on") == 1, "empty braces: defaults");
    }

    // ---- save and load ----
    {
        gameManager gm;
        station st(&tm);
        st.appendNewIsoLevel(4, 2, 64, "floor");
        isometricLevel* lv = st.getIsoLevel(0);
        lv->addObjectToTile(sf::Vector2f(1, 1), "cable");
        lv->addObjectToTile(sf::Vector2f(1, 1), "generator");
        lv->addObjectToTile(sf::Vector2f(1, 1), "generator");
        lv->addObjectToTile(sf::Vector2f(3, 2), "generator60");
        find(lv->levelTiles[0], "generator", 0)->setSetting("on", 0);
        find(lv->levelTiles[0], "generator", 0)->setSetting("v", 240);
        find(lv->levelTiles[0], "generator", 1)->setSetting("v", 215);
        gm.saveStationToDisc(&st, "testSettingsStation");
        const std::string file = readFile("testSettingsStation/0.level");
        check(file.find("generator{on=0;v=240},generator{v=215}") != std::string::npos, "the save file holds 'generator{on=0;v=240},generator{v=215}'");
        check(file.find("generator60{") == std::string::npos, "a generator at its defaults is saved as just its key");

        station loaded(&tm);
        check(gm.loadStationFromDisc(&loaded, "testSettingsStation", &tm), "reload");
        const tile& t0 = loaded.getIsoLevel(0)->levelTiles[0];
        check(find(t0, "generator", 0)->getSetting("on") == 0 && find(t0, "generator", 0)->getSetting("v") == 240, "first generator: off, 240 V");
        check(find(t0, "generator", 1)->getSetting("on") == 1 && find(t0, "generator", 1)->getSetting("v") == 215, "second generator on the same tile: on, 215 V");
        const tile& t6 = loaded.getIsoLevel(0)->levelTiles[2 + 4 * 1];
        check(find(t6, "generator60") && find(t6, "generator60")->getSetting("v") == 230, "60 Hz generator: defaults");
        gm.saveStationToDisc(&loaded, "testSettingsStation2");
        check(readFile("testSettingsStation2/0.level") == file, "saving the loaded station again gives the identical file");
    }

    std::cout << (failures ? "FAILURES: " : "ALL PASSED, failures=") << failures << "\n";
    return failures;
}


