#include <SFML/Graphics.hpp>
#define IMGUI_DEFINE_MATH_OPERATORS
#include <imgui.h>
#include <imgui-SFML.h>
#include "isometricLevel.h"
#include "textureManager.h"
#include "gameManager.h"
#include "station.h"
#include "buildMenu.h"
#include "tileCatalogue.h"
#include "simulation.h"
#include "tileNetwork.h"
#include "networkOverlay.h"
#include "electricalNetwork.h"
#include "powerView.h"
#include "tilePanel.h"
#include "thermalNetwork.h"
#include "thermalView.h"
#include "fluidNetwork.h"
#include "fluidView.h"
#include "logistics.h"
#include "logisticsView.h"
#include "processing.h"
#include "blueprintTool.h"
#include "decks.h"
#include "exteriorView.h"
#include "padMenu.h"
#include "uiTheme.h"
#include "screenEffects.h"
#include "textDecode.h"
#include "lineArt.h"
#include "content.h"
#include "contentPanel.h"
#include "contentEditor.h"
#include "world.h"
#include "navView.h"
#include "shipView.h"
#include "surroundings.h"
#include "planetView.h"
#include "helm.h"
#include "controller.h"
#include "controllerGlyphs.h"
#include "guide.h"
#include "localMap.h"
#include "objectList.h"
#include "turning.h"
#include "lighting.h"
#include "player.h"
#include "terrain.h"
#include "inventoryView.h"
#include "fps.h"
#include <iostream>
#include <cstdio>
#include <cmath>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <random>


const float zoomAmount{ 1.1f };
sf::Vector2f oldPos;
bool moving = false;

void zoomViewAt(sf::Vector2i pixel, sf::RenderWindow& window, float zoom)
{
    const sf::Vector2f beforeCoord{ window.mapPixelToCoords(pixel) };
    sf::View view{ window.getView() };
    view.zoom(zoom);
    window.setView(view);
    const sf::Vector2f afterCoord{ window.mapPixelToCoords(pixel) };
    const sf::Vector2f offsetCoords{ beforeCoord - afterCoord };
    view.move(offsetCoords);
    window.setView(view);

}
template <typename T>
std::string to_string_with_precision(const T a_value, const int n = 6)
{
    std::ostringstream out;
    out.precision(n);
    out << std::fixed << a_value;
    return out.str();
}

//----------------------------------------------------------------------------------------
// GUI (Dear ImGui). Recreates the layout that used to live in gui/stationGUI.txt (TGUI):
// a column of 48x48 icon buttons on the left, black labels beside them. The build panel
// along the bottom lives in buildMenu.cpp.
//----------------------------------------------------------------------------------------
namespace gui
{
    const ImU32 black = IM_COL32(0, 0, 0, 255);
    const ImU32 white = IM_COL32(255, 255, 255, 255);
    const ImVec4 blackV = ImVec4(0.f, 0.f, 0.f, 1.f);
    const ImVec4 whiteV = ImVec4(1.f, 1.f, 1.f, 1.f);
    const ImVec4 grey40 = ImVec4(0x40 / 255.f, 0x40 / 255.f, 0x40 / 255.f, 1.f);   // #404040
    const ImVec4 grey66 = ImVec4(0x66 / 255.f, 0x66 / 255.f, 0x66 / 255.f, 1.f);   // #666666

    // Each interactive widget lives in its own tiny borderless window, so ImGui only
    // claims the mouse when the cursor is actually over a widget (not the empty
    // space between them), letting clicks/zoom/drag reach the level everywhere else.
    const ImGuiWindowFlags overlayFlags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | padMenu::windowFlags() |
        ImGuiWindowFlags_AlwaysAutoResize;

    // the terminal look (uiTheme.h), with the old layout's spacing: no padding or spacing by default (the icon column
    // and labels are placed exactly), each panel setting its own
    void applyStyle()
    {
        ImGuiStyle& style = ImGui::GetStyle();
        style.WindowPadding = ImVec2(0, 0);
        style.WindowMinSize = ImVec2(1, 1);
        style.FramePadding = ImVec2(0, 0);
        style.ItemSpacing = ImVec2(0, 0);
        style.ScrollbarSize = 14.f;
        uiTheme::apply();
    }

    // an icon in the theme's hue on its button (the icons are drawn white)
    sf::Color iconTint()
    {
        const ImVec4 c = uiTheme::text();
        return sf::Color(sf::Uint8(c.x * 255.f), sf::Uint8(c.y * 255.f), sf::Uint8(c.z * 255.f));
    }

    // TGUI BitmapButton equivalent: 48x48 image button at a fixed screen position.
    bool iconButton(const char* id, const sf::Texture& icon, ImVec2 pos)
    {
        ImGui::SetNextWindowPos(pos);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
        ImGui::Begin(id, nullptr, overlayFlags);
        bool clicked = ImGui::ImageButton(id, icon, sf::Vector2f(48.f, 48.f), sf::Color::Transparent, iconTint());
        ImGui::End();
        ImGui::PopStyleVar();
        return clicked;
    }

    // 48x48 icon button that stays lit while its mode is on. returns true when clicked.
    bool iconToggle(const char* id, const sf::Texture& icon, ImVec2 pos, bool on)
    {
        ImGui::SetNextWindowPos(pos);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
        ImGui::Begin(id, nullptr, overlayFlags);
        if (on)
            ImGui::PushStyleColor(ImGuiCol_Button, uiTheme::fillActive());
        bool clicked = ImGui::ImageButton(id, icon, sf::Vector2f(48.f, 48.f), sf::Color::Transparent, iconTint());
        if (on)
            ImGui::PopStyleColor();
        ImGui::End();
        ImGui::PopStyleVar();
        return clicked;
    }

    // 48x48 text button that toggles a flag; stays lit while on.
    bool toggleButton(const char* id, const char* text, ImVec2 pos, bool& on)
    {
        ImGui::SetNextWindowPos(pos);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
        ImGui::Begin(id, nullptr, overlayFlags);
        if (on)
            ImGui::PushStyleColor(ImGuiCol_Button, uiTheme::fillActive());
        bool clicked = ImGui::Button(text, ImVec2(48.f, 48.f));
        if (on)
            ImGui::PopStyleColor();
        ImGui::End();
        ImGui::PopStyleVar();
        if (clicked)
            on = !on;
        return clicked;
    }

    // TGUI Label equivalent: non-interactive text on a panel-coloured box at a fixed screen position.
    void label(ImVec2 pos, ImVec2 size, const std::string& text, bool centred = false)
    {
        ImDrawList* dl = ImGui::GetForegroundDrawList();
        const ImVec2 max = pos + size;
        dl->AddRectFilled(pos, max, uiTheme::u32(uiTheme::panel()));
        dl->AddRect(pos, max, uiTheme::u32(uiTheme::faint()));
        const ImVec2 textSize = ImGui::CalcTextSize(text.c_str());
        const float x = centred ? pos.x + (size.x - textSize.x) * 0.5f : pos.x + 3.f;
        const float y = pos.y + (size.y - textSize.y) * 0.5f;
        dl->PushClipRect(pos, max, true);
        dl->AddText(ImVec2(x, y), uiTheme::u32(uiTheme::text()), text.c_str());
        dl->PopClipRect();
    }

    sf::Texture loadIcon(const std::string& path)
    {
        sf::Texture texture;
        if (!texture.loadFromFile(path))
            std::cout << "[GUI] Cannot load icon " << path << std::endl;
        texture.setSmooth(true);
        return texture;
    }

    // The build panel and the time controls can be drawn bigger than the rest of the GUI (for 4K screens).
    // ImGui fonts are bitmaps, so rather than stretching the 14 px font, a second copy is rasterised at
    // the panel size; changing the scale reloads both.
    const float guiBaseFontSize = uiTheme::baseFontSize;
    const float minPanelScale = 1.f;
    const float maxPanelScale = 3.f;
    const float panelScaleStep = 0.25f;

    struct guiFonts
    {
        ImFont* normal = nullptr;   // everything else
        ImFont* panel = nullptr;    // build panel and time controls
    };

    // call outside a frame (before ImGui::SFML::Update), never between Update and Render
    bool loadFonts(guiFonts& fonts, float panelScale)
    {
        ImGuiIO& io = ImGui::GetIO();
        io.Fonts->Clear();
        // VT323, a terminal font: crisp at whole pixel sizes, so no oversampling. the degree sign is in Latin-1
        ImFontConfig crisp;
        crisp.OversampleH = 1;
        crisp.OversampleV = 1;
        crisp.PixelSnapH = true;
        fonts.normal = io.Fonts->AddFontFromFileTTF(uiTheme::fontFile, uiTheme::fontSize(1.f), &crisp, io.Fonts->GetGlyphRangesDefault());   // the first font added is the default
        if (!fonts.normal)
            fonts.normal = io.Fonts->AddFontDefault();
        fonts.panel = io.Fonts->AddFontFromFileTTF(uiTheme::fontFile, uiTheme::fontSize(panelScale), &crisp, io.Fonts->GetGlyphRangesDefault());
        if (!fonts.panel)
        {
            ImFontConfig config;
            config.SizePixels = std::round(13.f * panelScale);
            fonts.panel = io.Fonts->AddFontDefault(&config);
        }
        return ImGui::SFML::UpdateFontTexture();
    }

    // starting scale from the desktop height: 1 at 1080p, 1.25 at 1440p, 2 at 4K
    float defaultPanelScale()
    {
        const float byHeight = sf::VideoMode::getDesktopMode().height / 1080.f;
        return std::clamp(std::round(byHeight / panelScaleStep) * panelScaleStep, minPanelScale, maxPanelScale);
    }

    // game time as h:mm:ss
    std::string clockText(double seconds)
    {
        const long long total = (long long)seconds;
        char text[32];
        snprintf(text, sizeof(text), "%lld:%02lld:%02lld", total / 3600, (total / 60) % 60, total % 60);
        return text;
    }

    // top right: pause/play, the speed buttons, and the simulation clock. Space and F1/F2/F3 do the same.
    // drawn at the panel scale with the panel font. returns the screen y of its bottom edge
    float timeControls(simulationManager& sim, bool showDebug, std::uint64_t stationRevision, float scale, ImFont* font)
    {
        const float s = scale;
        const ImVec2 display = ImGui::GetIO().DisplaySize;
        if (font)
            ImGui::PushFont(font);
        ImGui::SetNextWindowPos(ImVec2(display.x - 8.f * s, 8.f * s), ImGuiCond_Always, ImVec2(1.f, 0.f)); // pinned by its top right corner
        ImGui::SetNextWindowSizeConstraints(ImVec2(objectList::width * s, 0.f), ImVec2(objectList::width * s, FLT_MAX));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, uiTheme::panel());
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8 * s, 8 * s));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4 * s, 6 * s));
        ImGui::Begin("timeControls", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
            ImGuiWindowFlags_NoFocusOnAppearing | padMenu::windowFlags() | ImGuiWindowFlags_AlwaysAutoResize);

        const bool paused = sim.isPaused();
        if (paused)
            ImGui::PushStyleColor(ImGuiCol_Button, uiTheme::fillActive());
        if (ImGui::Button(paused ? "Play" : "Pause", ImVec2(56 * s, 28 * s)))
            sim.togglePaused();
        if (paused)
            ImGui::PopStyleColor();

        for (int speed : { 1, 2, 4 })
        {
            ImGui::SameLine();
            const bool current = sim.getSpeed() == speed;
            if (current)
                ImGui::PushStyleColor(ImGuiCol_Button, uiTheme::fillActive());
            const std::string text = std::to_string(speed) + "x";
            if (ImGui::Button(text.c_str(), ImVec2(36 * s, 28 * s)))
                sim.setSpeed(speed);
            if (current)
                ImGui::PopStyleColor();
        }

        ImGui::SameLine(0.f, 12.f * s);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (28.f * s - ImGui::GetTextLineHeight()) * 0.5f);
        ImGui::TextColored(paused ? uiTheme::warning : uiTheme::text(), "%s%s", clockText(sim.getSimTime()).c_str(), paused ? "  PAUSED" : "");
        if (showDebug)
            ImGui::TextDisabled("tick %llu, station rev %llu", (unsigned long long)sim.getTickCount(), (unsigned long long)stationRevision);

        const float bottom = ImGui::GetWindowPos().y + ImGui::GetWindowSize().y;
        ImGui::End();
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor();
        if (font)
            ImGui::PopFont();
        return bottom;
    }
}

