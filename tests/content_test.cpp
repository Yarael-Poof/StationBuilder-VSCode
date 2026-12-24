// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
#include <iostream>
#include <fstream>
#include <filesystem>
#include <algorithm>
#include <cmath>
#include "content.h"
#include "tileCatalogue.h"
#include "station.h"
#include "textureManager.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}
static bool near(double _a, double _b) { return std::abs(_a - _b) <= 1e-9 * std::max(1.0, std::abs(_b)); }

namespace fs = std::filesystem;
static const std::string game = SB_GAME_DIR;
static const std::string real = game + "/content";
static const std::string cases = SB_WORK_DIR "/content_cases";

//a content folder with the game's structure items (so levels can be built) and these files
static std::string folder(const std::string& _name, const std::vector<std::pair<std::string, std::string>>& _files)
{
    const std::string path = cases + "/" + _name;
    fs::remove_all(path);
    fs::create_directories(path);
    fs::copy_file(real + "/structure.toml", path + "/structure.toml");
    for (const auto& [file, text] : _files)
        std::ofstream(path + "/" + file) << text;
    return path;
}
//true if the last load has a message (error or warning as asked) whose place and text contain these
static bool said(const std::string& _where, const std::string& _text, bool _error = true)
{
    for (const content::message& m : content::lastReport().messages)
        if (m.error == _error && m.where.find(_where) != std::string::npos && m.text.find(_text) != std::string::npos) return true;
    return false;
}
static void dump()
{
    for (const content::message& m : content::lastReport().messages)
        std::cout << "    " << (m.error ? "E " : "W ") << m.where << ": " << m.text << "\n";
}

