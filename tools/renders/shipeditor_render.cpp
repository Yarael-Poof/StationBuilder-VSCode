// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// the content editor's Ship section: the main engine (fuelled) and the electric drive, every section open and the form
// scrolled to the bottom where the Ship section is. 1920 x 1080, VT323, the theme (no effects, for reading)
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <imgui-SFML.h>
#include <iostream>
#include "station.h"
#include "tileCatalogue.h"
#include "content.h"
#include "contentPanel.h"
#include "contentEditor.h"
#include "uiTheme.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "shipeditor.png";
    const unsigned W = 1920, H = 1080;
    sf::RenderWindow window(sf::VideoMode(W, H), "ship editor render", sf::Style::None);
    window.setVisible(false);
    if (!ImGui::SFML::Init(window, false)) return 2;
    ImGui::GetIO().IniFilename = nullptr;
    ImFontConfig crisp;
    crisp.OversampleH = 1; crisp.OversampleV = 1; crisp.PixelSnapH = true;
    ImGui::GetIO().Fonts->AddFontFromFileTTF(uiTheme::fontFile, uiTheme::fontSize(1.f), &crisp, ImGui::GetIO().Fonts->GetGlyphRangesDefault());
    ImFont* panel = ImGui::GetIO().Fonts->AddFontFromFileTTF(uiTheme::fontFile, uiTheme::fontSize(1.f), &crisp, ImGui::GetIO().Fonts->GetGlyphRangesDefault());
    if (!ImGui::SFML::UpdateFontTexture()) return 3;
    {
        ImGuiStyle& style = ImGui::GetStyle();
        style.WindowPadding = ImVec2(0, 0); style.WindowMinSize = ImVec2(1, 1); style.FramePadding = ImVec2(0, 0); style.ItemSpacing = ImVec2(0, 0);
        style.ScrollbarSize = 14.f;
    }
    uiTheme::apply();

    textureManager tm;
    content::load("content");
    content::loadArt(tm);
    station st(&tm);
    st.appendNewIsoLevel(6, 6, 64, "floor");
    contentPanel contentWindow;
    contentEditor editor("content");
    const char* items[2] = { "mainEngine", "electricDrive" };
    for (int pass = 0; pass < 2; pass++)
    {
        editor.editItem(items[pass]);
        editor.setSectionsOpen(true);
        for (int frame = 0; frame < 30; frame++)
        {
            ImGuiIO& io = ImGui::GetIO();
            io.AddMousePosEvent(900.f, 600.f);    // over the form
            if (frame > 2 && frame < 20) io.AddMouseWheelEvent(0.f, -6.f);
            ImGui::SFML::Update(window, sf::seconds(1.f / 60.f));
            editor.draw(st, tm, contentWindow, 1.f, panel);
            window.clear(sf::Color(12, 10, 8));
            ImGui::SFML::Render(window);
            if (frame == 29)
            {
                sf::Texture capture;
                capture.create(W, H);
                capture.update(window);
                capture.copyToImage().saveToFile(out.substr(0, out.size() - 4) + "_" + std::to_string(pass) + ".png");
            }
            window.display();
        }
    }
    ImGui::SFML::Shutdown();
    return 0;
}
