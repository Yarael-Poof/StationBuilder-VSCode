// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
#include <iostream>
#include <fstream>
#include <filesystem>
#include <cmath>
#include "gameManager.h"
#include "tileCatalogue.h"
#include "content.h"
#include "flight.h"
#include "fixed_sizes.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}
static bool near(double _a, double _b, double _tol = 1e-9) { return std::abs(_a - _b) <= _tol * std::max(1.0, std::abs(_b)); }
static std::string f(double _x, int _d = 1) { char t[48]; snprintf(t, sizeof(t), "%.*f", _d, _x); return t; }
namespace fs = std::filesystem;
static const std::string game = SB_GAME_DIR;
static const std::string cases = SB_WORK_DIR "/storage_cases";
static textureManager tm;

static tileObject* find(station& _st, int _x, int _y, const std::string& _key)
{
    isometricLevel* l = _st.getIsoLevel(0);
    for (tileObject* o : l->levelTiles[l->coords2TileIndex(_x, _y)].allObjects()) if (o->tileTextureKey == _key) return o;
    return nullptr;
}
static std::string readFile(const std::string& _path)
{
    std::ifstream in(_path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

int main()
{
    // ---- the game's own containers and tanks fit in their tiles: 2 m x 2 m, a deck 2 m high ----
    for (const tileTypeInfo& type : tileCatalogue())
    {
        const double litres = std::max(type.storage.litres, type.fluid.tank ? type.fluid.capacity : 0.0);
        if (type.removed || litres <= 0.0) continue;
        const double most = type.footprint.x * type.footprint.y * shipTuning::tileMetres * shipTuning::tileMetres * shipTuning::deckMetres * 1000.0;
        check(litres <= most, type.name + ": " + std::to_string(int(litres)) + " L fits in its tiles (" + std::to_string(int(most)) + " L)");
    }
    if (!fixedSizes::load(SB_WORK_DIR "/storage_sizes")) return 1;   // (its sums are for containers, tanks and tubes of these sizes)
    for (const char* key : { "empty", "floor", "crate", "cargoContainer", "tank", "pipe" })
        tm.addTexture(key, "no_such_file.png");
    const materialInfo* ore = findMaterial("iron_ore");
    const materialInfo* ice = findMaterial("ice");
    const materialInfo* iron = findMaterial("iron");
    const materialInfo* waste = findMaterial("waste");
    const materialInfo* water = findMaterial("water");

    // ---- the solids ----
    check(ore && ice && iron && waste && findMaterial("slag") && ore->state == materialInfo::phase::solid && ice->state == materialInfo::phase::solid,
        "solids: iron ore, ice, iron, slag, waste");
    if (!ore || !ice || !iron || !waste || !water) return 1;
    check(near(ore->kilogramsPerLitre(), 2.4) && near(waste->kilogramsPerLitre(), 0.6), "iron ore packs at 2.4 kg per litre, waste at 0.6");

    // ---- one crate ----
    {
        tileObject crate(&tm, "crate");
        check(storage::isStore(crate) && crate.holdsContents() && crate.contents().empty() && crate.settingsText().empty(), "a new crate: storage, empty, nothing to save");
        check(storage::summary(crate.type->storage) == "Storage: 1000 L (1.0 m3),\nup to 2000 kg", "summary: " + storage::summary(crate.type->storage));
        check(near(storage::put(crate, *ore, 480), 480) && near(storage::put(crate, *ice, 92), 92), "480 kg of iron ore and 92 kg of ice go in");
        check(near(storage::usedLitres(crate), 200 + 100) && near(storage::usedKg(crate), 572) && crate.contents().size() == 2, "they take 200 L + 100 L, 572 kg");
        check(near(storage::put(crate, *ore, 20), 20) && near(storage::amountOf(crate, "iron_ore"), 500) && crate.contents().size() == 2, "more ore joins the ore: 500 kg");
        check(storage::put(crate, *water, 10) == 0.0 && near(storage::room(crate, *water), 0), "a liquid doesn't go in");
        // the volume limits a light material: 1000 - 300 L left, waste at 0.6 kg/L
        check(near(storage::room(crate, *waste), (1000.0 - 300.0 - 20.0 / 2.4) * 0.6, 1e-9), "room for waste: what fits in the litres left (" + f(storage::room(crate, *waste)) + " kg)");
        // the mass limit stops a dense one: 2000 - 592 kg left (iron would fit 3000 kg by volume)
        check(near(storage::room(crate, *iron), 2000.0 - 592.0, 1e-9) && near(storage::put(crate, *iron, 5000), 1408), "room for iron: the 2000 kg limit, so 1408 kg of 5000 go in");
        check(near(storage::room(crate, *ore), 0.0, 1e-9) && storage::put(crate, *ore, 1) == 0.0, "full by weight: nothing more goes in");
        check(near(storage::take(crate, "iron", 408), 408) && near(storage::take(crate, "ice", 1000), 92) && storage::take(crate, "slag", 5) == 0.0,
            "take: 408 kg of iron, all 92 kg of ice (asked for 1000), none of slag");
        check(crate.contents().size() == 2 && near(storage::usedKg(crate), 1500), "the ice is gone from the list; 1500 kg left");
        check(crate.settingsText() == "@iron_ore=500;@iron=1000", "saved as '@iron_ore=500;@iron=1000' (got '" + crate.settingsText() + "')");
        tileObject again(&tm, "crate");
        check(again.applySettingsText(crate.settingsText()) && again.contents() == crate.contents(), "and read back the same");
        storage::empty(crate);
        check(crate.contents().empty() && crate.settingsText().empty(), "emptied: nothing to save");
        tileObject odd(&tm, "crate");
        check(!odd.applySettingsText("@water=10;@lava=5;@ice=50") && near(storage::amountOf(odd, "ice"), 50) && odd.contents().size() == 1,
            "a liquid or an unknown material in a saved crate: left out, said so; the ice stays");
        tileObject over(&tm, "crate");
        check(!over.applySettingsText("@iron=1500;@iron_ore=1000") && near(storage::usedKg(over), 2000) && near(storage::amountOf(over, "iron_ore"), 500),
            "more than it holds now: it keeps what fits (iron 1500 kg, then 500 of the 1000 kg of ore), and says so");
        tileObject tank(&tm, "tank");
        check(!storage::isStore(tank) && storage::put(tank, *ore, 10) == 0.0 && tank.amountOf("water") == 1000, "a tank isn't storage: no ore goes in");
    }

    // ---- in a station: saved and loaded, and a big container through any of its tiles ----
    {
        gameManager gm;
        station st(&tm); st.appendNewIsoLevel(6, 4, 64, "floor");
        isometricLevel* l = st.getIsoLevel(0);
        l->addObjectToTile(sf::Vector2f(1, 1), "crate");
        l->addObjectToTile(sf::Vector2f(3, 2), "cargoContainer");      // on 3,2 and 4,2
        storage::put(*find(st, 1, 1, "crate"), *ice, 300);
        tileObject* part = find(st, 3, 2, "cargoContainer");
        check(part && part->isPart() && near(storage::put(*part, *ore, 9000), 9000), "9000 kg of ore put in the cargo container through its part on 3,2");
        tileObject* container = find(st, 4, 2, "cargoContainer");
        check(container && !container->isPart() && near(storage::amountOf(*container, "iron_ore"), 9000) && near(storage::usedLitres(*part), 3750),
            "it is in the container itself (on 4,2): 9000 kg, 3750 of 12000 L");
        check(near(storage::room(*part, *ore), 11000) && near(storage::room(*part, *waste), (12000.0 - 3750.0) * 0.6), "room: 11000 kg more ore (its 20 t limit), or 4950 kg of waste (its volume)");
        gm.saveStationToDisc(&st, "testStorageStation");
        const std::string file = readFile("testStorageStation/0.level");
        check(file.find("crate{@ice=300}") != std::string::npos && file.find("cargoContainer{@iron_ore=9000}") != std::string::npos, "saved: crate{@ice=300}, cargoContainer{@iron_ore=9000}");
        station loaded(&tm);
        check(gm.loadStationFromDisc(&loaded, "testStorageStation", &tm), "reload");
        check(near(storage::amountOf(*find(loaded, 1, 1, "crate"), "ice"), 300) && near(storage::amountOf(*find(loaded, 3, 2, "cargoContainer"), "iron_ore"), 9000),
            "both come back holding what they held (the container read through its part)");
        check(!loaded.getIsoLevel(0)->canAddToTile(sf::Vector2f(3, 2), "crate") && !loaded.getIsoLevel(0)->canAddToTile(sf::Vector2f(4, 2), "crate"),
            "the container's two tiles are taken: no crate on either");
    }

    // ---- what the content files say ----
    {
        const std::string folder = cases + "/bad";
        fs::remove_all(folder);
        fs::create_directories(folder);
        fs::copy(game + "/content", folder, fs::copy_options::recursive);
        std::ofstream(folder + "/extra.toml") <<
            "[item.both]\nart = \"tiles/tank.png\"\nfluid.tank = { litres = 10, conductance = 1 }\nstorage = { litres = 10 }\n\n"
            "[item.noRoom]\nart = \"tiles/tank.png\"\nstorage = { kg = 10 }\n\n"
            "[item.storeFloor]\nart = \"tiles/floor64.png\"\nlayer = \"floor\"\nstorage = { litres = 10 }\n";
        content::load(folder);
        auto said = [](const std::string& _where, const std::string& _text) {
            for (const content::message& m : content::lastReport().messages)
                if (m.error && m.where.find(_where) != std::string::npos && m.text.find(_text) != std::string::npos) return true;
            return false;
        };
        check(said("[item.both]", "a tank (liquids) or storage (solids), not both"), "a tank that is also storage: an error");
        check(said("[item.noRoom]", "storage.litres: missing"), "storage without litres: an error");
        check(said("[item.storeFloor]", "only fixtures can be storage"), "a floor that is storage: an error");
        fixedSizes::load(SB_WORK_DIR "/storage_sizes");
        check(content::lastReport().errors() == 0, "back to the game's content");
    }

    std::cout << (failures ? "FAILURES: " : "ALL PASSED, failures=") << failures << "\n";
    return failures;
}