int main()
{
    fs::current_path(game);   //art paths are from the game folder

    // ---- the game's own files ----
    {
        const content::report& r = content::load(real);
        check(r.errors() == 0 && r.warnings() == 0, "the game's content: no errors, no warnings");
        if (r.errors() || r.warnings()) dump();
        //the user adds their own items, so check the game's own are all there rather than a count
        int missing = 0;
        for (const char* key : { "empty", "floor", "wallUL", "wallUR", "wallLL", "wallLR", "cable", "riser", "riserPipe", "riserDuct", "generator",
                                 "generator60", "light", "heater", "pipe", "pump", "tank", "coolantTank", "exchanger", "largeTank", "largeGenerator", "plateExchanger" })
            missing += findTileType(key) == nullptr;
        check(r.files.size() >= 6 && missing == 0 && r.items >= 22 && findMaterial("water") && findMaterial("coolant") && r.families >= 3 &&
            familyOf("wallUL") && familyOf("doorUL") && familyOf("doorUL")->name == "Door",
            "every one of the game's items, water and coolant, the families: Wall, Door and Riser among them (" + std::to_string(r.items) + " items, " +
            std::to_string(r.materials) + " materials, " + std::to_string(r.families) + " families)");
        check(std::find(r.files.begin(), r.files.end(), "content/liquids.toml") != r.files.end() && std::is_sorted(r.files.begin(), r.files.end()),
            "files are named from the game folder, read in name order");

        const tileTypeInfo* gen = findTileType("generator60");
        check(gen && gen->electrical.source && near(gen->electrical.emf, 230) && near(gen->electrical.frequency, 60) && near(gen->electrical.ratedPower, 5000) &&
            near(gen->electrical.sourceResistance, 0.1) && near(gen->electrical.sourceInductance, 0.5e-3) && near(gen->electrical.efficiency, 0.75) &&
            near(gen->thermal.heatCapacity, 20000), "generator60: the same numbers as the old C++ row");
        check(gen && gen->settings.size() == 2 && gen->settings[1].key == "v" && gen->settings[1].minimum == 210 && gen->settings[1].maximum == 250 &&
            gen->settings[1].unit == "V" && gen->settings[0].type == itemSetting::kind::toggle && gen->settings[0].defaultValue == 1.0, "its settings: on (a toggle, on), v 210..250 V");
        check(near(findTileType("light")->electrical.loadResistance, 230.0 * 230.0 / 60.0) && near(findTileType("heater")->electrical.loadResistance, 26.45),
            "loads from watts: light 881.7 ohm, heater 26.45 ohm");
        const tileTypeInfo* heater = findTileType("heater");
        check(heater->settings.size() == 2 && heater->settings[1].unit == "\xC2\xB0" "C" && heater->settings[1].defaultValue == 21, "heater thermostat 21 \xC2\xB0" "C (UTF-8 unit)");
        const tileTypeInfo* pump = findTileType("pump");
        check(pump->fluid.pump && pump->ports.size() == 2 && pump->ports[1].flow == portInfo::direction::out && pump->ports[1].side == 0 &&
            near(pump->fluid.pumpHead, 150) && near(pump->electrical.loadResistance, 230.0 * 230.0 / 250.0) && pump->turnArt.size() == 3,
            "the pump: in at LR, out at UL, 150 kPa, a 250 W load, art for each turn");
        std::string aliasSettings;
        check(resolveAlias("pumpLR", aliasSettings) == "pump" && aliasSettings == "r=2" && resolveAlias("cable", aliasSettings) == "cable" && aliasSettings.empty(),
            "an old save's pumpLR loads as the pump turned twice");
        const tileTypeInfo* big = findTileType("largeTank");
        check(big && big->footprint == sf::Vector2i(2, 2) && big->ports.size() == 2 && findSetting(*big, "r") && findSetting(*big, "r")->hidden,
            "the large tank: 2 x 2, two ports, a hidden turn setting");
        check(findTileType("tank")->fluid.tank && findTileType("tank")->fluid.capacity > 0.0 && near(findTileType("exchanger")->fluid.exchange, 300),
            "a tank, an exchanger of 300 W/K");
        check(findTileType("wallLL")->layer == tileLayer::wall && findTileType("wallLL")->wallEdge == 2 && near(findTileType("wallLL")->thermal.wallConductance, 0.5) &&
            findTileType("empty")->layer == tileLayer::background && findTileType("floor")->layer == tileLayer::floor, "layers and wall edges");
        const tileTypeInfo* cable = findTileType("cable");
        const itemSetting* shapeSetting = findSetting(*cable, "c");
        const itemSetting* underSetting = findSetting(*cable, "u");
        check(cable->settings.size() == 2 && shapeSetting && shapeSetting->hidden && shapeSetting->defaultValue == 15 &&
            underSetting && underSetting->hidden && underSetting->defaultValue == 0 &&
            cable->drawArms == "cross" && findTileType("riser")->drawArms == "cross_upright" && findTileType("exchanger")->drawArms == "pipe",
            "shape = true gives the hidden c setting, under_floor = true the hidden u; draw_arms as written");
        check(findTileType("riserPipe")->fluid.vertical && near(findTileType("riserDuct")->thermal.ductConductance, 200), "pipe riser links vertically, duct 200 W/K");
        check(familyOf("wallLR") && familyOf("wallLR")->keys.size() == 4 && familyOf("wallLR")->keys[2] == "wallLR" && !familyOf("pump") &&
            kindFamilyOf("riserDuct") && kindFamilyOf("riserDuct")->labels[2] == "Air duct", "families: Wall turns, Riser kinds (the pump turns as a machine)");
        const std::vector<std::string> tabs = { "Floors", "Walls", "Hull", "Cables", "Risers", "Power", "Lights", "Heating", "Pipes", "Tanks", "Cooling", "Storage", "Tubes", "Industry", "Outside", "Ship" };
        check(catalogueStore::tabOrder() == tabs, "the menu's tab order");
        const materialInfo* water = findMaterial("water");
        check(water && water->state == materialInfo::phase::liquid && water->colour == sf::Color(0x3a, 0x8c, 0xff) && near(water->density, 1000) &&
            near(water->heatCapacity, 4180), "water: a liquid, #3a8cff, 1000 kg/m3, 4180 J/(kg K)");
        check(findTileType("cable")->origin.find("content/power.toml:") == 0, "each item knows where it was defined: " + findTileType("cable")->origin);
    }

    // ---- problems: told clearly, everything else still loads ----
    {
        const std::string bad = folder("bad", {
            { "a.toml", "[item.broken\nname = 1\n" },
            { "b.toml",
              "[item.good]\nart = \"tiles/heater.png\"\nelectrical.load = { watts = 100 }\n\n"
              "[item.typo]\nart = \"tiles/light.png\"\nnmae = \"Typo\"\n\n"
              "[item.badType]\nart = \"tiles/light.png\"\nelectrical.load = { watts = \"lots\" }\n\n"
              "[item.badLayer]\nart = \"tiles/light.png\"\nlayer = \"ceiling\"\n\n"
              "[item.wallNoEdge]\nart = \"tiles/wallUL.png\"\nlayer = \"wall\"\n\n"
              "[item.twoKinds]\nart = \"tiles/cable.png\"\nelectrical = { conductor = { ohms = 1 }, riser = { ohms = 1 } }\n\n"
              "[item.arms]\nart = \"tiles/pipe.png\"\ndraw_arms = \"nothing\"\n\n"
              "[item.badSettings]\nart = \"tiles/light.png\"\nsettings = [ { key = \"On\", toggle = true }, { key = \"n\", min = 5, max = 1, default = 3 } ]\n\n"
              "[item.noArt]\nname = \"No art\"\n\n"
              "[item.\"bad key\"]\nart = \"tiles/light.png\"\n\n"
              "[turns.Short]\nitems = [\"good\"]\n\n"
              "[kinds.Odd]\nitems = [\"good\", \"typo\"]\nlabels = [\"a\"]\n\n"
              "[material.goo]\nphase = \"jelly\"\ncolour = \"red\"\ndensity = -1\nheat_capacity = 10\n\n"
              "[mystery]\nx = 1\n" },
            { "c.toml", "[item.good]\nart = \"tiles/light.png\"\n" },
        });
        const content::report& r = content::load(bad);
        check(said("a.toml:", "can't read the file"), "a file that isn't valid TOML: 'can't read the file' with its line");
        check(findTileType("good") && near(findTileType("good")->electrical.loadResistance, 230.0 * 230.0 / 100.0) && findTileType("good")->origin.find("b.toml") != std::string::npos,
            "the good item loads (the first definition of it counts)");
        check(said("c.toml", "already defined at"), "...the second definition of 'good' is an error naming the first");
        check(findTileType("typo") && said("[item.typo]", "nmae: not a field this game knows", false), "an unknown field is a warning; the item still loads");
        check(!findTileType("badType") && said("[item.badType]", "electrical.load.watts: must be a number"), "a text where a number goes: the item is left out");
        check(!findTileType("badLayer") && said("[item.badLayer]", "layer: must be"), "an unknown layer");
        check(!findTileType("wallNoEdge") && said("[item.wallNoEdge]", "a wall needs edge") && !said("[item.wallNoEdge]", "missing"), "a wall without an edge");
        check(!findTileType("twoKinds") && said("[item.twoKinds]", "a conductor or a riser, not both"), "a conductor and a riser at once");
        check(!findTileType("arms") && said("[item.arms]", "draw_arms: must be"), "draw_arms naming nothing");
        check(!findTileType("badSettings") && said("[item.badSettings]", "settings[0].key: lower case") && said("[item.badSettings]", "settings[1].max") && said("[item.badSettings]", "settings[1].default: must be a number 5 or more"),
            "bad settings: an upper-case key, max below min");
        check(!findTileType("noArt") && said("[item.noArt]", "art: missing"), "an item without art");
        check(!findTileType("bad key") && said("bad key", "can only have letters"), "a key with a space");
        check(said("[turns.Short]", "needs 4 items") && !familyOf("good"), "a turns family without 4 items");
        check(said("[kinds.Odd]", "one label for each item") && !said("[kinds.Odd]", "twice") && !kindFamilyOf("good"), "a kinds family short of labels");
        check(said("[material.goo]", "phase: must be") && said("[material.goo]", "colour: must be") && said("[material.goo]", "density: must be") && !findMaterial("goo"),
            "a bad material: phase, colour and density all reported, left out");
        check(said("[mystery]", "not a section this game knows", false), "an unknown section is a warning");
        check(findTileType("cable") && findTileType("cable")->removed && said("power.toml", "no longer in the files", false),
            "the game's own items, not in this folder: kept for what's placed, marked removed");
        std::cout << "  (" << r.errors() << " errors, " << r.warnings() << " warnings)\n";
    }

    // ---- reloading: definitions change in place ----
    {
        const std::string lampV1 = "[item.lamp]\nname = \"Lamp\"\ntab = \"Lights\"\nart = \"tiles/light.png\"\nelectrical.load = { watts = 100 }\n"
            "settings = [ { key = \"on\", toggle = true, default = true }, { key = \"b\", default = 5, min = 0, max = 10 } ]\n\n"
            "[item.gone]\nart = \"tiles/light.png\"\n";
        const std::string lampV2 = "[item.lamp]\nname = \"Lamp\"\ntab = \"Lights\"\nart = \"tiles/heater.png\"\nelectrical.load = { watts = 200 }\n"
            "settings = [ { key = \"on\", toggle = true, default = true } ]\n\n[item.fresh]\nart = \"tiles/light.png\"\n";
        const std::string r1 = folder("r1", { { "lamp.toml", lampV1 } });
        const std::string r2 = folder("r2", { { "lamp.toml", lampV2 } });
        const std::string r3 = folder("r3", { { "lamp.toml", "[item.lamp]\nart = \"tiles/light.png\"\nelectrical.load = { watts = -5 }\n" } });
        const std::string r4 = folder("r4", { { "lamp.toml", "[item.lamp]\nart = \"tiles/light.png\"\nlayer = \"floor\"\n" } });

        content::load(r1);
        check(findTileType("cable")->removed && !findTileType("floor")->removed, "r1: the game's power items gone, its structure still there");
        const tileTypeInfo* lamp = findTileType("lamp");
        const std::uint64_t generation = catalogueGeneration();
        content::load(r2);
        check(findTileType("lamp") == lamp && near(lamp->electrical.loadResistance, 230.0 * 230.0 / 200.0) && lamp->settings.size() == 1 && lamp->art == "tiles/heater.png",
            "r2: the lamp is updated in place (same entry, now 200 W, one setting, new art)");
        check(findTileType("fresh") && !findTileType("fresh")->removed, "a new item appears");
        check(findTileType("gone") && findTileType("gone")->removed, "an item no longer in the files stays, marked removed");
        check(catalogueGeneration() > generation, "the content generation goes up (the networks rebuild)");
        {
            textureManager tm; tm.addTexture("empty", "tiles/empty64white.png"); tm.addTexture("floor", "tiles/floor64.png"); tm.addTexture("gone", "tiles/light.png");
            tile t(sf::Vector2f(0, 0), &tm, "empty,floor");
            check(!t.canPlace(*findTileType("gone")), "a removed item can't be placed");
        }
        content::load(r3);
        check(near(lamp->electrical.loadResistance, 230.0 * 230.0 / 200.0) && said("[item.lamp]", "kept its previous definition"),
            "r3: the lamp with an error keeps its previous definition, and says so");
        content::load(r4);
        check(lamp->layer == tileLayer::fixture && said("[item.lamp]", "needs a restart"), "r4: changing its layer needs a restart (kept as it was)");
    }

    // ---- F5 in the game: content::reload on a station ----
    {
        const std::string lampV1 = "[item.lamp]\nart = \"tiles/light.png\"\nelectrical.load = { watts = 100 }\n"
            "settings = [ { key = \"on\", toggle = true, default = true }, { key = \"b\", default = 5, min = 0, max = 10 } ]\n";
        const std::string lampV2 = "[item.lamp]\nart = \"tiles/heater.png\"\nelectrical.load = { watts = 200 }\n"
            "settings = [ { key = \"b\", default = 5, min = 0, max = 20 } ]\n";
        const std::string s1 = folder("s1", { { "lamp.toml", lampV1 } });
        const std::string s2 = folder("s2", { { "lamp.toml", lampV2 } });
        content::load(s1);
        textureManager tm;
        content::loadArt(tm);
        check(content::lastReport().errors() == 0 && tm.hasTexture("lamp") && tm.hasTexture("floor"), "loadArt registers every item's art");
        if (content::lastReport().errors() != 0 || !tm.hasTexture("lamp") || !tm.hasTexture("floor"))
        {
            std::cout << "   (lamp " << tm.hasTexture("lamp") << ", floor " << tm.hasTexture("floor") << ")\n";
            for (const auto& m : content::lastReport().messages)
                std::cout << "   " << (m.error ? "error " : "warning ") << m.where << ": " << m.text << "\n";
        }
        station st(&tm); st.appendNewIsoLevel(4, 4, 64, "floor");
        isometricLevel* l = st.getIsoLevel(0);
        check(l->addObjectToTile(sf::Vector2f(2, 2), "lamp", "on=0;b=7"), "a lamp placed, switched off, b = 7");
        tileObject* placed = nullptr;
        for (tileObject* o : l->levelTiles[l->coords2TileIndex(2, 2)].allObjects()) if (o->tileTextureKey == "lamp") placed = o;
        const std::uint64_t revision = st.getRevision();
        content::reload(s2, st, tm);
        check(placed->getSetting("b") == 7 && placed->allSettingValues().size() == 1 && placed->settingsText() == "b=7",
            "after the reload: b kept (7), 'on' dropped (the lamp no longer has it)");
        check(st.getRevision() != revision, "every level is marked changed, so the simulations rebuild");
        sf::Image heaterArt; heaterArt.loadFromFile("tiles/heater.png");
        const sf::Image now = placed->getTexture()->copyToImage();
        bool same = now.getSize() == heaterArt.getSize();
        for (unsigned y = 0; same && y < now.getSize().y; y++) for (unsigned x = 0; same && x < now.getSize().x; x++) same = now.getPixel(x, y) == heaterArt.getPixel(x, y);
        check(same, "the placed lamp now shows its new art (the heater picture)");

        const std::string s3 = folder("s3", { { "lamp.toml", "[item.lamp]\nart = \"tiles/no_such_picture.png\"\nelectrical.load = { watts = 200 }\n" } });
        content::reload(s3, st, tm);
        check(said("[item.lamp]", "art: can't load \"tiles/no_such_picture.png\"") && placed->getTexture() == tm.getTexture("lamp"),
            "art that won't load: an error, and the lamp keeps the picture it had");

        // a material's icon: its picture without the empty edges, taken in and out with a reload
        sf::Image chip;
        chip.create(16, 16, sf::Color::Transparent);
        for (unsigned y = 4; y < 10; y++) for (unsigned x = 3; x < 11; x++) chip.setPixel(x, y, sf::Color(40, 160, 90));
        const std::string file = fs::path(cases + "/chip.png").generic_string();
        chip.saveToFile(file);
        const std::string part = "\nphase = \"solid\"\ndensity = 900\nheat_capacity = 800\n";
        const std::string s4 = folder("s4", { { "parts.toml", "[material.chips]" + part + "icon = \"" + file + "\"\n[material.bare]" + part +
            "[material.lost]" + part + "icon = \"tiles/no_such_icon.png\"\n" } });
        content::reload(s4, st, tm);
        const materialInfo* chips = findMaterial("chips");
        check(content::lastReport().errors() == 0 && chips && chips->iconTexture && chips->iconArea == sf::IntRect(3, 4, 8, 6), "a material's icon, without the empty edges round it");
        check(!findMaterial("bare")->iconTexture && !findMaterial("lost")->iconTexture && said("[material.lost]", "icon: can't load", false),
            "no icon, or one that won't load (a warning): the colour is shown");
        content::reload(folder("s5", { { "parts.toml", "[material.chips]" + part } }), st, tm);
        check(!findMaterial("chips")->iconTexture, "the icon taken out of the file: the colour again");
    }

    // ---- the game's own files again (and the folder missing altogether) ----
    content::load(cases + "/nowhere");
    check(said("nowhere", "the content folder isn't there"), "a missing content folder is reported");
    check(content::load(real).errors() == 0 && !findTileType("cable")->removed, "back to the game's files: the cable is back");

    std::cout << (failures ? "FAILURES: " : "ALL PASSED, failures=") << failures << "\n";
    return failures;
}
