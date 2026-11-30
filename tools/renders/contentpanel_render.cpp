// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// the Content panel (F6) on the README's example item, with a warning from a typo, the reload notice, and the build
// menu with the example in its Heating tab
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <imgui-SFML.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include "station.h"
#include "tileCatalogue.h"
#include "content.h"
#include "contentPanel.h"
#include "buildMenu.h"

int main(int argc, char** argv)
{
    namespace fs = std::filesystem;
    const std::string out = argc > 1 ? argv[1] : "content_panel.png";
    const std::string folder = argc > 2 ? argv[2] : "content_render";
    // the game's content plus the README's example (with a typo, to show a warning)
    fs::remove_all(folder);
    fs::copy("content", folder, fs::copy_options::recursive);
    std::ofstream(folder + "/mine.toml") <<
        "[item.bigHeater]\nname = \"Big heater\"\ntab = \"Heating\"\nart = \"tiles/heater.png\"\nelectrical.load = { watts = 5000 }\n"
        "thermal = { mass = 3000 }\ncolour = \"red\"\nsettings = [\n    { key = \"on\", label = \"Running\", toggle = true, default = true },\n"
        "    { key = \"t\", label = \"Thermostat\", default = 18, min = 5, max = 40, step = 1, unit = \"\xC2\xB0" "C\" },\n]\n";

    const unsigned W = 1600, H = 1000;
    sf::RenderWindow window(sf::VideoMode(W, H), "content render", sf::Style::None);
    window.setVisible(false);
    if (!ImGui::SFML::Init(window, false)) return 2;
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().Fonts->AddFontFromFileTTF("arial.ttf", 14.f);
    ImFont* panel = ImGui::GetIO().Fonts->AddFontFromFileTTF("arial.ttf", 21.f);
    if (!ImGui::SFML::UpdateFontTexture()) return 3;

    textureManager tm;
    const content::report& report = content::load(folder);
    content::loadArt(tm);
    std::cout << report.items << " items, " << report.errors() << " errors, " << report.warnings() << " warnings\n";

    station st(&tm);
    st.appendNewIsoLevel(8, 6, 64, "floor");
    st.getIsoLevel(0)->addObjectToTile(sf::Vector2f(3, 3), "bigHeater");

    contentPanel contentWindow;
    contentWindow.showItem("bigHeater");
    buildMenu menu; menu.select("bigHeater"); menu.setScale(1.5f, panel);

    sf::View view = window.getDefaultView();
    view.setCenter(st.getIsoLevel(0)->tileCentreWorld(sf::Vector2f(4.f, 3.f)) + sf::Vector2f(-150.f, 0.f));
    view.zoom(0.8f);
    window.setView(view);
    for (int frame = 0; frame < 4; frame++)
    {
        ImGui::SFML::Update(window, sf::seconds(1.f / 60.f));
        if (frame == 0)
            contentWindow.notice(content::summaryLine(report), false);
        menu.draw(&tm);
        contentWindow.draw(&tm, 1.5f, panel);
        window.clear(sf::Color::Black);
        st.drawLayer(window, 0);
        ImGui::SFML::Render(window);
        if (frame == 3)
        {
            sf::Texture capture;
            capture.create(W, H);
            capture.update(window);
            capture.copyToImage().saveToFile(out);
        }
        window.display();
    }
    ImGui::SFML::Shutdown();
    fs::remove_all(folder);
    return 0;
}
