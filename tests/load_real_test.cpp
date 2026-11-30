// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
#include <iostream>
#include "gameManager.h"
int main() {
    textureManager tm;
    for (const char* key : { "empty", "floor", "wallUL", "wallUR", "wallLL", "wallLR", "light", "cable", "generator", "generator60", "heater" })
        tm.addTexture(key, "no_such_file.png");
    gameManager gm; station s(&tm);
    bool ok = gm.loadStationFromDisc(&s, SB_GAME_DIR "/Haxel_Port", &tm);
    std::cout << "RESULT loaded=" << ok << " levels=" << s.getLayerListSize() << "\n";
    for (int l = 0; l < s.getLayerListSize(); l++) {
        int stacked = 0, walls = 0, floors = 0, fixtures = 0;
        for (auto& t : s.getIsoLevel(l)->levelTiles) {
            auto objs = t.allObjects();
            if (objs.size() > 1) stacked++;
            for (auto* o : objs) { if (o->layer == tileLayer::wall) walls++; if (o->layer == tileLayer::floor) floors++; if (o->layer == tileLayer::fixture) fixtures++; }
        }
        std::cout << "RESULT level " << l << " tiles=" << s.getIsoLevel(l)->levelTiles.size() << " stacked=" << stacked << " walls=" << walls << " floors=" << floors << " fixtures=" << fixtures << "\n";
    }
    return 0;
}
