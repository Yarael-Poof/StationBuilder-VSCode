// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// ships on screen: the nav map with two ships (one flying to a target, one in manual), its panel; a ship's deck from
// inside; and a ship from outside. hidden window, 1920 x 1080, the game's theme and effects
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <imgui-SFML.h>
#include <iostream>
#include "content.h"
#include "decks.h"
#include "world.h"
#include "navView.h"
#include "exteriorView.h"
#include "lineArt.h"
#include "uiTheme.h"
#include "screenEffects.h"
#include "textDecode.h"

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "ships.png";
    const unsigned W = 1920, H = 1080;
    sf::RenderWindow window(sf::VideoMode(W, H), "ship render", sf::Style::None);
    window.setVisible(false);
    if (!ImGui::SFML::Init(window, false)) return 2;
    ImGui::GetIO().IniFilename = nullptr;
    ImFontConfig crisp;
    crisp.OversampleH = 1; crisp.OversampleV = 1; crisp.PixelSnapH = true;
    ImFont* normal = ImGui::GetIO().Fonts->AddFontFromFileTTF(uiTheme::fontFile, uiTheme::fontSize(1.f), &crisp, ImGui::GetIO().Fonts->GetGlyphRangesDefault());
    ImFont* panel = ImGui::GetIO().Fonts->AddFontFromFileTTF(uiTheme::fontFile, uiTheme::fontSize(1.f), &crisp, ImGui::GetIO().Fonts->GetGlyphRangesDefault());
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
    simulationManager sim;
    world w(tm, sim);
    vessel& home = w.add("Haxel_Port", false);
    decks::startingStation(home.layout);
    {
        // a jetty, and a propellant depot piped to it
        isometricLevel& d0 = *home.layout.getIsoLevel(0);
        auto put = [&](int x, int y, const char* k, const std::string& s = "") { if (!d0.addObjectToTile(sf::Vector2f(float(x), float(y)), k, s)) std::cout << "refused " << k << "\n"; };
        put(31, 24, "dockingJetty");
        for (const sf::Vector2i at : { sf::Vector2i(30, 22), sf::Vector2i(30, 23), sf::Vector2i(31, 22), sf::Vector2i(32, 22), sf::Vector2i(31, 23), sf::Vector2i(32, 23) })
            put(at.x, at.y, "frame");
        put(30, 22, "pipe"); put(30, 23, "pipe"); put(31, 22, "propellantTank");
    }
    vessel& one = w.newShip();
    vessel& two = w.newShip();
    vessel& three = w.newShip();
    for (int i = 0; i < 10; i++) sim.step();
    // Ship 3 docks (put by the dock, square, then docked by hand) and takes on fuel
    {
        std::string why;
        w.startDocking(three, w.docksOf(home)[0], &why);
        three.flight.position = three.flight.berth;
        three.flight.heading = three.flight.berthHeading;
        three.flight.velocity = vec2(0.0, 0.0);
        if (!w.dockNow(three, w.docksOf(home)[0], &why)) std::cout << "dock now: " << why << "\n";
        w.linkOf(three)->cargo = 1;
        w.linkOf(three)->liquid = 1;
    }
    one.flight.goTo(one.flight.position + vec2(260.0, -180.0));
    two.flight.setManual(true);
    two.flight.controls.thrust = 1.0;
    two.flight.controls.turn = 0.4;
    for (int i = 0; i < 160; i++) sim.step();   // 16 s in
    two.flight.controls = manualControls();
    std::cout << one.name << ": " << one.flight.status().state << ", " << std::sqrt(one.flight.velocity.x * one.flight.velocity.x + one.flight.velocity.y * one.flight.velocity.y) << " m/s\n";
    std::cout << two.name << ": " << two.flight.status().state << "\n";
    for (int i = 0; i < w.count(); i++) lineArt::update(w.at(i).layout, tm);

    screenEffects screen;
    textDecode decoder;
    navMap nav;
    nav.picked = 3;
    for (int shot = 0; shot < 3; shot++)
    {
        sf::View camera = window.getDefaultView();
        if (shot == 1 || shot == 2)
        {
            // the station round its jetty, the docked ship beside it
            camera.setCenter(home.layout.getIsoLevel(0)->tileCentreWorld(sf::Vector2f(36.f, 26.f)));
            camera.zoom(shot == 1 ? 0.75f : 0.85f);
        }
        window.setView(camera);
        const int frames = shot == 0 ? 120 : 40;
        for (int frame = 0; frame < frames; frame++)
        {
            ImGui::SFML::Update(window, sf::milliseconds(16));
            window.clear(sf::Color::Black);
            if (shot == 0)
            {
                nav.draw(w, 1.f, panel);
                nav.drawPanel(w, 90.f, 1.f, panel);
            }
            else if (shot == 1)
            {
                home.layout.highlightAllTiles(sf::Color::White);
                const std::vector<besideVessel> beside = w.beside(home);
                home.layout.drawLayer(window, 0);
                for (const besideVessel& b : beside)
                {
                    isometricLevel* theirs = b.other->layout.getIsoLevel(0.f);
                    sf::RenderStates moved;
                    moved.transform.translate(home.layout.getIsoLevel(0.f)->tileCentreWorld(sf::Vector2f(float(1 + b.offset.x), float(1 + b.offset.y))) -
                        theirs->tileCentreWorld(sf::Vector2f(1.f, 1.f)));
                    b.other->layout.highlightAllTiles(sf::Color::White);
                    theirs->drawBuilt(window, moved);
                }
                decks::drawGuides(window, home.layout, false);
            }
            else
            {
                home.layout.highlightAllTiles(sf::Color::White);
                std::vector<gridDeck> together;
                for (const lighting::deck& d : exteriorView::toDraw(home, 0, exteriorView::stackOf(home, 0, w.beside(home), true, true), true, true))
                    together.push_back({ d.level, d.offset, d.moved, d.builtOnly, nullptr, d.ground });
                drawDecksTogether(window, together);
                exteriorView::drawLegend(home.layout, nullptr, 90.f, 1.f, panel);
            }
            ImGui::Render();
            decoder.apply(ImGui::GetDrawData(), 0.016f);
            ImGui::SFML::Render(screen.begin(window));
            screen.present(window, 1.f);
            if (frame == frames - 1)
            {
                sf::Texture capture;
                capture.create(W, H);
                capture.update(window);
                capture.copyToImage().saveToFile(out.substr(0, out.size() - 4) + "_" + std::to_string(shot) + ".png");
            }
            window.display();
            sf::sleep(sf::milliseconds(15));
        }
    }
    ImGui::SFML::Shutdown();
    return 0;
}
