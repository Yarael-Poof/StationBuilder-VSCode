#pragma once
// the first smelter (iron ore -> iron + slag; tests/content/old_smelter.toml) for the suites that test machines with it,
// so they don't depend on how the game's own smelter is now. nothing in the game's folder is touched
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include "content.h"
#include "contentWriter.h"

namespace oldSmelter
{
    // its content file's text
    inline std::string text()
    {
        std::ifstream in(SB_GAME_DIR "/../tests/content/old_smelter.toml");
        std::stringstream buffer;
        buffer << in.rdbuf();
        return buffer.str();
    }
    // loads a copy of the game's content (made in _folder, in the build tree) with the old smelter in place of its own
    inline bool load(const std::string& _folder)
    {
        namespace fs = std::filesystem;
        fs::remove_all(_folder);
        fs::create_directories(_folder);
        for (const fs::directory_entry& entry : fs::directory_iterator(SB_GAME_DIR "/content"))
            if (entry.path().extension() == ".toml")
                fs::copy_file(entry.path(), _folder + "/" + entry.path().filename().string());
        std::string error;
        const bool written = !text().empty() && contentWriter::writeEntry(_folder + "/industry.toml", "item", "smelter", text(), error);
        const bool loaded = written && content::load(_folder).errors() == 0;
        if (!loaded)
            std::cout << "(the old smelter didn't load: " << error << ")\n";
        return loaded;
    }
}
