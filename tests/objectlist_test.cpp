// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// the object list in the top right (objectList.h): what is in each tab and in what order, a click and a double click on a
// row; and what the details box is of (navView.h) after each
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <algorithm>
#include <filesystem>
#include <iostream>
#include "content.h"
#include "decks.h"
#include "localMap.h"
#include "navView.h"
#include "objectList.h"
#include "world.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}
static bool has(const std::vector<int>& _rows, int _body) { return std::find(_rows.begin(), _rows.end(), _body) != _rows.end(); }

int main()
{
    std::filesystem::current_path(SB_GAME_DIR);
    textureManager tm;
    content::load("content");
    content::loadArt(tm);
    simulationManager sim;
    world w(tm, sim);
    vessel& home = w.add("Test_Port", false);
    decks::startingStation(home.layout);
    const int station = w.numberOf(home);
    const int rock = w.numberOf(w.addAsteroid(0, 7));
    const int near = w.numberOf(w.newShip());
    const int far = w.numberOf(w.newShip());
    const int other = w.addTestRegion(99);
    w.at(far).region = other;
    w.updateActive();
    using tab = objectList::tab;

    // ---- the tabs ----
    const std::vector<int> here = objectList::rowsOf(w, tab::here);
    check(has(here, station) && has(here, rock) && has(here, near) && !has(here, far), "Here: what is in this region, and nothing else");
    check(!here.empty() && here.front() == surroundingsOf::body(w), "the body the player is on comes first");
    const std::vector<int> ships = objectList::rowsOf(w, tab::ships);
    check(ships == std::vector<int>({ near, far }), "Ships: all of the player's, those here first");
    check(objectList::rowsOf(w, tab::stations) == std::vector<int>({ station }), "Stations: the station");
    const std::vector<int> rocks = objectList::rowsOf(w, tab::asteroids);
    check(has(rocks, rock) && !has(rocks, station) && !has(rocks, near), "Asteroids: only them");

    // ---- clicks on the rows ----
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(1920.f, 1080.f);
    io.IniFilename = nullptr;
    io.DeltaTime = 1.f / 60.f;
    unsigned char* pixels = nullptr;
    int wide = 0, high = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &wide, &high);
    objectList list;
    navMap nav;
    auto frame = [&](bool _down, float _y) {
        io.AddMousePosEvent(1700.f, _y);
        io.AddMouseButtonEvent(0, _down);
        ImGui::NewFrame();
        const objectList::result done = list.draw(w, 60.f, 400.f, 1.f, nullptr, -1, -1);
        ImGui::Render();
        return done;
    };
    // rows are found by clicking down the list, from under the tabs
    auto press = [&](float _y) {
        objectList::result all;
        for (bool down : { false, false, true, true, false, false })
        {
            const objectList::result r = frame(down, _y);
            all.picked = std::max(all.picked, r.picked);
            all.opened = std::max(all.opened, r.opened);
            all.pickedRegion = std::max(all.pickedRegion, r.pickedRegion);
            all.openedRegion = std::max(all.openedRegion, r.openedRegion);
        }
        return all;
    };
    auto wait = [&]() { for (int i = 0; i < 60; i++) frame(false, 700.f); };
    list.show(tab::ships);
    wait();
    float farRow = -1.f;
    for (float y = 92.f; y < 200.f && farRow < 0.f; y += 6.f)
    {
        if (press(y).picked == far)
            farRow = y;
        wait();
    }
    check(farRow > 0.f, "a click picks the ship in the other region");
    objectList::result first = press(farRow), second = press(farRow);
    check(first.picked == far && first.opened == -1, "one click only picks");
    check(second.opened == far, "a double click opens");
    wait();
    list.show(tab::systems);
    wait();
    float regionRow = -1.f;
    for (float y = 92.f; y < 260.f && regionRow < 0.f; y += 6.f)
    {
        if (press(y).pickedRegion == other)
            regionRow = y;
        wait();
    }
    check(regionRow > 0.f, "Systems: a click picks a region");
    press(regionRow);
    check(press(regionRow).openedRegion == other, "a double click opens it");

    // ---- what the details are of ----
    nav.opened(w, false);
    check(nav.pickedBody(w) == w.viewedNumber() && nav.pickedRegion(w) == -1, "the map opens on the body on screen");
    nav.pick(w, rock);
    check(nav.pickedBody(w) == rock, "a pick here");
    nav.pick(w, far);
    check(nav.pickedBody(w) == far && nav.picked == rock, "a pick in another region leaves the map's own as it was");
    nav.pickRegion(w, other);
    check(nav.pickedRegion(w) == other && nav.pickedBody(w) == -1, "a region instead");
    nav.shut();
    nav.showBody(w, far);
    check(nav.takeWantMap() && nav.sector && nav.pickedBody(w) == far, "shown with the map closed: it asks for the map, at the sector");
    check(!nav.takeWantMap(), "once");
    nav.opened(w, true);
    check(nav.pickedBody(w) == far, "opened for it, it stays picked");
    nav.showBody(w, near);
    check(!nav.sector && nav.picked == near && !nav.takeWantMap(), "one here: back to the nav map, already open");
    ImGui::DestroyContext();

    std::cout << (failures ? std::to_string(failures) + " FAILED" : std::string("all passed")) << "\n";
    return failures ? 1 : 0;
}
