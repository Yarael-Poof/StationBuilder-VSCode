#pragma once
// containers, tanks and tubes with fixed sizes and speeds, for the suites that check sums done with them: the game's own
// can then be rebalanced in its content files without touching the tests. nothing in the game's folder is changed
#include <filesystem>
#include <iostream>
#include <string>
#include "content.h"
#include "contentWriter.h"
#include "tileCatalogue.h"

namespace fixedSizes
{
    // writes them into a folder of content files, in place of what is there (the catalogue as loaded gives the rest)
    inline bool write(const std::string& _folder)
    {
        namespace fs = std::filesystem;
        bool ok = true;
        auto change = [&](const char* _key, auto _how) {
            const tileTypeInfo* now = findTileType(_key);
            if (!now) { ok = false; return; }
            tileTypeInfo type = *now;
            _how(type);
            const std::string place = type.origin.substr(0, type.origin.rfind(" ["));
            const std::string file = fs::path(place.substr(0, place.rfind(':'))).filename().string();
            std::string error;
            if (!contentWriter::writeEntry(_folder + "/" + file, "item", _key, contentWriter::itemText(type), error))
            {
                std::cout << "(" << _key << ": " << error << ")\n";
                ok = false;
            }
        };
        auto store = [&](const char* _key, double _litres, double _kg) {
            change(_key, [&](tileTypeInfo& _t) { _t.storage.litres = _litres; _t.storage.kg = _kg; });
        };
        auto tank = [&](const char* _key, double _litres) {
            change(_key, [&](tileTypeInfo& _t) {
                const std::string liquid = _t.fluid.liquid;
                _t.fluid = fluid::tank(_litres, 5.0);
                _t.fluid.liquid = liquid;
            });
        };
        store("crate", 1000, 2000);
        store("cargoContainer", 12000, 20000);
        tank("tank", 1000);
        tank("coolantTank", 1000);
        tank("largeTank", 8000);
        change("tube", [](tileTypeInfo& _t) { _t.items.rate = 2.0; });
        change("riserTube", [](tileTypeInfo& _t) { _t.items.rate = 2.0; });
        return ok;
    }
    // loads a copy of the game's content (made in _folder, in the build tree) with them
    inline bool load(const std::string& _folder)
    {
        namespace fs = std::filesystem;
        fs::remove_all(_folder);
        fs::create_directories(_folder);
        for (const fs::directory_entry& entry : fs::directory_iterator(SB_GAME_DIR "/content"))
            if (entry.path().extension() == ".toml")
                fs::copy_file(entry.path(), _folder + "/" + entry.path().filename().string());
        const bool ok = write(_folder) && content::load(_folder).errors() == 0;
        if (!ok) std::cout << "(the fixed sizes didn't load)\n";
        return ok;
    }
}
