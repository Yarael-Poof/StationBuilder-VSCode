// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// the build menu at 1080p with the terminal look, and two checks of the text decoder: a text box scrolled (nothing
// should type in), then a new line added without scrolling (it should), then the build menu's tab row scrolled with the
// mouse wheel (its labels shouldn't type in). all in a hidden window, mouse events go to ImGui only
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <imgui-SFML.h>
#include <iostream>
#include <string>
#include "content.h"
#include "tileCatalogue.h"
#include "buildMenu.h"
#include "uiTheme.h"
#include "screenEffects.h"
#include "textDecode.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "menu.png";
    const float scale = argc > 2 ? std::stof(argv[2]) : 1.f;
    const unsigned W = argc > 3 ? unsigned(std::stoi(argv[3])) : unsigned(1920 * scale), H = unsigned(1080 * scale);   // a narrower window: the tabs don't all fit
    sf::RenderWindow window(sf::VideoMode(W, H), "menu render", sf::Style::None);
    window.setVisible(false);
    if (!ImGui::SFML::Init(window, false)) return 2;
    ImGui::GetIO().IniFilename = nullptr;
    ImFontConfig crisp;
    crisp.OversampleH = 1; crisp.OversampleV = 1; crisp.PixelSnapH = true;
    ImFont* normal = ImGui::GetIO().Fonts->AddFontFromFileTTF(uiTheme::fontFile, uiTheme::fontSize(1.f), &crisp);
    ImFont* panel = ImGui::GetIO().Fonts->AddFontFromFileTTF(uiTheme::fontFile, uiTheme::fontSize(scale), &crisp);
    if (!normal || !panel || !ImGui::SFML::UpdateFontTexture()) return 3;
    {
        ImGuiStyle& style = ImGui::GetStyle();
        style.WindowPadding = ImVec2(0, 0); style.WindowMinSize = ImVec2(1, 1); style.FramePadding = ImVec2(0, 0); style.ItemSpacing = ImVec2(0, 0);
        style.ScrollbarSize = 14.f;
    }
    uiTheme::apply();

    textureManager tm;
    content::load("content");
    content::loadArt(tm);
    buildMenu menu;
    menu.setScale(scale, panel);
    const std::string pick = argc > 4 ? argv[4] : "miningIntake";
    const float tabX = argc > 5 ? std::stof(argv[5]) : -1.f;   // click this x along the tab row at frame 20 (opens that tab)
    menu.select(pick);

    screenEffects screen;
    textDecode decoder;
    int shot = 0, frame = 0;
    float scrollY = 0.f;
    int worstScroll = 0, worstTabs = 0, flickerAfterAdd = 0, freshAfterAdd = 0;
    bool printedWidths = false;
    while (frame < 200)
    {
        ImGuiIO& io = ImGui::GetIO();
        // frames 150-175: the mouse over the build menu's tab row, the wheel turning (towards the later tabs)
        const ImVec2 tabRow(130.f + 200.f * scale, H - (218.f - 18.f) * scale);
        if (frame >= 150 && frame < 176)
        {
            io.AddMousePosEvent(tabRow.x, tabRow.y);
            if (frame % 5 == 0) io.AddMouseWheelEvent(0.f, -1.f);
        }
        else if (tabX >= 0.f && frame >= 18 && frame < 24)
        {
            io.AddMousePosEvent(tabX, tabRow.y);
            if (frame == 20) io.AddMouseButtonEvent(0, true);
            if (frame == 21) io.AddMouseButtonEvent(0, false);
        }
        else
            io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
        ImGui::SFML::Update(window, sf::milliseconds(16));
        window.clear(sf::Color(18, 18, 22));

        menu.draw(&tm);

        // a scrolling text box, like the content panel's
        ImGui::PushFont(panel);
        ImGui::SetNextWindowPos(ImVec2(W - 520.f * scale, 40.f * scale));
        ImGui::SetNextWindowSize(ImVec2(480.f * scale, 300.f * scale));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.f * scale, 8.f * scale));
        ImGui::Begin("scroll test", nullptr, ImGuiWindowFlags_NoSavedSettings);
        if (frame >= 110)
            ImGui::Text("a new line, added at frame 110");
        ImGui::BeginChild("text", ImVec2(0.f, 0.f), ImGuiChildFlags_Borders);
        if (frame >= 60 && frame < 90) { scrollY += 9.f * scale; ImGui::SetScrollY(scrollY); }
        for (int i = 0; i < 80; i++)
            ImGui::Text("line %02d: the quick brown fox jumps over the lazy dog", i);
        ImGui::EndChild();
        ImGui::End();
        ImGui::PopStyleVar();
        if (!printedWidths)
        {
            float total = 0.f;
            for (const char* t : { "Floors", "Walls", "Cables", "Risers", "Power", "Lights", "Heating", "Pipes", "Tanks", "Cooling", "Storage", "Tubes", "Industry", "Outside" })
                total += ImGui::CalcTextSize(t).x;
            std::cout << "tab label text total " << total << " px at scale " << scale << ", font " << panel->FontSize << " px" << std::endl;
            printedWidths = true;
        }
        ImGui::PopFont();

        ImGui::Render();
        decoder.apply(ImGui::GetDrawData(), 0.016f);
        const int moving = decoder.last.hidden + decoder.last.flickering;
        if (frame >= 61 && frame < 95) worstScroll = std::max(worstScroll, moving);
        if (frame >= 110 && frame < 140) { flickerAfterAdd = std::max(flickerAfterAdd, moving); freshAfterAdd += decoder.last.fresh; }
        if (frame >= 151 && frame < 195) worstTabs = std::max(worstTabs, moving);
        ImGui::SFML::Render(screen.begin(window));
        screen.present(window, scale);

        if ((shot == 0 && frame == 58) || (shot == 1 && frame == 199))
        {
            sf::Texture capture;
            capture.create(W, H);
            capture.update(window);
            capture.copyToImage().saveToFile(out.substr(0, out.size() - 4) + "_" + std::to_string(shot) + ".png");
            shot++;
        }
        window.display();
        sf::sleep(sf::milliseconds(15));
        frame++;
    }
    std::cout << "scrolling the text box: at most " << worstScroll << " characters typing in (want 0)" << std::endl;
    std::cout << "new line without scrolling: " << freshAfterAdd << " new, at most " << flickerAfterAdd << " typing in (want > 0)" << std::endl;
    std::cout << "scrolling the tab row: at most " << worstTabs << " characters typing in (want 0)" << std::endl;
    ImGui::SFML::Shutdown();
    return 0;
}
