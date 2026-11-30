// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// blueprints: the menu with the examples while placing one (its ghost under the mouse), then a drag selection with its note
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <imgui-SFML.h>
#include <iostream>
#include "station.h"
#include "tileCatalogue.h"
#include "content.h"
#include "blueprintTool.h"
#include "lineArt.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "blueprints.png";
    const unsigned W = 1700, H = 1000;
    sf::RenderWindow window(sf::VideoMode(W, H), "blueprint render", sf::Style::None);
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
    st.appendNewIsoLevel(16, 12, 64);
    isometricLevel* l = st.getIsoLevel(0);
    std::vector<std::string> problems;
    const std::vector<blueprint> library = blueprints::loadAll("blueprints", problems);
    for (const std::string& p : problems) std::cout << "problem: " << p << "\n";
    const blueprint* ice = nullptr;
    const blueprint* iron = nullptr;
    for (const blueprint& b : library) { if (b.name == "Ice to water") ice = &b; if (b.name == "Iron smelting line") iron = &b; }
    if (!ice || !iron) { std::cout << "examples missing\n"; return 4; }
    // something already there: the ice line, so the ghost can show where it is blocked
    blueprints::paste(*l, *ice, sf::Vector2i(2, 2));
    lineArt::update(st, tm);

    blueprintTool tool("blueprints");
    sf::View view = window.getDefaultView();
    view.setCenter(l->tileCentreWorld(sf::Vector2f(7.f, 6.f)) + sf::Vector2f(-200.f, 0.f));
    view.zoom(0.75f);
    window.setView(view);
    for (int pass = 0; pass < 3; pass++)
    {
        sf::Vector2i hovered(9, 7);
        if (pass == 0) { tool.togglePanel(); tool.startPlacing(*iron); }
        if (pass == 1) { tool.turn(); hovered = sf::Vector2i(5, 4); }   // turned, over the ice line: partly blocked
        if (pass == 2)
        {
            tool.togglePanel();
            tool.startSelecting();
            tool.update(st, sf::Vector2i(2, 2), true, true, true, false);
            tool.update(st, sf::Vector2i(9, 4), true, false, false, false);
            hovered = sf::Vector2i(9, 4);
        }
        for (int frame = 0; frame < 4; frame++)
        {
            ImGui::SFML::Update(window, sf::seconds(1.f / 60.f));
            st.highlightAllTiles(sf::Color::White);
            tool.highlight(st, hovered, true);
            tool.drawPanels(st, tm, 1.2f, panel);
            window.clear(sf::Color(20, 20, 24));
            st.drawLayer(window, 0);
            tool.drawGhost(window, st, tm, hovered, true);
            ImGui::SFML::Render(window);
            if (frame == 3)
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
