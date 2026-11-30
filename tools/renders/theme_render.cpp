// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// the terminal look: the starting station with a smelter on a generator, its tile panel, the power view's key and the
// time controls, drawn with the theme, glow and scanlines. frames: during the power-on (curved), while a panel types
// itself in, settled, and plain (effects off) to compare
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <imgui-SFML.h>
#include <iostream>
#include "station.h"
#include "tileCatalogue.h"
#include "content.h"
#include "decks.h"
#include "electricalNetwork.h"
#include "powerView.h"
#include "tilePanel.h"
#include "lineArt.h"
#include "uiTheme.h"
#include "screenEffects.h"
#include "textDecode.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "theme.png";
    const bool orange = argc > 2 && std::string(argv[2]) == "orange";
    const unsigned W = 1600, H = 900;
    sf::RenderWindow window(sf::VideoMode(W, H), "theme render", sf::Style::None);
    window.setVisible(false);
    if (!ImGui::SFML::Init(window, false)) return 2;
    ImGui::GetIO().IniFilename = nullptr;
    ImFontConfig crisp;
    crisp.OversampleH = 1; crisp.OversampleV = 1; crisp.PixelSnapH = true;
    ImFont* normal = ImGui::GetIO().Fonts->AddFontFromFileTTF(uiTheme::fontFile, uiTheme::fontSize(1.f), &crisp);
    ImFont* panel = ImGui::GetIO().Fonts->AddFontFromFileTTF(uiTheme::fontFile, uiTheme::fontSize(1.f), &crisp);
    if (!normal || !panel || !ImGui::SFML::UpdateFontTexture()) return 3;
    {
        ImGuiStyle& style = ImGui::GetStyle();
        style.WindowPadding = ImVec2(0, 0); style.WindowMinSize = ImVec2(1, 1); style.FramePadding = ImVec2(0, 0); style.ItemSpacing = ImVec2(0, 0);
        style.ScrollbarSize = 14.f;
    }
    if (orange) uiTheme::setHue(uiTheme::hue::orange); else uiTheme::apply();

    textureManager tm;
    content::load("content");
    content::loadArt(tm);
    station st(&tm);
    decks::startingStation(st);
    isometricLevel& l = *st.getIsoLevel(0);
    auto put = [&](int x, int y, const char* key, const std::string& settings = "") { l.addObjectToTile(sf::Vector2f(float(x), float(y)), key, settings); };
    put(21, 23, "smelter");
    put(22, 22, "cable"); put(23, 22, "cable"); put(23, 22, "generator");
    put(26, 25, "crate"); put(19, 21, "light"); put(19, 21, "cable"); put(19, 22, "cable"); put(20, 22, "cable"); put(21, 22, "cable");
    lineArt::update(st, tm);
    electricalNetwork power(st);
    for (int i = 0; i < 5; i++) power.tick(0.1);

    sf::View view = window.getDefaultView();
    view.setCenter(l.tileCentreWorld(sf::Vector2f(24.f, 24.f)) + sf::Vector2f(120.f, 20.f));
    window.setView(view);
    tilePanel selection;
    screenEffects screen;
    textDecode decoder;
    sf::Clock clock;
    int shot = 0;
    // frame times (ms since start) to capture, and what is on screen
    const int captures[] = { 250, 1900 };
    int frame = 0, opened = -1;
    while (shot < 5)
    {
        const float t = clock.getElapsedTime().asSeconds() * 1000.f;
        if (t >= 1950.f && !selection.hasSelection())
        {
            selection.select(0, sf::Vector2i(22, 24));   // the tile panel opens: it types itself in
            opened = frame;
        }
        const bool plain = shot == 4;
        ImGui::SFML::Update(window, sf::milliseconds(16));
        st.highlightAllTiles(sf::Color::White);
        window.clear(sf::Color(18, 18, 22));
        st.drawLayer(window, 0);
        const float bottom = powerView::drawLegend(power, 10.f, 1.f, panel);
        selection.draw(st, power, nullptr, nullptr, bottom + 8.f, 1.f, panel);
        if (!plain)
        {
            ImGui::Render();
            decoder.apply(ImGui::GetDrawData(), 0.016f);
            if (t > 1850.f && t < 2300.f)
                std::cout << int(t) << " ms: " << decoder.last.glyphs << " glyphs, " << decoder.last.fresh << " new, " << decoder.last.hidden << " hidden, "
                    << decoder.last.flickering << " flickering" << std::endl;
            ImGui::SFML::Render(screen.begin(window));
            screen.present(window, 1.f);
        }
        else
            ImGui::SFML::Render(window);
        const bool due = shot < 2 ? t >= float(captures[shot]) : shot == 2 ? opened >= 0 && frame == opened + 6 :
            shot == 3 ? opened >= 0 && frame == opened + 14 : opened >= 0 && frame >= opened + 60;
        if (due)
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
    ImGui::SFML::Shutdown();
    return 0;
}
