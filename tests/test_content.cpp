// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// linked into every harness test: loads the game's content files before main() runs, since the catalogue is no
// longer compiled in (it comes from StationBuilder/content/*.toml)
#include "content.h"
#include <iostream>

namespace
{
    struct contentLoader
    {
        contentLoader()
        {
            const content::report& report = content::load(SB_GAME_DIR "/content");
            if (report.errors() > 0)
                std::cout << "FAIL the game's content files have " << report.errors() << " errors\n";
        }
    } loadedFirst;
}