int main()
{
    int screenWidth = 1920;
    int screenHeight = 1080;


    sf::ContextSettings settings;
    settings.antialiasingLevel = 8;
    // a smaller screen (the Steam Deck's 1280 x 800) is filled, with no frame round it
    const sf::VideoMode desktop = sf::VideoMode::getDesktopMode();
    const bool fills = int(desktop.width) < screenWidth || int(desktop.height) < screenHeight;
    if (fills)
    {
        screenWidth = int(desktop.width);
        screenHeight = int(desktop.height);
    }
    sf::RenderWindow window(sf::VideoMode(screenWidth, screenHeight), "SFML works!", fills ? sf::Style::None : sf::Style::Default, settings);
    sf::Clock clock;
    sf::Clock guiClock;


    FPS fps;

    // ---- Dear ImGui setup ----
    if (!ImGui::SFML::Init(window, false))
        return EXIT_FAILURE;
    ImGui::GetIO().IniFilename = nullptr; // layout is fixed, don't write imgui.ini
    float panelScale = gui::defaultPanelScale();   // size of the build panel and time controls; Ctrl + / Ctrl - change it
    bool panelScaleChanged = false;
    gui::guiFonts fonts;
    screenEffects screen;           // the GUI's glow and scanlines (F8), and its power-on as the game starts
    textDecode decoder;             // new text types itself in, flickering through random characters (with the effects)
    // the deck view lit (lighting.h): lamps and machines light their rooms, the art's bright parts glow, steam, smoke and
    // sparks. F9 turns it on and off, Shift+F9 opens its settings
    lighting::renderer lighting;
    bool showLightingPanel = false;
    if (!gui::loadFonts(fonts, panelScale))
        return EXIT_FAILURE;
    gui::applyStyle();

    // white arrows (the copies in gui/ are black and would be invisible on the black buttons)
    const sf::Texture upIcon = gui::loadIcon("up.png");
    const sf::Texture downIcon = gui::loadIcon("down.png");
    const sf::Texture uncutIcon = gui::loadIcon("gui/uncut.png");
    const sf::Texture buildIcon = gui::loadIcon("gui/build.png");
    const sf::Texture bugIcon = gui::loadIcon("gui/bug.png");
    const sf::Texture saveIcon = gui::loadIcon("gui/save.png");
    const sf::Texture bulldozerIcon = gui::loadIcon("gui/bulldozer.png");
    const sf::Texture loadStationIcon = gui::loadIcon("gui/load.png");
    const sf::Texture powerIcon = gui::loadIcon("gui/power.png");
    const sf::Texture heatIcon = gui::loadIcon("gui/thermal.png");
    const sf::Texture liquidIcon = gui::loadIcon("gui/liquid.png");
    const sf::Texture itemsIcon = gui::loadIcon("gui/items.png");
    const sf::Texture copyIcon = gui::loadIcon("gui/copy.png");
    const sf::Texture blueprintIcon = gui::loadIcon("gui/blueprint.png");
    const sf::Texture decksIcon = gui::loadIcon("gui/decks.png");
    const sf::Texture exteriorIcon = gui::loadIcon("gui/exterior.png");
    const sf::Texture navIcon = gui::loadIcon("gui/nav.png");
    const sf::Texture repairIcon = gui::loadIcon("gui/repair.png");
    const sf::Texture levelIcon = gui::loadIcon("gui/level.png");
    const sf::Texture subfloorIcon = gui::loadIcon("gui/subfloor.png");

    simulationManager simulation;   // fixed 10 Hz tick for the electrical (later thermal, liquid) simulations
    buildMenu buildBar;             // the panel along the bottom: tabs, item icons and a preview
    // copy and paste, and blueprints: C selects tiles to copy, B opens the Blueprints menu (blueprints/ folder)
    blueprintTool blueprintMaker;
    // the decks: each one's area (any shape) and adding or taking them away (Shift+D); the whole stack seen
    // from outside (O): on too as the player steps out into space, off as it walks inside
    deckPanel deckTools;
    bool showExterior = false;
    bool wasOut = false;            // the player was out in space when it last walked
    // the nav map (N): the station and the ships from above, where ships are flown (navView.h)
    navMap nav;
    bool showNav = false;
    objectList objects;             // everything here and everywhere else, in tabs (top right; objectList.h)
    localMap smallMap;              // what is round the player (bottom left; localMap.h)
    bool bodyDetails = false;       // the details box shows what was picked in the list (a selected tile goes before it)
    float legendHeight = 0.f;       // the open view's key's, last frame
    // terrain seen uncut (Ins, or the button by the deck buttons): the whole of the ground drawn, with no cutaway above
    // the shown deck, so walking about shows the land as it is; off again to look at the slices, or to build
    bool uncutView = false;
    // the cave view: walking into a cave turns the uncut view off and fades the rest of the ground to black, leaving the
    // cave (its floors and the rock round them); walking out fades it back and puts the uncut view back as it was
    struct
    {
        bool in = false;              // the player is in a cave
        bool uncutBefore = false;     // the uncut view as it was before going in
        float fade = 0.f;             // 0 nothing faded .. 1 all but the cave black
        const vessel* body = nullptr; // the body the cave is in
        std::vector<char> keep;       // the cave's tiles (terrain::caveAround)
        sf::Vector2i tile{ -1, -1 };  // where the cave was last found from
        double height = -1.0;
    } cave;
    const float caveFadeSeconds = 0.45f;
    buildBar.setScale(panelScale, fonts.panel);
    bool showTilePositions = false; // debug option: overlay each tile's index + world position
    bool showPowerNetwork = false;  // debug option: draw the electrical network's links, coloured by network
    bool showPowerView = false;     // the power view: voltages, currents, flow, generator load (P key or the bolt button)
    bool showHeatView = false;      // the heat view: temperatures and leaks to space (T key or the thermometer button)
    // the two views both tint the tiles, so only one is shown at a time
    bool showLiquidView = false;    // the liquid view: pipes, flow, tanks, pumps, heat exchangers (L key or the droplet button)
    bool showItemsView = false;     // the logistics view: item tubes, what they move, blocked outputs (I key or the crate button)
    // the views all tint the tiles, so only one is shown at a time
    auto setPowerView = [&](bool _on) { showPowerView = _on; if (_on) { showHeatView = false; showLiquidView = false; showItemsView = false; } };
    auto setHeatView = [&](bool _on) { showHeatView = _on; if (_on) { showPowerView = false; showLiquidView = false; showItemsView = false; } };
    auto setLiquidView = [&](bool _on) { showLiquidView = _on; if (_on) { showPowerView = false; showHeatView = false; showItemsView = false; } };
    auto setItemsView = [&](bool _on) { showItemsView = _on; if (_on) { showPowerView = false; showHeatView = false; showLiquidView = false; } };
    tilePanel selection;            // the selected tile's panel: its objects, readings and settings (left click, Esc closes)
    double powerAnimationSeconds = 0.0;   // moves the power view's flow dots; runs with the simulation's speed, stops when paused
    bool deleteMode = false;        // left click removes the top object of a tile (Delete key or bulldozer button)
    // the repair tool (F or the spanner button): a click, or a drag over an area, marks what is damaged there for repair
    // (repair.h); with Shift it calls the repairs off
    bool repairMode = false;
    bool repairDragging = false;
    sf::Vector2i repairFrom;
    // the levelling tool (G or its button): a click, or a drag over an area, marks terrain tiles to be cut or filled to
    // their nearest deck (levelling.h); with Shift it calls them off
    bool levelMode = false;
    bool levelDragging = false;
    sf::Vector2i levelFrom;



    gameManager gameMaster;
    //this is a master global scope object to hold all our textures for all levels,
    //we must pass a pointer of this to all isometricLevels so they can get their textures.
    //get them by using getTexture("name"), which returns a pointer to the texture, this keeps them always in scope
    //for any sprite of any level.
    textureManager textureMaster;
    // every item, material and family comes from the content files (content/*.toml, see content/README.md), and
    // each item's art is registered under its key from there. F5 reads them again while the game runs, F6 shows them
    const std::string contentFolder = "content";
    contentPanel contentWindow;
    // F7: the content editor, a form for an item's or material's definition that writes it into its file and reloads.
    // the content panel (F6) and the tile panel's "edit" buttons open it on an item
    contentEditor editor(contentFolder);
    contentWindow.onEditItem = [&](const std::string& _key) { editor.editItem(_key); };
    contentWindow.onEditMaterial = [&](const std::string& _key) { editor.editMaterial(_key); };
    contentWindow.onNewItem = [&]() { editor.newItem(); };
    selection.onEditDefinition = [&](const std::string& _key) { editor.editItem(_key); };
    content::load(contentFolder);
    content::loadArt(textureMaster);
    miningView::loadArt(textureMaster);
    if (content::lastReport().errors() > 0)
        contentWindow.open();
    if (!findTileType("empty") || !textureMaster.hasTexture("empty"))
    {
        std::cout << "[ERROR] the content files have no usable \"empty\" item (the blank tile every level is made of)\n";
        return EXIT_FAILURE;
    }



    // everything in the local area: the station, and the ships (world.h). each vessel has its own decks and its own
    // simulations (power, liquids, heat, item tubes, machines, flight), all on the one clock. the screen shows one of
    // them at a time; the nav map (N) shows them all
    world universe(textureMaster, simulation);
    // a new game: the station (save and load use its name), derelict: a damaged room on its lowest deck with a broken
    // generator and a crate of salvaged iron, a breached annex, and a wreck on the octagonal deck above (decks.h)
    vessel& homeStation = universe.add("Haxel_Port", false);
    decks::derelictStation(homeStation.layout);
    // the player (player.h): a cylinder on the lowest deck, next to the crate of salvaged iron. WASD moves it, H its torch,
    // 1-5 the hotbar slot in hand, Tab its inventory. the camera follows it while it walks
    player& you = universe.character;
    you.placeAtStart(0, 0, *homeStation.layout.getIsoLevel(0.f));
    // the regions beyond home (world.h): Rock field, a few test asteroids, until regions are made from the content files
    universe.startingRegions(std::uint32_t(std::random_device{}()));
    playerArt youArt;
    if (!youArt.make())
        std::cout << "[PLAYER] its pictures couldn't be made: it isn't drawn" << std::endl;
    bool showInventory = false;
    bool showGuide = false;   // the controls and how the systems work (F4, or the ? button; guide.h)
    bool cameraFollows = fills;   // gliding to the player while it walks; a drag of the view stops it (a small screen starts
                                  // off the station, so there it goes to the player at once)
    // the screen going to another body on the region grid (world.h) without moving: the view shifted by where that body's
    // grid sits on this one's, at the same height. _offset: its tile + _offset is this one's tile; _deckOffset the same
    // for decks. it happens at the start of the next frame (a tile clicked there is selected then)
    bool selectAfterSwitch = false;
    int selectLevel = 0;
    sf::Vector2i selectTile;
    auto goSeamlessly = [&](vessel& _from, vessel& _to, sf::Vector2i _offset, int _deckOffset, int _theirDeck = -1) {
        isometricLevel& mine = *_from.layout.getCurrentIsoLevel();
        isometricLevel& theirs = *_to.layout.getIsoLevel(0.f);
        const sf::Vector2f shift = mine.tileCentreWorld(sf::Vector2f(float(1 + _offset.x), float(1 + _offset.y))) - theirs.tileCentreWorld(sf::Vector2f(1.f, 1.f));
        sf::View same = window.getView();
        same.move(-shift);
        const int level = _from.layout.getCurrentLevel() - _deckOffset;
        // (a deck of its picked in the whole stack: it stays where it was on the screen)
        if (_theirDeck >= 0)
            same.move(0.f, -exteriorView::drop(level - _theirDeck));
        _to.camera = same;
        _to.cameraSet = true;
        _to.layout.setCurrentLevel(std::clamp(_theirDeck >= 0 ? _theirDeck : level, 0, _to.layout.getLayerListSize() - 1));
        universe.requestView(universe.numberOf(_to));
    };
    // a content change saved from the editor reaches the station and every ship
    editor.allStations = [&]() { return universe.stations(); };

    //isometricLevel layerOne(&textureMaster,40,40,64);
    //layerOne.fillFloors();

    //gameMaster.saveLevelToDisc(HaxelPort.getCurrentIsoLevel(), "test2");
    //gameMaster.loadLevelFromDisc(layerTwo, "test2", &textureMaster);
    //HaxelPort.addIsoLevel(layerTwo, 2);


    // build and delete are mutually exclusive: turning delete on switches build off
    auto setDeleteMode = [&](bool _on) {
        deleteMode = _on;
        if (_on)
            repairMode = levelMode = false;
        if (_on && universe.viewed().layout.getBuildMode())
            universe.viewed().layout.toggleBuildMode();
        if (_on)
        {
            blueprintMaker.stop();
            deckTools.stopTool();
        }
    };
    // the copy tool and placing a copy or blueprint switch building, bulldozing and the deck area tools off
    auto leaveBuildModes = [&]() {
        if (universe.viewed().layout.getBuildMode())
            universe.viewed().layout.toggleBuildMode();
        deleteMode = false;
        repairMode = false;
        repairDragging = false;
        levelMode = false;
        levelDragging = false;
        deckTools.stopTool();
    };
    // the repair tool: every other tool off
    auto setRepairMode = [&](bool _on) {
        if (_on)
        {
            leaveBuildModes();
            blueprintMaker.stop();
            showExterior = false;
            showNav = false;
        }
        repairMode = _on;
        repairDragging = false;
    };
    // the levelling tool: every other tool off
    auto setLevelMode = [&](bool _on) {
        if (_on)
        {
            leaveBuildModes();
            blueprintMaker.stop();
            showExterior = false;
            showNav = false;
        }
        levelMode = _on;
        levelDragging = false;
    };
    // the outside view: every tool off, and no tile selected
    auto setExterior = [&](bool _on) {
        showExterior = _on;
        if (_on)
        {
            showNav = false;
            leaveBuildModes();
            blueprintMaker.stop();
            selection.clear();
        }
    };
    // the ship last given an order on the nav map, while the map is still open: closing it shows the ship on its way. -1 none
    int orderedShip = -1;
    bool centreOnShip = false;    // the screen goes to a ship just switched to (shipView.h)
    // the nav map: every tool off and no tile selected, as outside. it starts on the vessel on screen
    auto setNav = [&](bool _on) {
        showNav = _on;
        const int ordered = orderedShip;
        orderedShip = -1;
        // (one that has parked, docked or stopped being a ship since is not gone to)
        if (!_on && ordered >= 0 && ordered < universe.count() && shipView::noteOf(universe, universe.at(ordered)).show)
        {
            setExterior(true);
            universe.requestView(ordered);
            centreOnShip = true;
            cameraFollows = false;
        }
        if (_on)
        {
            showExterior = false;
            leaveBuildModes();
            blueprintMaker.stop();
            selection.clear();
            nav.opened(universe, bodyDetails);
        }
        bodyDetails = false;
    };
    // the stars behind what is on screen in space (shipView.h)
    shipView::starfield stars;
    ImVec2 titleEnd;   // the bottom right of the name in the top left, as it was last drawn
    // the bodies round a ship under way that aren't on its grid, drawn apart (surroundings.h)
    surroundings::painter roundAbout;
    // a planet, from orbit down to its landing site (planetView.h)
    planetView::painter planets;
    // the ship flown by hand from its flight console (helm.h). taking the helm shows the ship from outside; letting go goes
    // back to the view there was
    helmControl helm;
    bool insideBeforeHelm = false;
    // the game controller, if there is one (controller.h)
    gamepad pad;
    auto takeHelm = [&]() {
        if (!helm.take(universe, you))
            return;
        insideBeforeHelm = !showExterior;
        setExterior(true);
        if (you.vessel != universe.viewedNumber())
            universe.requestView(you.vessel);
        centreOnShip = true;
        cameraFollows = false;
    };
    auto leaveHelm = [&]() {
        helm.letGo(universe);
        if (insideBeforeHelm && showExterior)
        {
            setExterior(false);
            cameraFollows = true;
        }
    };
    // how the ship on screen is turned (shipView.h), and which it was
    shipView::attitude turnedTo;
    const vessel* turnedVessel = nullptr;
    bool turnsAlone = false;   // (nothing else in sight: it turns about the player)
    // and how it is drawn between two of the eight headings, about which tile
    lighting::swing swing;
    sf::Vector2f swingTile;
    std::uint64_t swingRefused = ~std::uint64_t(0);   // (a ship too big for it, as it was then)
    sf::Clock turnClock;
    // turns a body's decks on the screen, with its line pieces to be drawn again. how far a place on them moved
    auto turnBody = [&](vessel& _body, int _heading, sf::Vector2f _about) {
        const isometricLevel& level = *_body.layout.getCurrentIsoLevel();
        const sf::Vector2f before = level.tileCentreWorld(_about);
        if (_body.layout.turnTo(_heading))
            _body.lineArtRevision = 0;
        return level.tileCentreWorld(_about) - before;
    };
    // the Load popup's answer: loaded at the start of the next frame, before anything that frame holds a vessel
    bool loadRequested = false;

    sf::View view(window.getDefaultView());
    window.clear(sf::Color::White);
    while (window.isOpen())
    {
        // loading, and switching which vessel is on screen, happen here, before this frame takes hold of a vessel
        if (loadRequested)
        {
            loadRequested = false;
            orderedShip = -1;
            bodyDetails = false;
            leaveBuildModes();
            blueprintMaker.stop();
            selection.clear();
            helm.forget();
            worldFiles::load(universe, gameMaster, textureMaster);   // (with what was marked for repair and levelling)
        }
        if (const int next = universe.takeViewChange(); next >= 0 && next != universe.viewedNumber())
        {
            vessel& from = universe.viewed();
            from.camera = window.getView();
            from.cameraSet = true;
            leaveBuildModes();
            blueprintMaker.stop();
            selection.clear();
            universe.setViewed(next);
            vessel& to = universe.viewed();
            to.layout.setDebugMode(from.layout.getDebugMode());   // (debug mode stays on from one body to the next)
            if (to.cameraSet)
                window.setView(to.camera);
            else
            {
                // the first look at it: centred on its middle
                sf::View first(sf::FloatRect(0.f, 0.f, float(window.getSize().x), float(window.getSize().y)));
                const sf::Vector2<double> middle = to.flight.centreOnGrid();
                first.setCenter(to.layout.getCurrentIsoLevel()->tileCentreWorld(sf::Vector2f(float(middle.x), float(middle.y))));
                window.setView(first);
            }
            if (selectAfterSwitch)
                selection.select(selectLevel, selectTile);
        }
        selectAfterSwitch = false;
        if (centreOnShip)
        {
            // a ship sent off from the nav map: in the middle of the screen
            centreOnShip = false;
            vessel& sent = universe.viewed();
            const sf::Vector2<double> middle = sent.flight.centreOnGrid();
            sf::View onIt = window.getView();
            onIt.setCenter(sent.layout.getCurrentIsoLevel()->tileCentreWorld(sf::Vector2f(float(middle.x), float(middle.y))));
            window.setView(onIt);
        }
        // the vessel on screen this frame: building, the tile panel and the views below all work on it
        vessel& here = universe.viewed();
        station& HaxelPort = here.layout;
        // a ship under way is drawn turned, to the nearest of eight headings, inside and out (but not in the middle of a drag
        // over its tiles). the player (or outside, the ship's middle) stays where it is on the screen
        {
            // (between two headings it is drawn so, unless its tiles are being worked on or a view is read)
            const bool smooth = shipView::turns(here) && lighting.options.enabled && !showNav && !HaxelPort.getBuildMode() && !deleteMode && !repairMode &&
                !levelMode && !blueprintMaker.active() && !deckTools.active() && !showPowerView && !showHeatView && !showLiquidView && !showItemsView && !subfloor::shown &&
                swingRefused != HaxelPort.getRevision();
            const bool dragging = sf::Mouse::isButtonPressed(sf::Mouse::Left) && (repairMode || blueprintMaker.active() || deckTools.active());
            const float passed = turnClock.restart().asSeconds() * float(simulation.getSpeed());
            turnedTo.update(here, dragging, simulation.isPaused() ? 0.f : passed, turnedVessel != &here, smooth || surroundings::anyWithin(universe, here, 400.0));
            // (with something else in sight it is the ship's middle that stays, or that would jump; the view glides after the
            // player)
            const bool alone = !surroundings::anyWithin(universe, here, 400.0);
            const sf::Vector2<double> middle = here.flight.centreOnGrid();
            const bool onYou = !showExterior && you.placed && you.vessel == universe.viewedNumber() && HaxelPort.getCurrentLevel() == you.deck;
            const sf::Vector2f swungAbout = swingTile;
            swingTile = onYou && alone ? you.position : sf::Vector2f(float(middle.x), float(middle.y));
            if (turnedTo.heading != HaxelPort.getHeading())
            {
                if (onYou && !alone)
                    cameraFollows = true;
                const sf::Vector2f by = turnBody(here, turnedTo.heading, swingTile);
                sf::View kept = window.getView();
                kept.move(by);
                window.setView(kept);
                stars.viewMoved(by);
            }
            const bool sameShip = turnedVessel == &here, wasAlone = turnsAlone;
            turnedVessel = &here;
            turnsAlone = alone;
            swing.by = smooth ? float(turnedTo.past(here, (1.0 - simulation.tickFraction()) * simulationManager::tickLength)) : 0.f;
            swing.about = HaxelPort.getCurrentIsoLevel()->tileCentreWorld(swingTile);
            if (sameShip && onYou && alone != wasAlone && swing.on())
            {
                // (turned about another place from now on, as a planet's ground comes near or goes: it stays where it was on the screen)
                lighting::swing was = swing;
                was.about = HaxelPort.getCurrentIsoLevel()->tileCentreWorld(swungAbout);
                const sf::Vector2f by = swing.place(swing.about) - was.place(swing.about);
                sf::View kept = window.getView();
                kept.move(by);
                window.setView(kept);
                stars.viewMoved(by);
            }
            if (shipView::turns(here))
                lighting.prepareTurns(HaxelPort, textureMaster);
        }
        // (its blank grid is only for building: under way there are the stars)
        const bool underWay = shipView::turns(here) && !HaxelPort.getBuildMode() && !blueprintMaker.active() && !deckTools.active();
        // the shown deck changed in the whole stack (and on terrain), which is drawn from its floor: the camera goes with it, and
        // the view holds still
        auto showDeckSteady = [&](int _deck) {
            sf::View steady = window.getView();
            steady.move(0.f, exteriorView::drop(_deck - HaxelPort.getCurrentLevel()));
            window.setView(steady);
            HaxelPort.setCurrentLevel(_deck);
        };
        // up or down a deck
        auto stepDeck = [&](int _by) {
            const int to = HaxelPort.getCurrentLevel() + _by;
            if (to < 0 || to >= HaxelPort.getLayerListSize())
                return;
            if (showExterior)
                showDeckSteady(to);
            else
                HaxelPort.setCurrentLevel(to);
        };
        // Esc, or B on a controller, steps back: out of copying or placing a copy, building or bulldozing first, then the
        // selected tile's panel closes
        auto stepBack = [&]() {
            if (deckTools.escape() || blueprintMaker.escape())
                ;
            else if (showGuide)
                showGuide = false;
            else if (showInventory)
                showInventory = false;
            else if (showNav)
                setNav(false);
            else if (helm.held())
                leaveHelm();
            else if (showExterior)
                setExterior(false);
            else if (HaxelPort.getBuildMode())
                HaxelPort.toggleBuildMode();
            else if (deleteMode)
                setDeleteMode(false);
            else if (repairMode)
                setRepairMode(false);
            else if (levelMode)
                setLevelMode(false);
            else if (selection.hasSelection())
                selection.clear();
            else
                bodyDetails = false;
        };
        auto toggleTorch = [&]() {
            you.torch = !you.torch;
            contentWindow.notice(you.torch ? "torch on" : "torch off", false);
        };
        electricalNetwork& power = here.power;
        fluidNetwork& liquid = here.liquid;
        thermalNetwork& heat = here.heat;
        logisticsNetwork& items = here.items;
        processingSystem& machines = here.machines;

        // true while the cursor is over a GUI widget: world input is ignored then
        const bool guiWantsMouse = ImGui::GetIO().WantCaptureMouse;
        // true for one frame when the left button goes down (a press event, not a held button),
        // so a single click places a single object no matter how long the button is held
        bool leftClicked = false;

        sf::Event event;
        while (window.pollEvent(event))
        {
            // Pass the event to the GUI
            ImGui::SFML::ProcessEvent(window, event);
            // the nav map takes the mouse while it is open (zoom, move, pick a vessel, send a ship)
            if (showNav && event.type != sf::Event::Closed && nav.handleEvent(event, universe, guiWantsMouse))
                continue;
            if (event.type == sf::Event::Closed)
            {
                window.close();
            }

            else if (event.type == sf::Event::MouseWheelScrolled)
            {
                if (guiWantsMouse)
                    continue;

                if (event.mouseWheelScroll.delta > 0)
                    zoomViewAt({ event.mouseWheelScroll.x, event.mouseWheelScroll.y }, window, (1.f / zoomAmount));

                else if (event.mouseWheelScroll.delta < 0)
                    zoomViewAt({ event.mouseWheelScroll.x, event.mouseWheelScroll.y }, window, zoomAmount);
            }

            else if (event.type == sf::Event::MouseButtonPressed)
            {
                if (event.mouseButton.button == sf::Mouse::Left) {
                    leftClicked = true;   // place or delete, one per press
                }
                else if (event.mouseButton.button == sf::Mouse::Right && !guiWantsMouse) {
                    moving = true;        // right button drags the view
                    cameraFollows = false;
                    oldPos = window.mapPixelToCoords(sf::Vector2i(event.mouseButton.x, event.mouseButton.y));
                }
            }
            else if (event.type == sf::Event::MouseButtonReleased)
            {
                if (event.mouseButton.button == sf::Mouse::Right) {
                    moving = false;
                }
            }
            else if (event.type == sf::Event::MouseMoved)
            {
                if (!moving)
                    break;
                // Determine the new position in world coordinates
                const sf::Vector2f newPos = window.mapPixelToCoords(sf::Vector2i(event.mouseMove.x, event.mouseMove.y));
                // Determine how the cursor has moved
                // Swap these to invert the movement direction
                const sf::Vector2f deltaPos = oldPos - newPos;
                // Move our view accordingly and update the window
                sf::View movedView{ window.getView() };
                movedView.move(deltaPos);

                window.setView(movedView);
                //window.setView(window.getDefaultView());
                // Save the new position as the old one
                // We're recalculating this, since we've changed the view
                oldPos = window.mapPixelToCoords(sf::Vector2i(event.mouseMove.x, event.mouseMove.y));
            }
            else if (event.type == sf::Event::Resized)
            {
                sf::Vector2u size = window.getSize();

                view.setSize((float)size.x, (float)size.y);
                window.setView(view);
                // ImGui draws in window pixels, so the GUI no longer stretches on resize
            }
            else if (event.type == sf::Event::KeyPressed)
            {
                pad.keyboardUsed();
                if (event.key.code == sf::Keyboard::Escape && !ImGui::GetIO().WantTextInput)
                {
                    stepBack();
                }
                else if (event.key.code == sf::Keyboard::F1 || event.key.code == sf::Keyboard::F2 || event.key.code == sf::Keyboard::F3)
                {
                    // the speeds (1-5 are the hotbar's)
                    simulation.setSpeed(event.key.code == sf::Keyboard::F1 ? 1 : event.key.code == sf::Keyboard::F2 ? 2 : 4);
                }
                else if (event.key.code == sf::Keyboard::F4)
                    showGuide = !showGuide;
                else if (event.key.code == sf::Keyboard::F5)
                {
                    // the content files again: every item's numbers, art and settings, live
                    const content::report& report = content::reload(contentFolder, universe.stations(), textureMaster);
                    contentWindow.notice(content::summaryLine(report), report.errors() > 0);
                    if (report.errors() > 0)
                        contentWindow.open();
                }
                else if (event.key.code == sf::Keyboard::F6)
                {
                    contentWindow.toggle();
                }
                else if (event.key.code == sf::Keyboard::F7)
                {
                    editor.toggle();
                }
                else if (event.key.code == sf::Keyboard::F8)
                {
                    // F8: the GUI's glow and scanlines on or off; Shift+F8: amber or orange
                    if (event.key.shift)
                    {
                        uiTheme::setHue(uiTheme::currentHue() == uiTheme::hue::amber ? uiTheme::hue::orange : uiTheme::hue::amber);
                        contentWindow.notice(std::string("GUI colour: ") + uiTheme::hueName(uiTheme::currentHue()), false);
                    }
                    else
                    {
                        screen.enabled = !screen.enabled;
                        if (screen.enabled)
                            screen.powerOn();
                        contentWindow.notice(screen.enabled ? "screen effects on" : "screen effects off", false);
                    }
                }
                else if (event.key.code == sf::Keyboard::F9)
                {
                    // F9: the deck lit or as the art is drawn; Shift+F9: the lighting's settings
                    if (event.key.shift)
                        showLightingPanel = !showLightingPanel;
                    else
                    {
                        lighting.options.enabled = !lighting.options.enabled;
                        contentWindow.notice(lighting.options.enabled ? "lighting on" : "lighting off", false);
                    }
                }
                else if (!ImGui::GetIO().WantTextInput)   // leave these keys alone while typing into a text box
                {
                    const bool zoomIn = event.key.code == sf::Keyboard::Equal || event.key.code == sf::Keyboard::Add;
                    const bool zoomOut = event.key.code == sf::Keyboard::Hyphen || event.key.code == sf::Keyboard::Subtract;
                    if (showNav && nav.isFlyingKey(event.key.code))
                        ;   // flying the picked ship: the keys are read each frame (navMap::readControls)
                    else if (event.key.control && (zoomIn || zoomOut))
                    {
                        // GUI scale: the fonts are reloaded before the next frame starts
                        const float newScale = std::clamp(panelScale + (zoomIn ? gui::panelScaleStep : -gui::panelScaleStep),
                            gui::minPanelScale, gui::maxPanelScale);
                        panelScaleChanged = panelScaleChanged || newScale != panelScale;
                        panelScale = newScale;
                    }
                    else if (event.key.code == sf::Keyboard::F)
                        setRepairMode(!repairMode);
                    else if (event.key.code == sf::Keyboard::G)
                        setLevelMode(!levelMode);
                    else if (event.key.code == sf::Keyboard::U)
                        subfloor::shown = !subfloor::shown;   // the subfloor view: what runs under the floor
                    else if (event.key.code == sf::Keyboard::Insert)
                        uncutView = !uncutView;   // terrain uncut, or cut at the shown deck's top again
                    else if (event.key.code == sf::Keyboard::Delete)
                        setDeleteMode(!deleteMode);
                    else if (event.key.code == sf::Keyboard::PageUp)
                        stepDeck(1);
                    else if (event.key.code == sf::Keyboard::PageDown)
                        stepDeck(-1);
                    else if (event.key.code == sf::Keyboard::P)
                        setPowerView(!showPowerView);
                    else if (event.key.code == sf::Keyboard::T)
                        setHeatView(!showHeatView);
                    else if (event.key.code == sf::Keyboard::C && event.key.control)
                        blueprintMaker.copySelection(HaxelPort);
                    else if (event.key.code == sf::Keyboard::V && event.key.control)
                    {
                        leaveBuildModes();
                        blueprintMaker.pasteCopy();
                    }
                    else if (event.key.code == sf::Keyboard::C)
                    {
                        if (blueprintMaker.current() == blueprintTool::mode::selecting)
                            blueprintMaker.stop();
                        else
                        {
                            leaveBuildModes();
                            blueprintMaker.startSelecting();
                        }
                    }
                    else if (event.key.code == sf::Keyboard::E && !showNav && !helm.held() && !HaxelPort.getBuildMode() && !blueprintMaker.active() && !deckTools.active())
                        takeHelm();   // (by a flight console)
                    else if (event.key.code == sf::Keyboard::O)
                        setExterior(!showExterior);
                    else if (event.key.code == sf::Keyboard::N)
                        setNav(!showNav);
                    else if (event.key.code == sf::Keyboard::M)
                    {
                        // the sector map: the regions, and travel between them (the nav map's other side)
                        if (!showNav)
                        {
                            setNav(true);
                            if (!nav.sector)
                                nav.toggleSector();
                        }
                        else
                            nav.toggleSector();
                    }
                    else if (event.key.code == sf::Keyboard::D)
                    {
                        if (event.key.shift)
                            deckTools.toggle();   // Shift+D: plain D moves the player
                    }
                    else if (event.key.code == sf::Keyboard::B)
                        blueprintMaker.togglePanel();
                    else if (event.key.code == sf::Keyboard::R && blueprintMaker.current() == blueprintTool::mode::placing)
                        blueprintMaker.turn();
                    else if (event.key.code == sf::Keyboard::R && HaxelPort.getBuildMode())
                    {
                        // turn what is about to be placed; with Shift, a cable's or pipe's next shape
                        if (event.key.shift)
                            buildBar.nextShape();
                        else
                            buildBar.rotate();
                    }
                    else if (event.key.code == sf::Keyboard::L)
                        setLiquidView(!showLiquidView);
                    else if (event.key.code == sf::Keyboard::I)
                        setItemsView(!showItemsView);
                    else if (event.key.code == sf::Keyboard::Space)
                        simulation.togglePaused();
                    else if (event.key.code >= sf::Keyboard::Num1 && event.key.code <= sf::Keyboard::Num5)
                        you.inHand = int(event.key.code - sf::Keyboard::Num1);   // the hotbar slot in hand
                    else if (event.key.code == sf::Keyboard::H)
                        toggleTorch();
                    else if (event.key.code == sf::Keyboard::Tab)
                        showInventory = !showInventory;
                }
            }

        }

        if (panelScaleChanged)
        {
            // fonts can only be rebuilt between frames, i.e. here, before ImGui::SFML::Update
            gui::loadFonts(fonts, panelScale);
            buildBar.setScale(panelScale, fonts.panel);
            panelScaleChanged = false;
            std::cout << "[GUI] panel scale " << panelScale << std::endl;
        }

        // one clock for the GUI and the simulation: the simulation runs however many ticks this frame's time is worth
        const sf::Time frameTime = guiClock.restart();
        pad.update(frameTime.asSeconds(), window.hasFocus());
        if (const std::string news = pad.takeNews(); !news.empty())
            contentWindow.notice(news, false);
        padGlyphs::show(pad.inUse(), pad.kind());
        padMenu::update(pad, frameTime.asSeconds(), helm.held() && !showNav, showNav ? "objects" : "helm", "objects");
        // the controller's buttons, but for flying and walking (below)
        if (pad.connected() && !ImGui::GetIO().WantTextInput)
        {
            const bool building = HaxelPort.getBuildMode() || blueprintMaker.active() || deckTools.active();
            if (pad.pressed(padButton::menu))
                simulation.togglePaused();
            if (pad.pressed(padButton::b))
            {
                if (!padMenu::back())
                    stepBack();
            }
            else if (pad.pressed(padButton::y))
                setNav(!showNav);
            else if (showNav)
                nav.usePad(universe, pad, frameTime.asSeconds(), !padMenu::active());
            else
            {
                // look around; pressed, back to the ship flown, or to the player
                const padState& now = pad.now();
                if ((now.rightX != 0.f || now.rightY != 0.f) && !showGuide)   // (it scrolls the guide)
                {
                    sf::View looked = window.getView();
                    looked.move(sf::Vector2f(now.rightX, now.rightY) * looked.getSize().y * frameTime.asSeconds());
                    window.setView(looked);
                    cameraFollows = false;
                }
                if (pad.pressed(padButton::rightStick))
                {
                    if (const int to = helm.held() ? helm.shipNumber() : you.vessel; to != universe.viewedNumber())
                        universe.requestView(to);
                    if (helm.held())
                        centreOnShip = true;
                    else
                    {
                        if (you.vessel == universe.viewedNumber() && HaxelPort.getCurrentLevel() != you.deck)
                            stepDeck(you.deck - HaxelPort.getCurrentLevel());
                        cameraFollows = true;
                    }
                }
                if (!helm.held())
                {
                    // on foot
                    if (now.rightTrigger != now.leftTrigger)
                        zoomViewAt(sf::Vector2i(window.getSize() / 2u), window, std::pow(zoomAmount, (now.leftTrigger - now.rightTrigger) * 10.f * frameTime.asSeconds()));
                    const int slots = inventory::hotbarSlots;
                    if (pad.pressed(padButton::lb) || pad.pressed(padButton::rb))
                        you.inHand = (you.inHand + (pad.pressed(padButton::rb) ? 1 : slots - 1)) % slots;
                    if (pad.pressed(padButton::x))
                        toggleTorch();
                    if (pad.pressed(padButton::a) && !building && !padMenu::active())
                        takeHelm();   // (by a flight console)
                }
            }
        }
        ImGui::SFML::Update(window, frameTime);
        simulation.update(frameTime.asSeconds());
        if (!simulation.isPaused())
            powerAnimationSeconds += frameTime.asSeconds() * simulation.getSpeed();

        // the player walks with WASD (screen directions), on its own clock (not the simulation's: it moves while paused),
        // while the deck view is shown and nothing is being typed. (Shift and Ctrl leave the keys to Shift+D and the like.)
        // a walk on another deck or vessel than the one shown brings the screen to it first
        // (its vessel or deck gone, taken away in the Decks panel: back to its start)
        if (you.placed && (you.vessel < 0 || you.vessel >= universe.count() || you.deck < 0 || you.deck >= universe.at(you.vessel).layout.getLayerListSize()))
            you.placed = false;
        if (!you.placed)
            you.placeAtStart(0, 0, *universe.home().layout.getIsoLevel(0.f));   // a game loaded from before there was a player
        const bool modifier = sf::Keyboard::isKeyPressed(sf::Keyboard::LShift) || sf::Keyboard::isKeyPressed(sf::Keyboard::RShift) ||
            sf::Keyboard::isKeyPressed(sf::Keyboard::LControl) || sf::Keyboard::isKeyPressed(sf::Keyboard::RControl);
        // (at the helm they fly the ship instead)
        if (you.placed && !showNav && !helm.held() && window.hasFocus() && !ImGui::GetIO().WantTextInput &&
            you.vessel >= 0 && you.vessel < universe.count())
        {
            sf::Vector2f way;
            if (!modifier)
            {
                if (sf::Keyboard::isKeyPressed(sf::Keyboard::W)) way.y -= 1.f;
                if (sf::Keyboard::isKeyPressed(sf::Keyboard::S)) way.y += 1.f;
                if (sf::Keyboard::isKeyPressed(sf::Keyboard::A)) way.x -= 1.f;
                if (sf::Keyboard::isKeyPressed(sf::Keyboard::D)) way.x += 1.f;
            }
            // or the controller's left stick: pushed a little, it walks slowly
            float pace = 1.f;
            if (way == sf::Vector2f())
            {
                way = sf::Vector2f(pad.now().leftX, pad.now().leftY);
                pace = std::min(1.f, std::sqrt(way.x * way.x + way.y * way.y));
            }
            if (way != sf::Vector2f())
            {
                way /= std::sqrt(way.x * way.x + way.y * way.y);
                // (on a ship between two headings: the way on the deck that is that way on the screen)
                if (swing.on() && you.vessel == universe.viewedNumber())
                {
                    const sf::Vector2f flat(way.x, way.y * 2.f), c(std::cos(swing.by), std::sin(swing.by));
                    way = sf::Vector2f(flat.x * c.x + flat.y * c.y, (flat.y * c.x - flat.x * c.y) * 0.5f);
                    way /= std::sqrt(way.x * way.x + way.y * way.y);
                }
                if (you.vessel != universe.viewedNumber())
                    universe.requestView(you.vessel);
                else if (HaxelPort.getCurrentLevel() != you.deck)
                {
                    // on terrain the ground is drawn from the shown deck's floor, so a deck up draws it all a deck's height
                    // lower on the screen
                    if (here.ground || showExterior)
                        showDeckSteady(you.deck);
                    else
                        HaxelPort.setCurrentLevel(you.deck);
                }
                else
                {
                    // what it walks on: its deck, and the decks of the bodies beside it on the region grid at its height
                    walking::ground under(*HaxelPort.getIsoLevel(float(you.deck)));
                    // on a body with terrain, the player walks on its surface, and the deck goes with the height
                    under.land = here.ground.get();
                    under.decks = here.layout.getLayerListSize();
                    // (off terrain, its height is its deck's floor)
                    if (!here.ground)
                        you.height = double(you.deck * terrainTuning::stepsPerDeck);
                    under.height = you.height;
                    std::vector<besideVessel> nextTo, nextToLand;
                    for (const besideVessel& b : universe.beside(here))
                    {
                        // a body with terrain beside it (the ground a ship has landed on): its floors, at its heights
                        if (b.other->ground && !here.ground)
                        {
                            under.besideLand.push_back({ b.other->ground.get(), b.offset, -double(b.deckOffset * terrainTuning::stepsPerDeck) });
                            nextToLand.push_back(b);
                            continue;
                        }
                        const int theirDeck = you.deck - b.deckOffset;
                        if (theirDeck < 0 || theirDeck >= b.other->layout.getLayerListSize())
                            continue;
                        under.beside.push_back({ b.other->layout.getIsoLevel(float(theirDeck)), b.offset });
                        nextTo.push_back(b);
                    }
                    you.walk(under, way, frameTime.asSeconds() * pace);
                    cameraFollows = true;
                    // stepped onto a body beside it: it is on that one now, and the screen goes with it
                    const int onto = walking::deckUnder(under, you.position);
                    if (onto >= 0)
                    {
                        const bool ontoLand = onto >= int(nextTo.size());
                        const besideVessel& b = ontoLand ? nextToLand[size_t(onto) - nextTo.size()] : nextTo[size_t(onto)];
                        you.position -= sf::Vector2f(b.offset);
                        you.deck -= b.deckOffset;
                        // its height in the other body's heights: onto terrain, the floor it stepped onto there; onto decks, the
                        // deck's floor
                        you.height -= double(b.deckOffset * terrainTuning::stepsPerDeck);
                        if (ontoLand)
                        {
                            walking::ground there(*b.other->layout.getIsoLevel(0.f));
                            there.land = b.other->ground.get();
                            there.decks = b.other->layout.getLayerListSize();
                            there.height = you.height;
                            you.height = walking::heightAt(there, you.position);
                            you.deck = you.deckAt(there);
                        }
                        else
                            you.height = double(you.deck * terrainTuning::stepsPerDeck);
                        you.vessel = universe.numberOf(*b.other);
                        universe.updateActive();
                        goSeamlessly(here, *b.other, b.offset, b.deckOffset);
                    }
                }
                // stepping out into space (a jetty, a collar, a frame) shows the whole stack, as it does out on the ground;
                // walking about inside goes back to the one deck
                const bool out = exteriorView::outInSpace(universe.at(you.vessel), you.deck, you.tile());
                if (!out && showExterior)
                    setExterior(false);
                else if (out && !wasOut && !showExterior && !HaxelPort.getBuildMode() && !deleteMode && !repairMode && !levelMode &&
                    !blueprintMaker.active() && !deckTools.active() && !showPowerView && !showHeatView && !showLiquidView && !showItemsView)
                    setExterior(true);
                wasOut = out;
            }
        }
        // the camera glides after it (until it is there, or the view is dragged)
        if (cameraFollows && !moving && you.vessel == universe.viewedNumber() && HaxelPort.getCurrentLevel() == you.deck)
        {
            sf::View followed = window.getView();
            const double standing = here.ground ? you.height : 0.0;
            const sf::Vector2f lift(0.f, float(standing - double(you.deck * terrainTuning::stepsPerDeck)) * terrainTuning::stepPx);
            const sf::Vector2f target = swing.place(HaxelPort.getIsoLevel(float(you.deck))->tileCentreWorld(you.position)) - lift - sf::Vector2f(0.f, playerArt::bodyHeight * 0.5f);
            const sf::Vector2f off = target - followed.getCenter();
            if (off.x * off.x + off.y * off.y < 0.25f)
                cameraFollows = false;
            followed.move(off * std::min(1.f, frameTime.asSeconds() * 6.f));
            window.setView(followed);
        }

        // ---- GUI: build the widgets for this frame (positions from the old stationGUI.txt) ----
        // the hand slots in the top left, and the buttons in a column under them (they stay put when the slots are hidden)
        const float column = 8.f + inventoryView::hotbarHeight * panelScale;
        const float columnBottom = column + 528.f;
        ImVec2 handSlots(0.f, 0.f);
        if (!showNav)
            handSlots = inventoryView::drawHotbar(you, panelScale, fonts.panel);
        if (gui::iconButton("upLayer", upIcon, ImVec2(4, column + 20)))
            stepDeck(1);
        if (gui::iconButton("downLayer", downIcon, ImVec2(4, column + 90)))
            stepDeck(-1);
        if (gui::iconToggle("uncutView", uncutIcon, ImVec2(56, column + 90), uncutView))
            uncutView = !uncutView;
        if (gui::iconButton("build", buildIcon, ImVec2(4, column + 160))) {
            showNav = false;
            HaxelPort.toggleBuildMode();
            if (HaxelPort.getBuildMode())
            {
                deleteMode = false;
                repairMode = levelMode = false;
                blueprintMaker.stop();
                deckTools.stopTool();
            }
        }
        if (gui::iconToggle("delete", bulldozerIcon, ImVec2(56, column + 160), deleteMode))
            setDeleteMode(!deleteMode);
        if (gui::iconToggle("repair", repairIcon, ImVec2(108, column + 160), repairMode))
            setRepairMode(!repairMode);
        if (universe.viewed().ground && gui::iconToggle("level", levelIcon, ImVec2(160, column + 160), levelMode))
            setLevelMode(!levelMode);
        if (gui::iconToggle("powerView", powerIcon, ImVec2(4, column + 300), showPowerView))
            setPowerView(!showPowerView);
        if (gui::iconToggle("heatView", heatIcon, ImVec2(56, column + 300), showHeatView))
            setHeatView(!showHeatView);
        if (gui::iconToggle("liquidView", liquidIcon, ImVec2(108, column + 300), showLiquidView))
            setLiquidView(!showLiquidView);
        if (gui::iconToggle("itemsView", itemsIcon, ImVec2(4, column + 352), showItemsView))
            setItemsView(!showItemsView);
        if (gui::iconToggle("copyTool", copyIcon, ImVec2(4, column + 416), blueprintMaker.current() == blueprintTool::mode::selecting))
        {
            if (blueprintMaker.current() == blueprintTool::mode::selecting)
                blueprintMaker.stop();
            else
            {
                leaveBuildModes();
                blueprintMaker.startSelecting();
            }
        }
        if (gui::iconToggle("blueprints", blueprintIcon, ImVec2(56, column + 416), blueprintMaker.isPanelOpen()))
            blueprintMaker.togglePanel();
        if (gui::iconToggle("decks", decksIcon, ImVec2(108, column + 416), deckTools.isOpen()))
            deckTools.toggle();
        if (gui::iconToggle("exterior", exteriorIcon, ImVec2(56, column + 352), showExterior))
            setExterior(!showExterior);
        if (gui::iconToggle("navMap", navIcon, ImVec2(108, column + 352), showNav))
            setNav(!showNav);
        if (gui::iconToggle("subfloor", subfloorIcon, ImVec2(160, column + 352), subfloor::shown))
            subfloor::shown = !subfloor::shown;
        if (gui::iconButton("bug", bugIcon, ImVec2(4, column + 230)))
            HaxelPort.toggleDebugMode();
        if (gui::iconButton("save", saveIcon, ImVec2(4, column + 480)))
            worldFiles::save(universe, gameMaster);   // the station's decks, every ship's, and where the ships are
        if (gui::iconButton("load", loadStationIcon, ImVec2(56, column + 480)))
            ImGui::OpenPopup("Load station?");
        gui::toggleButton("guide", "?", ImVec2(108, column + 480), showGuide);
        guide::draw(showGuide, panelScale, fonts.panel);
        // the right: time controls, the object list under them; from the bottom up the details, then the open view's key
        const float listTop = 8.f * panelScale + gui::timeControls(simulation, HaxelPort.getDebugMode(), HaxelPort.getRevision(), panelScale, fonts.panel);
        // the bodies beside this one: on the region grid with it (the station, asteroids, parked and docked ships), or docked
        // to it. drawn with it, moved onto its grid
        const std::vector<besideVessel> alongside = universe.beside(here);
        for (const besideVessel& b : alongside)   // (one last seen turned in flight stands square now)
            if (b.other->layout.getHeading() != 0)
            {
                const sf::Vector2<double> middle = b.other->flight.centreOnGrid();
                b.other->camera.move(turnBody(*b.other, 0, sf::Vector2f(float(middle.x), float(middle.y))));
            }
        // outside: the deck and tile under the mouse
        exteriorView::stackDeck exteriorHover;
        sf::Vector2i exteriorTile;
        if (showExterior && !guiWantsMouse)
        {
            const std::vector<exteriorView::stackDeck> stack = exteriorView::stackOf(here, HaxelPort.getCurrentLevel(), alongside, true, true);
            const exteriorView::hit under = exteriorView::pick(here, HaxelPort.getCurrentLevel(), stack,
                swing.placeAt(window.mapPixelToCoords(sf::Mouse::getPosition(window), window.getView())));
            exteriorHover = under.deck;
            exteriorTile = under.tile;
        }
        const float gap = 8.f * panelScale;
        float free = ImGui::GetIO().DisplaySize.y - gap;   // the bottom of what is still free there
        if (!showNav)
            nav.shut();
        if (selection.hasSelection())
            bodyDetails = false;
        // the details: the tile selected, or what was picked in the list or on the map. they scroll rather than leave no room
        // for a short list
        const float mostDetails = std::max(free - listTop - (showNav ? 200.f : 130.f) * panelScale - gap - (legendHeight > 0.f ? legendHeight + gap : 0.f), 120.f * panelScale);
        const uiTheme::pin detailsAt(free, true, mostDetails);
        if (showNav || bodyDetails)
            free = nav.drawPanel(universe, detailsAt, panelScale, fonts.panel) - gap;
        else if (selection.hasSelection())
        {
            const float edge = selection.draw(HaxelPort, power, &heat, &liquid, detailsAt, panelScale, fonts.panel, &items, &machines, &here.repairs,
                &you, universe.viewedNumber(), &here.mining, &here.limpets);
            if (edge >= 0.f)
                free = edge - gap;
        }
        if (nav.takeClosed())
            bodyDetails = false;
        // the open view's key
        const uiTheme::pin keyAt(free, true, FLT_MAX);
        const float underKey = free;
        if (showNav)
            ;
        else if (showExterior)
            free = exteriorView::drawLegend(HaxelPort, exteriorHover.body ? &exteriorHover : nullptr, keyAt, panelScale, fonts.panel) - gap;
        else if (showPowerView)
            free = powerView::drawLegend(power, keyAt, panelScale, fonts.panel) - gap;
        else if (showHeatView)
            free = thermalView::drawLegend(heat, keyAt, panelScale, fonts.panel) - gap;
        else if (showLiquidView)
            free = fluidView::drawLegend(liquid, keyAt, panelScale, fonts.panel) - gap;
        else if (showItemsView)
            free = logisticsView::drawLegend(items, keyAt, panelScale, fonts.panel, &machines) - gap;
        legendHeight = std::max(underKey - free - gap, 0.f);
        // the object list: a click shows what it is, a double click goes to it. in another region, that is on the sector map
        {
            const bool lit = showNav || bodyDetails;
            const float listBottom = std::min(free, listTop + (showNav ? 420.f : 330.f) * panelScale);
            const objectList::result done = objects.draw(universe, listTop, listBottom, panelScale, fonts.panel, lit ? nav.pickedBody(universe) : -1,
                lit ? nav.pickedRegion(universe) : -1, showNav ? std::function<void()>([&]() { nav.drawButtons(universe); }) : std::function<void()>(), 2);
            if (done.picked >= 0 || done.pickedRegion >= 0)
            {
                if (done.picked >= 0)
                    nav.pick(universe, done.picked);
                else
                    nav.pickRegion(universe, done.pickedRegion);
                selection.clear();
                bodyDetails = !showNav;
            }
            if (done.openedRegion >= 0)
                nav.showRegion(universe, done.openedRegion);
            else if (done.opened >= 0)
            {
                vessel& to = universe.at(done.opened);
                const vessel& near = universe.at(surroundingsOf::body(universe));
                if (showNav || to.region < 0 || to.region != near.region)
                    nav.showBody(universe, done.opened);
                else
                {
                    // the camera goes there, the player stays where it is (walking brings the screen back). what flies or floats
                    // is seen from outside, the player's own surroundings as it sees them
                    const bool yours = you.placed && done.opened == you.vessel;
                    setExterior(!yours && to.kind != bodyKind::station && to.kind != bodyKind::surface);
                    universe.requestView(done.opened);
                    if (yours)
                        to.layout.setCurrentLevel(you.deck);
                    centreOnShip = !yours;
                    cameraFollows = yours;
                    nav.pick(universe, done.opened);
                    selection.clear();
                    bodyDetails = true;
                }
            }
        }
        if (nav.takeWantMap() && !showNav)
        {
            bodyDetails = true;   // (what it was opened for stays picked)
            setNav(true);
        }
        if (!showNav)
            smallMap.draw(universe, columnBottom + gap, panelScale, fonts.panel);
        // the inventory (Tab)
        inventoryView::drawInventory(you, showInventory, panelScale, fonts.panel);
        // the nav map behind the GUI. "Go inside" closes it (the screen switches vessel at the start of the next frame);
        // while it is open the flying keys steer the picked ship
        if (showNav)
        {
            nav.draw(universe, panelScale, fonts.panel);
            if (pad.inUse())
                nav.drawPointer();
        }
        // a ship sent somewhere: the map stays open, and closing it goes to the ship, seen from outside on its way
        if (const int sent = nav.takeSent(); sent >= 0 && showNav)
            orderedShip = sent;
        if (nav.takeGoInside())
        {
            orderedShip = -1;   // (where to go was picked)
            setNav(false);
        }
        if (!showNav && shipView::drawStrip(universe, here, panelScale, fonts.panel, titleEnd))
            setNav(true);
        // "walk on it" on a terrain body: the player is put on its surface (the screen goes there with it)
        if (const int walkOn = nav.takeWalkOn(); walkOn >= 0 && walkOn < universe.count())
        {
            vessel& terrainBody = universe.at(walkOn);
            walking::ground onLand(*terrainBody.layout.getIsoLevel(0.f));
            onLand.land = terrainBody.ground.get();
            onLand.decks = terrainBody.layout.getLayerListSize();
            if (terrainBody.ground && you.placeOnLand(walkOn, onLand))
                cameraFollows = true;
        }
        nav.readControls(universe, showNav && window.hasFocus() && !ImGui::GetIO().WantTextInput);
        // the helm: the keys fly the ship while it is on screen (on the nav map they do as the map has it)
        if (helm.held() && !showNav)
        {
            const bool flies = helm.shipNumber() == universe.viewedNumber() && window.hasFocus() && !ImGui::GetIO().WantTextInput && !modifier;
            // (the controller flies it too: Shift and Ctrl are nothing to it)
            const bool padFlies = helm.shipNumber() == universe.viewedNumber() && !ImGui::GetIO().WantTextInput;
            if (!helm.update(universe, you, together(flies ? helmControl::keysDown() : manualControls(), padFlies ? pad.flying() : manualControls())))
                leaveHelm();
        }
        if (!showNav)
        {
            const bool wasHeld = helm.held();
            if (helm.drawPanel(universe, you, !HaxelPort.getBuildMode() && !blueprintMaker.active() && !deckTools.active(), panelScale, fonts.panel))
                takeHelm();
            else if (wasHeld && !helm.held())
                leaveHelm();
        }
        // which vessel is on screen
        // (and on a world with a day, its time of day)
        {
            const std::string where = here.name + (here.region >= 0 ? "  (" + universe.regionAt(here.region).name + ")" +
                (universe.regionAt(here.region).sun.moves() ? "  " + universe.regionAt(here.region).sun.clockText(simulation.getSimTime()) : std::string()) :
                "  (in transit to " + universe.regionAt(std::max(here.travel.to, 0)).name + ")");
            ImGui::PushFont(fonts.panel);
            const float x = handSlots.x + 8.f, high = ImGui::GetTextLineHeight() + 8.f;
            titleEnd = ImVec2(x + ImGui::CalcTextSize(where.c_str()).x + 12.f, 8.f + high);
            gui::label(ImVec2(x, 8.f), ImVec2(titleEnd.x - x, high), where, true);
            // the subfloor view: cables, pipes and tubes under the floor shown, and built and bulldozed there
            const char* const under = "UNDER THE FLOOR";
            if (subfloor::shown && !showExterior && !showNav)
                gui::label(ImVec2(x, 12.f + high), ImVec2(ImGui::CalcTextSize(under).x + 12.f, high), under, true);
            ImGui::PopFont();
        }
        // the Blueprints menu, and what the copy tool or placing is doing
        blueprintMaker.drawPanels(HaxelPort, textureMaster, panelScale, fonts.panel);
        if (blueprintMaker.current() == blueprintTool::mode::placing && (HaxelPort.getBuildMode() || deleteMode || repairMode || levelMode))
            leaveBuildModes();   // a blueprint picked from the menu while building: placing it wins
        // the Decks panel; a deck added or taken away renumbers them, so the selected tile goes
        if (deckTools.draw(HaxelPort, panelScale, fonts.panel))
            selection.clear();
        if (deckTools.active() && (HaxelPort.getBuildMode() || deleteMode || repairMode || levelMode || blueprintMaker.active()))
        {
            // an area tool just picked: it wins over building, bulldozing, repairing and copying
            if (HaxelPort.getBuildMode())
                HaxelPort.toggleBuildMode();
            deleteMode = false;
            repairMode = levelMode = false;
            blueprintMaker.stop();
        }
        // any tool picked while outside goes back inside to use it
        if (showExterior && (HaxelPort.getBuildMode() || deleteMode || repairMode || levelMode || blueprintMaker.active() || deckTools.active()))
            showExterior = false;

        // confirmation before loading, since loading replaces everything on screen
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14, 12));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8, 10));
        if (ImGui::BeginPopupModal("Load station?", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::Text("Load \"%s\"?", universe.home().layout.getStationName().c_str());
            ImGui::Text("This replaces the current station and its ships. Unsaved changes will be lost.");
            if (ImGui::Button("Load", ImVec2(120, 0)))
            {
                loadRequested = true;   // at the start of the next frame
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel", ImVec2(120, 0)))
                ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        ImGui::PopStyleVar(2);

        // a planet in sight of the ship on screen: where it is this frame
        const double lag = (1.0 - simulation.tickFraction()) * simulationManager::tickLength;
        const bool planetDrawn = !showNav && lighting.options.enabled && planets.ready();
        const planetView::look planet = planetDrawn ? planetView::lookOf(universe, here, lag) : planetView::look();
        planetView::place planetAt;
        if (planet.on)
        {
            planets.takePicture(window, universe, here, HaxelPort.getCurrentLevel(), planet, lighting.options);
            planetAt = planets.placeOf(universe, here, HaxelPort.getCurrentLevel(), planet, window.getView(), window.getSize(), turnedTo.lean);
        }
        // (near a planet at the end of its way, its sun is on the ship already)
        lighting::sunlight nearingSun;
        if (here.region < 0 && planet.on)
            nearingSun = planetView::sunOn(universe, planet);
        window.clear(sf::Color::Black);
        // the stars, behind everything (not from a cave, nor under a planet's sky)
        const bool starry = !showNav && !cave.in && (here.aloft() || shipView::inSpace(universe, here));
        stars.update(shipView::motionOf(here, turnedTo.lean), simulation.isPaused() ? 0.f : frameTime.asSeconds() * float(simulation.getSpeed()), window.getView(), window.getSize());
        if (starry)
            stars.draw(window);
        if (planet.on)
        {
            planets.drawGlobe(window, universe, planet, planetAt);
            planets.drawMarker(universe, planet, planetAt, panelScale);
        }
        lighting.overBackdrop = starry;
        HaxelPort.highlightAllTiles(sf::Color::White, here.ground != nullptr);
        // lights, heaters and other loads look as bright as the power they are getting (after the colour reset above,
        // before the cursor highlight below)
        power.update();
        powerView::applyDeviceShading(power, HaxelPort, HaxelPort.getCurrentLevel());

        // the tile under the mouse cursor: the one whose floor diamond the cursor is in (may be off the map). on a body with
        // terrain, the one whose drawn surface the cursor is over (its heights lift it up the screen)
        const sf::Vector2i mousePixel = sf::Mouse::getPosition(window);
        const sf::Vector2f mouseWorld = swing.placeAt(window.mapPixelToCoords(mousePixel, window.getView()));   // (on a ship as it is drawn)
        // out in the open on terrain (the player on its ground, not in a cave or a building): the whole stack is drawn, the ground uncut and
        // every deck built on of it and of the bodies beside it at its height. inside ships, stations and caves the view
        // stays cut at the shown deck
        // (under a roof, a floor on the deck above or a room with walls all round, is inside a building)
        auto underRoof = [&]() {
            here.roofs.update(here.layout, textureMaster, true);
            return here.roofs.over(you.deck, you.tile()) || (you.deck + 1 < here.layout.getLayerListSize() &&
                here.layout.getIsoLevel(float(you.deck + 1))->hasFloor(you.tile()));
        };
        const bool outdoors = here.ground && you.placed && you.vessel == universe.viewedNumber() &&
            !here.ground->inCave(you.tile().x, you.tile().y, you.height) && !underRoof();
        const bool wholeStack = outdoors || showExterior;   // (O: anywhere, and in space)
        const bool fullView = uncutView || wholeStack;
        const sf::Vector2i hoveredTile = here.ground ? pickOnTerrain(*HaxelPort.getCurrentIsoLevel(), *here.ground, mouseWorld, HaxelPort.getCurrentLevel(), fullView) :
            HaxelPort.getCurrentIsoLevel()->tileAtWorld(mouseWorld);
        const bool hoveredInLevel = !showNav && HaxelPort.getCurrentIsoLevel()->isInLevel(hoveredTile);
        // a tile of one of them under the mouse, where this one has nothing: a click goes to it (and selects the tile)
        if (!showNav && !showExterior && !guiWantsMouse)
        {
            isometricLevel& shownLevel = *HaxelPort.getCurrentIsoLevel();
            const bool mine = shownLevel.isInLevel(hoveredTile) && shownLevel.inArea(hoveredTile) &&
                shownLevel.levelTiles[size_t(shownLevel.coords2TileIndex(hoveredTile.x, hoveredTile.y))].hasAnything();
            for (const besideVessel& b : alongside)
            {
                const int theirDeck = HaxelPort.getCurrentLevel() - b.deckOffset;
                if (mine || theirDeck < 0 || theirDeck >= b.other->layout.getLayerListSize())
                    continue;
                isometricLevel& theirs = *b.other->layout.getIsoLevel(float(theirDeck));
                const sf::Vector2i at = hoveredTile - b.offset;
                if (!theirs.isInLevel(at) || !theirs.inArea(at) || !theirs.levelTiles[size_t(theirs.coords2TileIndex(at.x, at.y))].hasAnything())
                    continue;
                ImGui::PushFont(fonts.panel);
                ImGui::BeginTooltip();
                ImGui::Text("%s", b.other->name.c_str());
                ImGui::EndTooltip();
                ImGui::PopFont();
                if (leftClicked)
                {
                    goSeamlessly(here, *b.other, b.offset, b.deckOffset);
                    selectAfterSwitch = !HaxelPort.getBuildMode() && !deleteMode && !repairMode && !levelMode && !blueprintMaker.active() && !deckTools.active();
                    selectLevel = theirDeck;
                    selectTile = at;
                    leftClicked = false;   // (used: nothing is built or selected here)
                }
                break;
            }
        }
        // the copy tool's drag, or a click placing a copy or blueprint; the tiles it has selected tinted
        blueprintMaker.update(HaxelPort, hoveredTile, hoveredInLevel, leftClicked, sf::Mouse::isButtonPressed(sf::Mouse::Left), guiWantsMouse);
        blueprintMaker.highlight(HaxelPort, hoveredTile, hoveredInLevel);
        // the deck area tools' drag
        deckTools.update(HaxelPort, hoveredTile, hoveredInLevel, leftClicked, sf::Mouse::isButtonPressed(sf::Mouse::Left), guiWantsMouse);
        deckTools.highlight(HaxelPort, hoveredTile, hoveredInLevel);

        if (HaxelPort.getBuildMode() == true || deleteMode)
        {
            const sf::Vector2f tileCoords(hoveredTile);
            if (HaxelPort.getBuildMode() == true)
            {
                buildBar.draw(&textureMaster, HaxelPort.getHeading());
                std::string screenPos = std::to_string(mousePixel.x) + ","+ std::to_string(mousePixel.y);
                gui::label(ImVec2(160, column + 164), ImVec2(67.2f, 18), screenPos);
                gui::label(ImVec2(160, column + 184), ImVec2(67.2f, 18), hoveredInLevel ? std::to_string(hoveredTile.x) + "," + std::to_string(hoveredTile.y) : "-");
            }
            if (hoveredInLevel)
                HaxelPort.highlightTile(tileCoords, deleteMode ? sf::Color::Yellow : sf::Color::Red);
            if (!guiWantsMouse && leftClicked && hoveredInLevel)
            {
                if (deleteMode)
                {
                    HaxelPort.getCurrentIsoLevel()->removeTopObjectFromTile(tileCoords, subfloor::shown);   // the subfloor view: what runs under the floor
                }
                else
                {
                    //HaxelPort.getCurrentIsoLevel()->printTileInfo(tileCoords);
                    // the selected item as turned by R, with its shape if it is a cable or pipe
                    // (in the subfloor view, under the floor: only cables, pipes and item tubes go there)
                    const std::string key = buildBar.placementKey();
                    if (!key.empty() && here.kind == bodyKind::asteroid)
                        buildBar.warnAt(tileCoords, "nothing is built on an asteroid");   // (solid rock, and no EVA yet)
                    else if (!key.empty() && !buildBar.placesHere())
                        buildBar.warnAt(tileCoords, "only cables, pipes and item tubes go under the floor");
                    else if (!key.empty() && HaxelPort.getCurrentIsoLevel()->waterUnder(hoveredTile))
                        buildBar.warnAt(tileCoords, "nothing is built on water");
                    else if (!key.empty() && HaxelPort.getCurrentIsoLevel()->rockIn(hoveredTile))
                        buildBar.warnAt(tileCoords, "rock is in the way on this deck: level the ground first");
                    else if (!key.empty() && !HaxelPort.getCurrentIsoLevel()->addObjectToTile(tileCoords, key, buildBar.placementSettings()))
                        buildBar.warnAt(tileCoords, subfloor::shown ? "a cable, pipe or tube goes under a floor, one of each to a tile" :
                            blockedMessageFor(key));   // refused: say why next to the tile
                }
            }
        }
        // the repair tool: the tile (or the area dragged over) tinted, what is damaged under the mouse, and on letting go
        // everything damaged there marked for repair (with Shift: the repairs there called off)
        if (repairMode && !showNav && !showExterior)
        {
            const int level = HaxelPort.getCurrentLevel();
            const bool cancelling = sf::Keyboard::isKeyPressed(sf::Keyboard::LShift) || sf::Keyboard::isKeyPressed(sf::Keyboard::RShift);
            if (!guiWantsMouse && leftClicked && hoveredInLevel)
            {
                repairDragging = true;
                repairFrom = hoveredTile;
            }
            const sf::Vector2i to = hoveredInLevel ? hoveredTile : repairFrom;
            const sf::Color tint = cancelling ? sf::Color(255, 140, 140) : sf::Color(120, 255, 150);
            if (repairDragging)
            {
                for (int y = std::min(repairFrom.y, to.y); y <= std::max(repairFrom.y, to.y); y++)
                    for (int x = std::min(repairFrom.x, to.x); x <= std::max(repairFrom.x, to.x); x++)
                        HaxelPort.highlightTile(sf::Vector2f(float(x), float(y)), tint);
                if (!sf::Mouse::isButtonPressed(sf::Mouse::Left))
                {
                    repairDragging = false;
                    if (cancelling)
                    {
                        for (int y = std::min(repairFrom.y, to.y); y <= std::max(repairFrom.y, to.y); y++)
                            for (int x = std::min(repairFrom.x, to.x); x <= std::max(repairFrom.x, to.x); x++)
                                here.repairs.cancel(level, { x, y });
                        contentWindow.notice("repairs called off there", false);
                    }
                    else
                    {
                        const int marked = here.repairs.markArea(level, repairFrom, to);
                        contentWindow.notice(marked > 0 ? std::to_string(marked) + (marked == 1 ? " thing" : " things") + " marked for repair" :
                            "nothing there needs repairing (or it is marked already)", false);
                    }
                }
            }
            else if (hoveredInLevel && !guiWantsMouse)
            {
                HaxelPort.highlightTile(sf::Vector2f(hoveredTile), tint);
                // what is damaged on the tile, and what mending it takes
                std::vector<std::string> lines;
                isometricLevel& shown = *HaxelPort.getCurrentIsoLevel();
                shown.levelTiles[size_t(shown.coords2TileIndex(hoveredTile.x, hoveredTile.y))].forEachObject([&](tileObject* _o) {
                    const tileObject& thing = _o->machine();
                    if (!thing.type || thing.damage() <= 0.0)
                        return;
                    char text[200];
                    snprintf(text, sizeof(text), "%s: %s %.0f%%%s - %s", thing.type->name.c_str(), thing.broken() ? "broken" : "damaged",
                        100.0 * thing.damage(), here.repairs.marked(&thing) ? " (being repaired)" : "", repairSystem::costText(thing, true).c_str());
                    if (std::find(lines.begin(), lines.end(), std::string(text)) == lines.end())
                        lines.push_back(text);
                });
                if (!lines.empty())
                {
                    ImGui::PushFont(fonts.panel);
                    ImGui::BeginTooltip();
                    for (const std::string& line : lines)
                        ImGui::TextUnformatted(line.c_str());
                    ImGui::EndTooltip();
                    ImGui::PopFont();
                }
            }
        }
        // the levelling tool: the tile (or the area dragged over) tinted, what levelling the tile under the mouse takes,
        // and on letting go the terrain there marked to be levelled (with Shift: called off)
        if (levelMode && !showNav && !showExterior && here.ground)
        {
            const bool cancelling = sf::Keyboard::isKeyPressed(sf::Keyboard::LShift) || sf::Keyboard::isKeyPressed(sf::Keyboard::RShift);
            if (!guiWantsMouse && leftClicked && hoveredInLevel)
            {
                levelDragging = true;
                levelFrom = hoveredTile;
            }
            const sf::Vector2i to = hoveredInLevel ? hoveredTile : levelFrom;
            const sf::Color tint = cancelling ? sf::Color(255, 140, 140) : sf::Color(255, 210, 120);
            // a tile outlined on the ground's surface as it is drawn (the decks over terrain are bare: a tile's tint
            // wouldn't show), filled faintly; _strong for the area being marked
            ImDrawList* overGround = ImGui::GetBackgroundDrawList();
            auto outline = [&](sf::Vector2i _tile, sf::Color _colour, bool _strong) {
                sf::Vector2f c[4];
                if (!terrainTileOnScreen(*HaxelPort.getCurrentIsoLevel(), *here.ground, _tile, HaxelPort.getCurrentLevel(), fullView, c))
                    return;
                ImVec2 p[4];
                for (int k = 0; k < 4; k++)
                {
                    const sf::Vector2i px = window.mapCoordsToPixel(c[k], window.getView());
                    p[k] = ImVec2(float(px.x), float(px.y));
                }
                overGround->AddQuadFilled(p[0], p[1], p[2], p[3], IM_COL32(_colour.r, _colour.g, _colour.b, _strong ? 70 : 35));
                overGround->AddQuad(p[0], p[1], p[2], p[3], IM_COL32(_colour.r, _colour.g, _colour.b, _strong ? 230 : 140), _strong ? 2.f : 1.f);
            };
            for (const levelJob& job : here.levelling.jobs())
                outline(job.tile, sf::Color(255, 190, 50), false);
            if (levelDragging)
            {
                for (int y = std::min(levelFrom.y, to.y); y <= std::max(levelFrom.y, to.y); y++)
                    for (int x = std::min(levelFrom.x, to.x); x <= std::max(levelFrom.x, to.x); x++)
                        outline({ x, y }, tint, true);
                if (!sf::Mouse::isButtonPressed(sf::Mouse::Left))
                {
                    levelDragging = false;
                    if (cancelling)
                    {
                        for (int y = std::min(levelFrom.y, to.y); y <= std::max(levelFrom.y, to.y); y++)
                            for (int x = std::min(levelFrom.x, to.x); x <= std::max(levelFrom.x, to.x); x++)
                                here.levelling.cancel({ x, y });
                        contentWindow.notice("levelling called off there", false);
                    }
                    else
                    {
                        here.levelling.takeProblem();
                        const int marked = here.levelling.markArea(levelFrom, to);
                        const std::string why = here.levelling.takeProblem();
                        contentWindow.notice(marked > 0 ? std::to_string(marked) + (marked == 1 ? " tile" : " tiles") + " marked for levelling" :
                            "nothing there to level" + (why.empty() ? std::string(" (flat at a deck, or marked already)") : ": " + why), false);
                    }
                }
            }
            else if (hoveredInLevel && !guiWantsMouse)
            {
                outline(hoveredTile, tint, true);
                // what levelling the tile takes now
                std::vector<std::string> lines;
                if (!here.ground->inside(hoveredTile.x, hoveredTile.y) || !here.ground->hasGround(hoveredTile.x, hoveredTile.y))
                    lines.push_back("no ground here");
                else if (here.levelling.level(hoveredTile))
                    lines.push_back("level at deck " + std::to_string(here.ground->corner(hoveredTile.x, hoveredTile.y) / terrainTuning::stepsPerDeck));
                else
                {
                    const levelPlan p = here.levelling.plan(hoveredTile);
                    if (!p.problem.empty())
                        lines.push_back("can't level this: " + p.problem);
                    else
                    {
                        lines.push_back("level to deck " + std::to_string(p.height / terrainTuning::stepsPerDeck) + (here.levelling.marked(hoveredTile) ? " (marked)" : ""));
                        for (const levelPlan::move& m : p.moves)
                        {
                            const materialInfo* mat = findMaterial(m.material);
                            char text[160];
                            snprintf(text, sizeof(text), "%s %.1f t of %s (%.1f t in store)", m.cut ? "cuts" : "fills with", m.kg / 1000.0,
                                mat ? mat->name.c_str() : m.material.c_str(), here.levelling.inStore(m.material) / 1000.0);
                            lines.push_back(text);
                        }
                    }
                }
                ImGui::PushFont(fonts.panel);
                ImGui::BeginTooltip();
                for (const std::string& line : lines)
                    ImGui::TextUnformatted(line.c_str());
                ImGui::EndTooltip();
                ImGui::PopFont();
            }
        }
        buildBar.drawWarning(window, HaxelPort.getCurrentIsoLevel());
        // F6: the content files' items, materials and problems; and the notice after an F5 reload
        contentWindow.draw(&textureMaster, panelScale, fonts.panel);
        editor.draw(HaxelPort, textureMaster, contentWindow, panelScale, fonts.panel);
        // the sun of the region on screen (the panel can change it)
        lighting.sun = universe.viewed().region >= 0 ? &universe.regionAt(universe.viewed().region).sun : here.region < 0 && planet.on ? &nearingSun : nullptr;
        lighting.gameSeconds = simulation.getSimTime();
        lighting.air = universe.airOf(universe.viewed().region);
        lighting.drawPanel(showLightingPanel, panelScale, fonts.panel);

        // the electrical network: catch up straight away if anything was built, bulldozed or set this frame (the
        // tick may be paused)
        power.update();
        liquid.update();
        heat.update();
        items.update();
        machines.update();
        // when not building or bulldozing, a click selects a tile (and opens its panel); a click off the map clears it
        // outside, a click on a deck goes inside to it, with the tile clicked selected
        if (showExterior && leftClicked && !guiWantsMouse && exteriorHover.body)
        {
            showExterior = false;
            if (exteriorHover.body == &here)
            {
                showDeckSteady(exteriorHover.deck);
                selection.select(exteriorHover.deck, exteriorTile);
            }
            else
            {
                goSeamlessly(here, *exteriorHover.body, exteriorHover.offset, HaxelPort.getCurrentLevel() - exteriorHover.below - exteriorHover.deck, exteriorHover.deck);
                selectAfterSwitch = true;
                selectLevel = exteriorHover.deck;
                selectTile = exteriorTile;
            }
        }
        else if (leftClicked && !guiWantsMouse && !HaxelPort.getBuildMode() && !deleteMode && !repairMode && !levelMode && !blueprintMaker.active() && !deckTools.active() && !showExterior && !showNav)
        {
            if (hoveredInLevel)
                selection.select(HaxelPort.getCurrentLevel(), hoveredTile);
            else
                selection.clear();
        }
        if (showExterior || showNav)
            ;   // the views are of the deck shown, not the outside or the map
        else if (showPowerView)
            powerView::drawOverlay(power, HaxelPort.getCurrentLevel(), HaxelPort.getCurrentIsoLevel(), window, powerAnimationSeconds);
        else if (showHeatView)
            thermalView::drawOverlay(heat, HaxelPort.getCurrentLevel(), HaxelPort.getCurrentIsoLevel(), window);
        else if (showLiquidView)
            fluidView::drawOverlay(liquid, HaxelPort.getCurrentLevel(), HaxelPort.getCurrentIsoLevel(), window, powerAnimationSeconds, fonts.panel);
        else if (showItemsView)
            logisticsView::drawOverlay(items, HaxelPort.getCurrentLevel(), HaxelPort.getCurrentIsoLevel(), window, powerAnimationSeconds, fonts.panel,
                &machines);
        if (!showExterior && !showNav)
        {
            selection.drawOutline(HaxelPort, HaxelPort.getCurrentLevel(), window);
            // where the deck can be built, and the hull of the deck below
            if (!underWay)
                decks::drawGuides(window, HaxelPort, deckTools.current() == deckPanel::tool::grow);
        }

        if (HaxelPort.getDebugMode() == true)
        {
            gui::label(ImVec2(60, column + 234), ImVec2(67.2f, 18), "FPS: " + std::to_string(fps.getFPS()));
            // debug options (only shown in debug mode)
            gui::toggleButton("tilePosDebug", "Tile\nPos", ImVec2(132, column + 230), showTilePositions);
            if (showTilePositions)
                HaxelPort.getCurrentIsoLevel()->drawTilePositionDebug(window);
            gui::toggleButton("powerNetDebug", "Power\nNet", ImVec2(184, column + 230), showPowerNetwork);
            // straight to a planet: a ship (the player in it) jumped there for free and set down on its flat ground
            {
                ImGui::PushFont(fonts.panel);
                ImGui::SetNextWindowPos(ImVec2(236.f, column + 280.f), ImGuiCond_Always);
                ImGui::Begin("##debugLand", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                    ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav);   // (no controller buttons here)
                // the player put on what is being looked at, in any region: what is picked on the map or in the list, else the
                // body on screen (near the tile selected on it)
                ImGui::TextUnformatted("DEBUG: TELEPORT");
                const bool byPick = showNav || bodyDetails;
                const int lookedAt = byPick ? nav.pickedBody(universe) : universe.viewedNumber();
                ImGui::BeginDisabled(lookedAt < 0);
                if (ImGui::Button((lookedAt < 0 ? std::string("Pick a ship, station or site") : "Teleport to " + universe.at(lookedAt).name).append("###teleport").c_str()))
                {
                    std::string why;
                    const bool near = !byPick && selection.hasSelection();
                    const sf::Vector2i tile = selection.tile();
                    const int deck = near ? selection.level() : lookedAt == universe.viewedNumber() ? HaxelPort.getCurrentLevel() : 0;
                    if (universe.debugTeleport(lookedAt, deck, near ? &tile : nullptr, &why))
                    {
                        if (helm.held())
                            leaveHelm();
                        orderedShip = -1;
                        setNav(false);
                        setExterior(false);
                        universe.at(lookedAt).layout.setCurrentLevel(you.deck);
                        universe.requestView(lookedAt);
                        centreOnShip = false;
                        cameraFollows = true;
                        contentWindow.notice("teleported to " + universe.at(lookedAt).name, false);
                    }
                    else
                        contentWindow.notice("can't teleport there: " + why, true);
                }
                ImGui::EndDisabled();
                ImGui::Separator();
                ImGui::TextUnformatted("DEBUG: LAND ON A PLANET");
                for (const regionKindInfo& kind : regionKindCatalogue())
                {
                    if (!kind.hasSurface)
                        continue;
                    if (ImGui::Button(("Land on " + kind.name + "##land_" + kind.key).c_str()))
                    {
                        std::string why;
                        const int ship = universe.debugLand(kind, &why);
                        if (ship < 0)
                            contentWindow.notice("can't land there: " + why, true);
                        else
                        {
                            orderedShip = -1;
                            setNav(false);
                            setExterior(false);
                            you.placeAtStart(ship, 0, *universe.at(ship).layout.getIsoLevel(0.f));
                            cameraFollows = true;
                            universe.requestView(ship);
                            contentWindow.notice(universe.at(ship).name + " landed on " + universe.regionAt(universe.at(ship).region).name +
                                ": walk out of the ship onto the ground", false);
                        }
                    }
                }
                ImGui::End();
                ImGui::PopFont();
            }
            if (showPowerNetwork)
            {
                const tileNetwork& wiring = power.network();
                drawNetworkDebug(wiring, HaxelPort.getCurrentLevel(), HaxelPort.getCurrentIsoLevel(), window);
                gui::label(ImVec2(236, column + 234), ImVec2(400, 18), "electrical: " + std::to_string(wiring.nodes().size()) + " nodes, " +
                    std::to_string(wiring.edges().size()) + " links, " + std::to_string(wiring.islands().size()) + " networks, " +
                    std::to_string(powerView::countLiveNetworks(power)) + " live (all levels)");
                const double joulesPerKWh = 3.6e6;
                gui::label(ImVec2(236, column + 254), ImVec2(400, 18), "energy so far: generated " +
                    to_string_with_precision(power.energy().generatedJoules / joulesPerKWh, 3) + " kWh, used " +
                    to_string_with_precision(power.energy().consumedJoules / joulesPerKWh, 3) + " kWh, cables " +
                    to_string_with_precision(power.energy().lostJoules / joulesPerKWh, 3) + " kWh");
            }
        }
        // generator warnings show all the time, on top of the power view; the inspector follows the mouse in the
        // power view (or the debug wiring view)
        if (!showNav)
            powerView::drawAlerts(power, HaxelPort.getCurrentLevel(), HaxelPort.getCurrentIsoLevel(), window, fonts.panel);
        if (showExterior || showNav)
            ;
        else if ((showPowerView || (HaxelPort.getDebugMode() && showPowerNetwork)) && !guiWantsMouse && hoveredInLevel)
            powerView::drawInspector(power, HaxelPort.getCurrentLevel(), hoveredTile, fonts.panel);
        else if (showHeatView && !guiWantsMouse && hoveredInLevel)
            thermalView::drawInspector(heat, HaxelPort.getCurrentLevel(), hoveredTile, fonts.panel, HaxelPort.getHeading());
        else if (showLiquidView && !guiWantsMouse && hoveredInLevel)
            fluidView::drawInspector(liquid, HaxelPort.getCurrentLevel(), hoveredTile, fonts.panel, HaxelPort.getHeading());
        else if (showItemsView && !guiWantsMouse && hoveredInLevel)
            logisticsView::drawInspector(items, HaxelPort.getCurrentLevel(), hoveredTile, fonts.panel);
        gui::label(ImVec2(13, column + 70), ImVec2(30, 18), std::to_string(HaxelPort.getCurrentLevel()), true);
        // what is being repaired on the deck shown: a bar for how far each has mended (amber, and what it waits for, when
        // it is short of something)
        if (!showExterior && !showNav && !here.repairs.jobs().empty())
        {
            ImDrawList* draw = ImGui::GetBackgroundDrawList();
            isometricLevel& shown = *HaxelPort.getCurrentIsoLevel();
            const float zoom = float(window.getSize().x) / window.getView().getSize().x;
            ImGui::PushFont(fonts.panel);
            for (const repairJob& job : here.repairs.jobs())
            {
                if (job.level != HaxelPort.getCurrentLevel())
                    continue;
                const sf::Vector2i at = window.mapCoordsToPixel(shown.tileCentreWorld(sf::Vector2f(job.tile)), window.getView());
                const float w = 30.f * zoom, h = std::max(3.f, 4.f * zoom);
                const ImVec2 lo(float(at.x) - w * 0.5f, float(at.y) - h * 0.5f), hi(float(at.x) + w * 0.5f, float(at.y) + h * 0.5f);
                const bool waiting = !job.waitingFor.empty();
                draw->AddRectFilled(lo, hi, IM_COL32(20, 20, 20, 200));
                draw->AddRectFilled(lo, ImVec2(lo.x + w * float(1.0 - job.object->damage()), hi.y), waiting ? IM_COL32(255, 190, 50, 255) : IM_COL32(110, 235, 130, 255));
                draw->AddRect(lo, hi, IM_COL32(0, 0, 0, 255));
                if (waiting && zoom > 0.6f)
                {
                    const materialInfo* m = findMaterial(job.waitingFor);
                    const std::string text = "needs " + (m ? m->name : job.waitingFor);
                    draw->AddText(ImVec2(lo.x, hi.y + 2.f), IM_COL32(255, 190, 50, 255), text.c_str());
                }
            }
            ImGui::PopFont();
        }

        // the terrain being levelled: a bar on each marked tile for how far it has gone (amber, and what it waits for,
        // when it is short of something or has no room for what it cuts)
        if (!showExterior && !showNav && !here.levelling.jobs().empty())
        {
            ImDrawList* draw = ImGui::GetBackgroundDrawList();
            isometricLevel& shown = *HaxelPort.getCurrentIsoLevel();
            const float zoom = float(window.getSize().x) / window.getView().getSize().x;
            ImGui::PushFont(fonts.panel);
            bool first = true;
            for (const levelJob& job : here.levelling.jobs())
            {
                const sf::Vector2i at = window.mapCoordsToPixel(shown.tileCentreWorld(sf::Vector2f(job.tile)), window.getView());
                const float w = 30.f * zoom, h = std::max(3.f, 4.f * zoom);
                const ImVec2 lo(float(at.x) - w * 0.5f, float(at.y) - h * 0.5f), hi(float(at.x) + w * 0.5f, float(at.y) + h * 0.5f);
                const bool waiting = !job.waitingFor.empty();
                draw->AddRectFilled(lo, hi, IM_COL32(20, 20, 20, first ? 200 : 110));
                draw->AddRectFilled(lo, ImVec2(lo.x + w * float(job.progress()), hi.y), waiting ? IM_COL32(255, 190, 50, 255) : IM_COL32(110, 235, 130, 255));
                draw->AddRect(lo, hi, IM_COL32(0, 0, 0, 255));
                if (waiting && zoom > 0.6f)
                {
                    const materialInfo* m = findMaterial(job.waitingFor);
                    const std::string name = m ? m->name : job.waitingFor;
                    const std::string text = job.waitingForRoom ? "no room for " + name : "needs " + name;
                    draw->AddText(ImVec2(lo.x, hi.y + 2.f), IM_COL32(255, 190, 50, 255), text.c_str());
                }
                first = false;
            }
            ImGui::PopFont();
        }
        // a levelling job dropped as it came to start (something built in the way since it was marked)
        if (!levelDragging)
            if (const std::string why = here.levelling.takeProblem(); !why.empty())
                contentWindow.notice("levelling stopped: " + why, true);

        // cables and pipes show arms only towards what they link to: redo their art whenever the station changes
        if (HaxelPort.getRevision() != here.lineArtRevision)
        {
            lineArt::update(HaxelPort, textureMaster);
            here.lineArtRevision = HaxelPort.getRevision();
        }
        // the bodies beside the one on screen: their line pieces kept up to date as its own are
        for (const besideVessel& b : alongside)
        {
            if (b.other->layout.getRevision() != b.other->lineArtRevision)
            {
                lineArt::update(b.other->layout, textureMaster);
                b.other->lineArtRevision = b.other->layout.getRevision();
            }
        }
        if (showNav)
            ;   // the nav map is drawn with the GUI
        else
        {
            // the deck, and the deck level with it on each vessel beside it (moved onto its grid): those behind the dock
            // first, those in front after. outside (O, or out in the open) the whole stack. lit (F9), or as the art is drawn
            const int deck = HaxelPort.getCurrentLevel();
            // in a cave or not: the uncut view off going in and back as it was coming out; the fade towards the cave
            {
                const vessel* on = you.placed && you.vessel >= 0 && you.vessel < universe.count() ? &universe.at(you.vessel) : nullptr;
                const bool inCave = on && on->ground && on->ground->inCave(you.tile().x, you.tile().y, you.height);
                if (inCave && !cave.in)
                {
                    cave.uncutBefore = uncutView;
                    uncutView = false;
                }
                else if (!inCave && cave.in)
                    uncutView = cave.uncutBefore;
                cave.in = inCave;
                if (inCave && (cave.body != on || cave.tile != you.tile() || std::abs(cave.height - you.height) > 0.25))
                {
                    cave.body = on;
                    cave.tile = you.tile();
                    cave.height = you.height;
                    cave.keep = on->ground->caveAround(you.tile().x, you.tile().y, you.height);
                }
                const float step = frameTime.asSeconds() / caveFadeSeconds;
                cave.fade = inCave && !showExterior ? std::min(1.f, cave.fade + step) : std::max(0.f, cave.fade - step);
                if (cave.fade <= 0.f)
                    cave.body = nullptr;
            }
            static const std::vector<char> keepAll;
            auto caveFadeOf = [&](vessel& _body) {
                if (&_body == cave.body && cave.fade > 0.f)
                    _body.groundMesh.setFade(cave.keep, cave.fade);
                else
                    _body.groundMesh.setFade(keepAll, 0.f);
            };
            // roofs go on when the stack is seen from outside, but not out on the ground while building or with a view on: the
            // rooms are being worked in
            const bool roofed = showExterior || (outdoors && !HaxelPort.getBuildMode() && !deleteMode && !repairMode && !levelMode &&
                !blueprintMaker.active() && !deckTools.active() && !showPowerView && !showHeatView && !showLiquidView && !showItemsView);
            // the deck, and each body beside it at this height (or the whole stack), on one grid, drawn row by row of it together
            if (here.region >= 0)
                universe.clearGrounds(here.region);   // (no stones where something was just built, though time is stopped)
            // (and what is flying near it, or it is flying past: where it really is)
            const surroundings::scene about = surroundings::around(universe, here, deck, wholeStack, roofed, fullView,
                planet.on ? planetAt.ground : window.getView(), lag, lighting.options.enabled, swing.by);
            const std::vector<exteriorView::stackDeck> stack = exteriorView::stackOf(here, deck, about.together, wholeStack, roofed);
            std::vector<lighting::deck> shown = exteriorView::toDraw(here, deck, stack, wholeStack, fullView);
            if (underWay)
                for (lighting::deck& d : shown)
                    d.builtOnly = true;
            for (const exteriorView::stackDeck& d : stack)
                if (d.ground)
                    caveFadeOf(*d.body);
            // the player, on whichever of them it stands on: drawn among its tiles (after the last tile it is over, the
            // front walls of those tiles over it), its lens on the side it faces; lit by its own maps, its torch shining ahead
            int yourShown = -1;
            for (size_t k = 0; k < shown.size(); k++)
                if (you.placed && youArt.ready() && universe.numberOf(*stack[k].body) == you.vessel && shown[k].levelIndex == you.deck)
                    yourShown = int(k);
            const bool youHere = yourShown >= 0;
            isometricLevel& yourDeck = *shown[size_t(std::max(yourShown, 0))].level;
            sf::Sprite youSprite;
            deckFigure youFigure;
            lighting::figure youLit;
            if (youHere)
            {
                // standing on terrain: its surface is above the deck's floor by the height (its half steps) it stands at
                const double standing = stack[size_t(yourShown)].body->ground ? you.height : 0.0;   // (the floor it is on: the surface, or a cave's)
                const sf::Vector2f lift(0.f, float(standing - double(you.deck * terrainTuning::stepsPerDeck)) * terrainTuning::stepPx);
                youSprite.setTexture(youArt.colours);
                sf::Vector2f facing = turning::turned(you.facing, yourDeck.getHeading());
                if (swing.on())
                    facing = sf::Vector2f(facing.x * std::cos(swing.by) - facing.y * std::sin(swing.by), facing.x * std::sin(swing.by) + facing.y * std::cos(swing.by));
                youSprite.setTextureRect(playerArt::frameRect(playerArt::frameFor(facing)));
                youSprite.setOrigin(playerArt::baseX, playerArt::baseY);
                youSprite.setPosition(yourDeck.tileCentreWorld(you.position) - lift);
                youFigure.drawable = &youSprite;
                youFigure.over = walking::tilesUnder(yourDeck, you.position, player::radius);
                youFigure.after = youFigure.over.empty() ? you.tile() : youFigure.over.back();
                youLit.sprite = &youSprite;
                youLit.normals = &youArt.normals;
                youLit.glow = you.torch ? &youArt.glowLit : &youArt.glowDark;
                youLit.tile = you.tile();
                youLit.after = youFigure.after;
                youLit.over = youFigure.over;
                youLit.stands = lift.y;
                youLit.torchFloor = yourDeck.tileCentreWorld(you.position + you.facing * player::radius) - lift;
                youLit.torchHeight = playerArt::lensHeight;
                const sf::Vector2f faces = turning::turned(you.facing, yourDeck.getHeading());
                youLit.torchWay = sf::Vector2f(faces.x - faces.y, (faces.x + faces.y) * 0.5f);
                youLit.torchReach = you.torch ? player::torchReach : 0.f;
                youLit.torchHalfAngle = player::torchHalfAngle;
            }
            if (youHere)
                shown[size_t(yourShown)].figures.push_back(&youLit);
            // (on a world with a day, the sun or the night lights the outside)
            const bool ownDay = here.region >= 0 && universe.regionAt(here.region).sun.moves();
            lighting.outside = showExterior && (!ownDay || here.aloft());
            lighting.outsideShare = ownDay ? planetView::spaceShare(planet) : 1.f;
            const bool viewOn = !showExterior && (showPowerView || showHeatView || showLiquidView || showItemsView);
            // (coming down to a planet its ground is still small, and its air comes with it)
            const sf::View shipsView = window.getView();
            if (planet.on)
            {
                window.setView(planetAt.ground);
                if (here.aloft())
                {
                    const float share = planetView::painter::airShare(planet, planetAt);
                    lighting.air.all *= share;
                    lighting.air.low *= share;
                    lighting.air.rain *= share;
                }
            }
            roundAbout.draw(window, about, false, lighting, frameTime.asSeconds(), simulation.isPaused());
            if (planet.on)
            {
                window.setView(shipsView);
                planets.drawLand(window, universe, here, planet, planetAt);
            }
            lighting.casters = about.casters;
            lighting.overGround = about.overGround;
            lighting.floorOverGround = about.floorOverGround;
            lighting.overBackdrop = starry || !about.apart.empty();
            lighting.turn = lighting::swing();
            if (swing.on() && surroundings::keepTurning(lighting, here, deck, wholeStack, roofed, fullView, swing.by))
                lighting.turn = swing;
            else if (swing.on())
                swingRefused = HaxelPort.getRevision();
            const bool drawnLit = lighting.draw(window, shown, frameTime.asSeconds(), simulation.isPaused(), viewOn);
            if (!drawnLit)
            {
                std::vector<gridDeck> together;
                for (size_t k = 0; k < shown.size(); k++)
                    together.push_back({ shown[k].level, shown[k].offset, shown[k].moved, shown[k].builtOnly, int(k) == yourShown ? &youFigure : nullptr, shown[k].ground });
                drawDecksTogether(window, together);
            }
            if (planet.on && drawnLit)
                planets.drawHeat(window, universe, planet, lighting.covered());
            roundAbout.draw(window, about, true, lighting, frameTime.asSeconds(), simulation.isPaused());
        }
        // the mining lasers' beams, over the decks (this body's, and those beside it)
        if (!showNav && !here.aloft())
        {
            const isometricLevel& shownLevel = *HaxelPort.getCurrentIsoLevel();
            const float beamTime = float(std::fmod(universe.gameSeconds(), 1000.0));
            miningView::draw(window, shownLevel, HaxelPort.getCurrentLevel(), here.mining, { 0, 0 }, 0, fullView, beamTime);
            for (const besideVessel& b : alongside)
                miningView::draw(window, shownLevel, HaxelPort.getCurrentLevel(), b.other->mining, b.offset, b.deckOffset, fullView, beamTime);
            // and the loose pieces and limpets flying about
            miningView::drawLoose(window, textureMaster, universe, here, HaxelPort.getCurrentLevel(), fullView, float(simulation.tickFraction()), lighting.options.enabled);
        }
        // in build mode, a see-through copy of what a click would place, turned as R has set it
        if (HaxelPort.getBuildMode() && hoveredInLevel && !guiWantsMouse)
            buildBar.drawGhost(window, HaxelPort.getCurrentIsoLevel(), hoveredTile, &textureMaster);
        // placing a copy or blueprint: a see-through copy of it under the mouse
        blueprintMaker.drawGhost(window, HaxelPort, textureMaster, hoveredTile, hoveredInLevel && !guiWantsMouse);
        // the GUI last, on top: glowing with faint scanlines when the screen effects are on, else straight onto the window
        if (screen.enabled && screen.available())
        {
            ImGui::Render();   // the finished frame, so new text can type itself in; drawing it below doesn't build it again
            decoder.apply(ImGui::GetDrawData(), frameTime.asSeconds());
            ImGui::SFML::Render(screen.begin(window));
            screen.present(window, panelScale);
        }
        else
            ImGui::SFML::Render(window);
        //layerOne.draw(window);
        window.display();
        fps.update();
        std::ostringstream ss;
        ss << "FPS: " << fps.getFPS();

        window.setTitle(ss.str());
    }

    ImGui::SFML::Shutdown();
    return 0;
}
