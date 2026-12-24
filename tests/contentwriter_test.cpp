// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
#include <iostream>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <cmath>
#include "content.h"
#include "contentWriter.h"
#include "tileCatalogue.h"
#include "old_smelter.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}
namespace fs = std::filesystem;
static const std::string real = SB_GAME_DIR "/content";
static const std::string cases = SB_WORK_DIR "/writer_cases";

static std::string readFile(const std::string& _path)
{
    std::ifstream in(_path, std::ios::binary);
    std::stringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}
static void writeFile(const std::string& _path, const std::string& _text)
{
    std::ofstream(_path, std::ios::binary) << _text;
}
static int errorsIn(const std::vector<content::message>& _messages)
{
    int n = 0;
    for (const content::message& m : _messages) n += m.error;
    return n;
}
static std::string firstProblem(const std::vector<content::message>& _messages)
{
    return _messages.empty() ? "" : _messages.front().text;
}

int main()
{
    // ---- numbers and text ----
    check(contentWriter::number(230) == "230" && contentWriter::number(0.5) == "0.5" && contentWriter::number(0.00015) == "0.00015" &&
        contentWriter::number(-2000) == "-2000" && contentWriter::number(1e-9) == "1e-09", "numbers: " + contentWriter::number(0.00015) + ", " + contentWriter::number(1e-9));
    check(std::strtod(contentWriter::number(1.0 / 3.0).c_str(), nullptr) == 1.0 / 3.0 && std::strtod(contentWriter::number(0.1 + 0.2).c_str(), nullptr) == 0.1 + 0.2,
        "a number reads back exactly: " + contentWriter::number(1.0 / 3.0));
    check(contentWriter::quoted("say \"hi\" \\ there") == "\"say \\\"hi\\\" \\\\ there\"", "quotes and backslashes escaped: " + contentWriter::quoted("say \"hi\" \\ there"));

    // ---- every item and material in the game: written, read back the same ----
    int items = 0, sameItems = 0, materials = 0, sameMaterials = 0;
    std::string firstDifferent;
    for (const tileTypeInfo& type : tileCatalogue())
    {
        if (type.removed) continue;
        items++;
        const std::string text = contentWriter::itemText(type);
        tileTypeInfo read;
        const std::vector<content::message> problems = content::readItemText(text, type.key, "test", read);
        const bool same = errorsIn(problems) == 0 && contentWriter::itemText(read) == text && read.settings.size() == type.settings.size() &&
            read.ports.size() == type.ports.size() && read.recipes.size() == type.recipes.size() && read.footprint == type.footprint &&
            read.layer == type.layer && read.electrical.isElectrical() == type.electrical.isElectrical() &&
            std::abs(read.electrical.loadResistance - type.electrical.loadResistance) <= 1e-4 * std::max(1.0, type.electrical.loadResistance) &&
            read.fluid.carriesLiquid == type.fluid.carriesLiquid && read.storage.litres == type.storage.litres && read.maxTemperature == type.maxTemperature;
        sameItems += same;
        if (!same && firstDifferent.empty())
            firstDifferent = type.key + ": " + firstProblem(problems) + "\n" + text;
    }
    check(items > 25 && sameItems == items, std::to_string(sameItems) + " of " + std::to_string(items) + " items written and read back the same" +
        (firstDifferent.empty() ? "" : "; first different: " + firstDifferent));
    for (const materialInfo& m : materialCatalogue())
    {
        if (m.removed) continue;
        materials++;
        const std::string text = contentWriter::materialText(m);
        materialInfo read;
        const std::vector<content::message> problems = content::readMaterialText(text, m.key, "test", read);
        sameMaterials += errorsIn(problems) == 0 && contentWriter::materialText(read) == text && read.colour == m.colour && read.state == m.state &&
            read.density == m.density && read.heatCapacity == m.heatCapacity && read.icon == m.icon;
    }
    {
        materialInfo part = *findMaterial("iron"), read;
        part.icon = "tiles/parts/chips.png";
        check(errorsIn(content::readMaterialText(contentWriter::materialText(part), part.key, "test", read)) == 0 && read.icon == part.icon, "a material's icon is written and read back");
    }
    check(materials >= 7 && sameMaterials == materials, std::to_string(sameMaterials) + " of " + std::to_string(materials) + " materials read back the same");
    {
        tileTypeInfo smelter;
        check(errorsIn(content::readItemText(oldSmelter::text(), "smelter", "test", smelter)) == 0, "the old smelter reads");
        const std::string text = contentWriter::itemText(smelter);
        check(text.find("[item.smelter]\nname = \"Smelter\"\ntab = \"Industry\"\nart = \"tiles/smelter.png\"") == 0 &&
            text.find("electrical.load = { watts = 4000 }") != std::string::npos && text.find("max_temperature = 60") != std::string::npos &&
            text.find("{ tile = [0, 0], side = \"UL\", carries = \"items\", flow = \"in\" },") != std::string::npos &&
            text.find("[[item.smelter.recipe]]\nname = \"Smelt iron\"\ntime = 8\nin = { iron_ore = 10 }\nout = { iron = 6, slag = 4 }\nheat = 2000") != std::string::npos &&
            text.find("\"r\"") == std::string::npos && text.find("\"rc\"") == std::string::npos && text.find("blocked =") != std::string::npos,
            "the smelter as the files write it (no r or rc: the loader adds those):\n" + text);
        const std::string cable = contentWriter::itemText(*findTileType("cable"));
        check(cable.find("shape = true") != std::string::npos && cable.find("draw_arms = \"cross\"") != std::string::npos && cable.find("settings") == std::string::npos,
            "a cable: shape = true, no settings list");
        const std::string pump = contentWriter::itemText(*findTileType("pump"));
        check(pump.find("art = [") != std::string::npos && pump.find("fluid.pump = {") != std::string::npos && pump.find("pushes") == std::string::npos,
            "the pump: a list of pictures, ports rather than pushes");
        // a list of 8: entries 0, 2, 4 and 6 are the quarter turns, the rest between them
        tileTypeInfo eight, again;
        const std::string list = "art = [\"0\", \"1\", \"2\", \"3\", \"4\", \"5\", \"6\", \"7\"]";
        check(errorsIn(content::readItemText("[item.x]\nname = \"X\"\n" + list + "\n", "x", "w", eight)) == 0 && eight.art == "0" &&
            eight.turnArt == std::vector<std::string>{ "2", "4", "6" } && eight.diagonalArt == std::vector<std::string>{ "1", "3", "5", "7" }, "eight pictures read");
        const std::string written = contentWriter::itemText(eight);
        check(written.find(list) != std::string::npos && errorsIn(content::readItemText(written, "x", "w", again)) == 0 &&
            again.turnArt == eight.turnArt && again.diagonalArt == eight.diagonalArt, "and written back the same:\n" + written);
    }

    // ---- problems are found without touching the catalogue ----
    {
        tileTypeInfo read;
        const std::vector<content::message> bad = content::readItemText("[item.x]\nname = \"X\"\nfootprint = [2, 1]\nelectrical.load = { watts = 50 }\n", "x", "w", read);
        check(errorsIn(bad) >= 2 && !findTileType("x"), "no art and a big machine with no power port: errors, and nothing added (" + firstProblem(bad) + ")");
        const std::vector<content::message> broken = content::readItemText("[item.x\n", "x", "w", read);
        check(errorsIn(broken) == 1 && broken.front().text.find("can't read it") == 0, "TOML that won't parse: " + firstProblem(broken));
        const std::vector<content::message> arms = content::readItemText("[item.x]\nart = \"a.png\"\ndraw_arms = \"nothing\"\n", "x", "w", read);
        check(errorsIn(arms) == 1 && firstProblem(arms).find("draw_arms") == 0, "draw_arms naming nothing: " + firstProblem(arms));
    }

    // ---- finding and replacing one table in a file ----
    fs::remove_all(cases);
    fs::create_directories(cases);
    const std::string sample = "# my items\n\n# the first\n[item.a]\nname = \"A\"   # a comment\n\n[[item.a.recipe]]\ntime = 1\n\n# about b\n[item.b]\nname = \"B\"\n";
    {
        std::vector<std::string> lines;
        std::stringstream in(sample);
        for (std::string line; std::getline(in, line);) lines.push_back(line);
        int first = 0, end = 0;
        check(contentWriter::findEntry(lines, "item", "a", first, end) && first == 3 && end == 8, "[item.a] is lines 3 to 8 (its recipe in; b's comment out): " +
            std::to_string(first) + ".." + std::to_string(end));
        check(contentWriter::findEntry(lines, "item", "b", first, end) && first == 10 && end == 12, "[item.b] runs to the end");
        check(!contentWriter::findEntry(lines, "item", "c", first, end), "no [item.c]");
    }
    {
        const std::string path = cases + "/sample.toml";
        writeFile(path, sample);
        std::string error;
        check(contentWriter::writeEntry(path, "item", "a", "[item.a]\nname = \"A2\"", error), "replace a");
        check(readFile(path) == "# my items\n\n# the first\n[item.a]\nname = \"A2\"\n\n# about b\n[item.b]\nname = \"B\"\n",
            "a replaced (its recipe gone with it), the comments above it and above b kept:\n" + readFile(path));
        check(readFile(path + ".bak") == sample, "the file's first text kept as sample.toml.bak");
        check(contentWriter::writeEntry(path, "item", "c", "[item.c]\nname = \"C\"", error) &&
            readFile(path).size() > 32 && readFile(path).substr(readFile(path).size() - 32) == "name = \"B\"\n\n[item.c]\nname = \"C\"\n", "c added at the end after a blank line");
        check(readFile(path + ".bak") == sample, "the backup is still the text from before the first change");
        check(contentWriter::removeEntry(path, "item", "a", error) && readFile(path) == "# my items\n\n# about b\n[item.b]\nname = \"B\"\n\n[item.c]\nname = \"C\"\n",
            "a removed with the comment just above it:\n" + readFile(path));
        check(!contentWriter::removeEntry(path, "item", "zzz", error) && error.find("isn't in") != std::string::npos, "removing what isn't there: " + error);
        // line endings kept
        const std::string crlfPath = cases + "/crlf.toml";
        writeFile(crlfPath, "[item.a]\r\nname = \"A\"\r\n\r\n[item.b]\r\nname = \"B\"\r\n");
        contentWriter::writeEntry(crlfPath, "item", "b", "[item.b]\nname = \"B2\"", error);
        check(readFile(crlfPath) == "[item.a]\r\nname = \"A\"\r\n\r\n[item.b]\r\nname = \"B2\"\r\n", "a file with \\r\\n keeps them");
        check(contentWriter::writeEntry(cases + "/sub/new.toml", "material", "m", "[material.m]\nname = \"M\"", error) && readFile(cases + "/sub/new.toml") == "[material.m]\nname = \"M\"\n",
            "a new file (and folder) made for a new entry");
    }

    // ---- the whole game's content rewritten through the writer: it loads the same ----
    {
        const std::string copy = cases + "/game";
        fs::create_directories(copy);
        for (const fs::directory_entry& e : fs::directory_iterator(real))
            if (e.path().extension() == ".toml" || e.path().extension() == ".md")
                fs::copy_file(e.path(), copy + "/" + e.path().filename().string());
        std::vector<std::pair<std::string, std::string>> before;   //key, text
        bool allWritten = true;
        std::string error;
        auto fileOf = [&](const std::string& _origin) {
            const std::string place = _origin.substr(0, _origin.rfind(" ["));
            return copy + "/" + fs::path(place.substr(0, place.rfind(':'))).filename().string();
        };
        for (const tileTypeInfo& type : tileCatalogue())
        {
            if (type.removed) continue;
            before.push_back({ type.key, contentWriter::itemText(type) });
            allWritten = allWritten && contentWriter::writeEntry(fileOf(type.origin), "item", type.key, before.back().second, error);
        }
        for (const materialInfo& m : materialCatalogue())
            if (!m.removed)
                allWritten = allWritten && contentWriter::writeEntry(fileOf(m.origin), "material", m.key, contentWriter::materialText(m), error);
        check(allWritten, "every item and material written back into its own file " + error);
        const std::string industry = readFile(copy + "/industry.toml");
        check(industry.find("# A 2 x 2 furnace: iron ore in at its upper left") != std::string::npos && industry.find("# Industry: machines that make things.") == 0,
            "the comments between and above the tables are still there");
        const int itemsBefore = int(before.size());
        const content::report& report = content::load(copy);
        check(report.errors() == 0 && report.warnings() == 0 && report.items == itemsBefore, "it loads: " + std::to_string(report.items) + " items, " +
            std::to_string(report.errors()) + " errors, " + std::to_string(report.warnings()) + " warnings" + (report.messages.empty() ? "" : " (" + report.messages.front().where + " " + report.messages.front().text + ")"));
        int same = 0;
        for (const auto& [key, text] : before)
            same += findTileType(key) && contentWriter::itemText(*findTileType(key)) == text;
        check(same == itemsBefore, std::to_string(same) + " of " + std::to_string(itemsBefore) + " items the same after the reload");
        check(familyOf("wallLR") && kindFamilyOf("riserTube") && catalogueStore::tabOrder().back() == "Ship", "families and the menu untouched");
        // one change: the smelter twice as quick, everything else in its file the same
        tileTypeInfo faster = *findTileType("smelter");
        faster.recipes[0].seconds = 4;
        contentWriter::writeEntry(copy + "/industry.toml", "item", "smelter", contentWriter::itemText(faster), error);
        content::load(copy);
        check(findTileType("smelter")->recipes[0].seconds == 4.0 && findTileType("miningIntake")->recipes.size() == 2 && findTileType("recycler")->recipes.size() == 2,
            "the smelter's cycle changed to 4 s; the intake and recycler in the same file untouched");
    }

    std::cout << (failures == 0 ? "all passed" : std::to_string(failures) + " failed") << "\n";
    return failures == 0 ? 0 : 1;
}
