// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// the content editor (F7): the smelter in the form with its preview, then a material, then a new item
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <imgui-SFML.h>
#include <iostream>
#include "station.h"
#include "tileCatalogue.h"
#include "content.h"
#include "contentPanel.h"
#include "contentEditor.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "editor.png";
    const unsigned W = 1700, H = 1000;
    sf::RenderWindow window(sf::VideoMode(W, H), "editor render", sf::Style::None);
    window.setVisible(false);
    if (!ImGui::SFML::Init(window, false)) return 2;
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().Fonts->AddFontFromFileTTF("arial.ttf", 14.f);
    ImFont* panel = ImGui::GetIO().Fonts->AddFontFromFileTTF("arial.ttf", 19.f);
    if (!ImGui::SFML::UpdateFontTexture()) return 3;
    {   // the game's own style (main.cpp)
        ImGuiStyle& style = ImGui::GetStyle();
        style.WindowPadding = ImVec2(0, 0); style.WindowBorderSize = 0.f; style.FramePadding = ImVec2(0, 0); style.FrameBorderSize = 0.f;
        style.ItemSpacing = ImVec2(0, 0); style.ScrollbarSize = 14.f; style.ScrollbarRounding = 0.f; style.FrameRounding = 0.f;
        ImVec4* c = style.Colors;
        c[ImGuiCol_Button] = ImVec4(0, 0, 0, 1); c[ImGuiCol_Text] = ImVec4(1, 1, 1, 1); c[ImGuiCol_FrameBg] = ImVec4(0, 0, 0, 1); c[ImGuiCol_Border] = ImVec4(0, 0, 0, 1);
        c[ImGuiCol_ScrollbarBg] = ImVec4(0.96f, 0.96f, 0.96f, 1.f);
    }

    textureManager tm;
    content::load("content");
    content::loadArt(tm);
    station st(&tm);
    st.appendNewIsoLevel(6, 6, 64, "floor");
    contentPanel contentWindow;
    contentEditor editor("content");
    for (int pass = 0; pass < 8; pass++)
    {
        if (pass == 0) editor.editItem("smelter");
        if (pass == 1) editor.editMaterial("coolant");
        if (pass == 2) { editor.editItem("pump"); editor.setSectionsOpen(true); }
        if (pass == 3) { editor.editItem("generator"); editor.setSectionsOpen(true); }
        if (pass == 4) { editor.editItem("tank"); editor.setSectionsOpen(true); }
        if (pass == 5) { editor.editItem("recycler"); editor.setSectionsOpen(true); }
        if (pass == 6) editor.newItem();
        if (pass == 7) editor.editItem("cable");   // unsaved: it asks first
        for (int frame = 0; frame < 5; frame++)
        {
            ImGui::SFML::Update(window, sf::seconds(1.f / 60.f));
            editor.draw(st, tm, contentWindow, 1.25f, panel);
            window.clear(sf::Color(30, 30, 30));
            ImGui::SFML::Render(window);
            if (frame == 4)
            {
                sf::Texture capture;
                capture.create(W, H);
                capture.update(window);
                capture.copyToImage().saveToFile(out.substr(0, out.size() - 4) + "_" + std::to_string(pass) + ".png");
            }
            window.display();
        }
    }
    std::cout << "unsaved after opening the smelter? " << editor.hasUnsavedChanges() << "\n";
    ImGui::SFML::Shutdown();
    return 0;
}
