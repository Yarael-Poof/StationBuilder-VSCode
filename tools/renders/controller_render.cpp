// built by CMake (tools/renders/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from)
// the controller glyphs (controllerGlyphs.h), and what each button does, on a drawing of an Xbox One controller and of a
// Steam Deck: <prefix>_xbox.png, <prefix>_deck.png, <prefix>_glyphs.png
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <imgui-SFML.h>
#include <cmath>
#include <string>
#include <vector>
#include "controllerGlyphs.h"
#include "uiTheme.h"

namespace
{
    ImU32 bright() { return uiTheme::u32(uiTheme::bright()); }
    ImU32 mid() { return uiTheme::u32(uiTheme::mid()); }
    ImU32 dim() { return uiTheme::u32(uiTheme::dim()); }

    // what a button does: at the helm, on the nav map, on foot
    struct job { const char* glyph; const char* helm; const char* map; const char* foot; };
    const std::vector<job> jobs = {
        { "[ls-sides]", "turn (a flick: an eighth)", "move the pointer", "walk *" },
        { "[rs]", "look around, press: back to ship", "move the map", "look around, press: back to you" },
        { "[rt]", "thrust", "zoom in", "zoom in" },
        { "[lt]", "back", "zoom out", "zoom out" },
        { "[lb] [rb]", "slide left, right", "nav map, sector map", "hand slot *" },
        { "[dpad]", "move through the buttons and lists", "the same", "the same" },
        { "[a]", "press what is picked", "pick; press what is picked", "take the helm; press what is picked" },
        { "[b]", "step back; let go of the helm", "close the map", "step back, close a panel" },
        { "[x]", "", "send the ship to the pointer", "torch *" },
        { "[y]", "open the nav map", "close the nav map", "open the nav map" },
        { "[view]", "D-pad to the next panel", "the same", "the same" },
        { "[menu]", "pause", "pause", "pause" },
    };

    void outline(ImDrawList& _list, const std::vector<ImVec2>& _points, ImU32 _colour) { _list.AddPolyline(_points.data(), int(_points.size()), _colour, ImDrawFlags_Closed, 2.f); }
    // a smooth closed shape through points
    std::vector<ImVec2> smooth(const std::vector<ImVec2>& _p)
    {
        std::vector<ImVec2> out;
        const size_t n = _p.size();
        for (size_t i = 0; i < n; i++)
        {
            const ImVec2 a = _p[(i + n - 1) % n], b = _p[i], c = _p[(i + 1) % n], d = _p[(i + 2) % n];
            for (int k = 0; k < 12; k++)
            {
                const float t = float(k) / 12.f, t2 = t * t, t3 = t2 * t;
                auto at = [&](float _a, float _b, float _c, float _d) { return 0.5f * (2.f * _b + (_c - _a) * t + (2.f * _a - 5.f * _b + 4.f * _c - _d) * t2 + (3.f * _b - _a - 3.f * _c + _d) * t3); };
                out.push_back(ImVec2(at(a.x, b.x, c.x, d.x), at(a.y, b.y, c.y, d.y)));
            }
        }
        return out;
    }
    struct spot { padGlyphs::glyph what; ImVec2 at; float size; const char* says; ImVec2 label; };

    void drawSpots(ImDrawList& _list, padKind _kind, const std::vector<spot>& _spots)
    {
        for (const spot& s : _spots)
        {
            const float w = padGlyphs::width(s.what, s.size);
            padGlyphs::draw(_list, s.what, _kind, ImVec2(s.at.x - w * 0.5f, s.at.y - s.size * 0.5f), s.size, bright());
            if (!*s.says)
                continue;
            // the line to its words: along from them, then to the button
            const bool toLeft = s.label.x < s.at.x;
            const ImVec2 size = ImGui::CalcTextSize(s.says);
            const ImVec2 end(toLeft ? s.label.x + 6.f : s.label.x - 6.f, s.label.y);
            const float edge = (toLeft ? -1.f : 1.f) * (w * 0.5f + 3.f);
            const ImVec2 bend(s.at.x + edge + (toLeft ? -1.f : 1.f) * std::abs(s.label.y - s.at.y) * 0.6f, s.label.y);
            _list.AddLine(end, bend, dim(), 1.f);
            _list.AddLine(bend, ImVec2(s.at.x + edge, s.at.y), dim(), 1.f);
            _list.AddText(ImVec2(toLeft ? s.label.x - size.x : s.label.x, s.label.y - size.y * 0.5f), uiTheme::u32(uiTheme::text()), s.says);
        }
    }

    void table(padKind _kind, float _top, float _width)
    {
        const float columns[] = { 60.f, 190.f, 560.f, 890.f };
        const char* heads[] = { "", "AT THE HELM", "ON THE NAV MAP", "ON FOOT" };
        ImDrawList& list = *ImGui::GetWindowDrawList();
        for (int c = 0; c < 4; c++)
            list.AddText(ImVec2(columns[c], _top), bright(), heads[c]);
        list.AddLine(ImVec2(60.f, _top + 26.f), ImVec2(_width - 60.f, _top + 26.f), dim());
        float y = _top + 34.f;
        for (const job& j : jobs)
        {
            ImGui::SetCursorScreenPos(ImVec2(columns[0], y));
            padGlyphs::text(j.glyph, _kind, uiTheme::text(), uiTheme::bright());
            const char* says[] = { j.helm, j.map, j.foot };
            for (int c = 0; c < 3; c++)
                list.AddText(ImVec2(columns[c + 1], y), std::string(says[c]) == "the same" ? dim() : uiTheme::u32(uiTheme::text()), says[c]);
            y += 28.f;
        }
        list.AddText(ImVec2(60.f, y + 8.f), dim(), "* not asked for: a suggestion, so that you can get to the console without the keyboard");
    }

    void xbox(ImDrawList& _list)
    {
        const ImVec2 o(600.f, 225.f);
        auto p = [&](float _x, float _y) { return ImVec2(o.x + _x, o.y + _y); };
        outline(_list, smooth({ p(-120, -92), p(0, -84), p(120, -92), p(180, -62), p(222, 50), p(222, 138), p(178, 152), p(118, 84), p(0, 74), p(-118, 84), p(-178, 152),
            p(-222, 138), p(-222, 50), p(-180, -62) }), mid());
        using g = padGlyphs::glyph;
        drawSpots(_list, padKind::xbox, {
            { g::lt, p(-128, -152), 38.f, "back", p(-300, -152) }, { g::lb, p(-128, -112), 34.f, "slide left", p(-300, -112) },
            { g::rt, p(128, -152), 38.f, "thrust", p(300, -152) }, { g::rb, p(128, -112), 34.f, "slide right", p(300, -112) },
            { g::leftStick, p(-122, -30), 56.f, "turn", p(-300, -40) }, { g::dpad, p(-62, 40), 58.f, "buttons and lists", p(-300, 60) },
            { g::rightStick, p(62, 40), 56.f, "look around", p(300, 100) },
            { g::y, p(122, -62), 28.f, "nav map", p(300, -70) }, { g::b, p(154, -30), 28.f, "step back, let go", p(300, -30) },
            { g::a, p(122, 2), 28.f, "press, take the helm", p(300, 40) }, { g::x, p(90, -30), 28.f, "", {} },
            { g::view, p(-28, -30), 24.f, "", {} }, { g::menu, p(28, -30), 24.f, "", {} } });
    }

    void deck(ImDrawList& _list)
    {
        const ImVec2 o(600.f, 225.f);
        auto p = [&](float _x, float _y) { return ImVec2(o.x + _x, o.y + _y); };
        _list.AddRect(p(-300, -95), p(300, 115), mid(), 46.f, 0, 2.f);
        _list.AddRect(p(-165, -72), p(165, 100), dim(), 4.f, 0, 1.5f);
        const char* screen = "1280 x 800";
        _list.AddText(ImVec2(o.x - ImGui::CalcTextSize(screen).x * 0.5f, o.y + 4.f), dim(), screen);
        for (const float side : { -1.f, 1.f })
        {
            _list.AddRect(p(side * 232 - 27, 30), p(side * 232 + 27, 84), dim(), 6.f, 0, 1.5f);
        }
        using g = padGlyphs::glyph;
        drawSpots(_list, padKind::deck, {
            { g::lt, p(-262, -156), 38.f, "back", p(-380, -156) }, { g::lb, p(-252, -116), 34.f, "slide left", p(-380, -116) },
            { g::rt, p(262, -156), 38.f, "thrust", p(380, -156) }, { g::rb, p(252, -116), 34.f, "slide right", p(380, -116) },
            { g::dpad, p(-268, -36), 44.f, "buttons and lists", p(-380, -20) }, { g::leftStick, p(-208, -34), 48.f, "", {} },
            { g::rightStick, p(208, -34), 48.f, "", {} },
            { g::y, p(266, -62), 22.f, "nav map", p(380, -70) }, { g::b, p(288, -38), 22.f, "step back, let go", p(380, -34) },
            { g::a, p(266, -14), 22.f, "press, take the helm", p(380, 6) }, { g::x, p(244, -38), 22.f, "", {} },
            { g::view, p(-184, -78), 18.f, "", {} }, { g::menu, p(184, -78), 18.f, "", {} } });
        const char* pads = "trackpads: the mouse, if the layout picked in Steam has them so";
        _list.AddText(ImVec2(o.x - ImGui::CalcTextSize(pads).x * 0.5f, o.y + 128.f), dim(), pads);
    }

    void glyphs(ImDrawList& _list)
    {
        float y = 20.f;
        for (const padKind kind : { padKind::xbox, padKind::deck })
        {
            _list.AddText(ImVec2(20.f, y), bright(), kind == padKind::xbox ? "Xbox One" : "Steam Deck");
            y += 30.f;
            for (const float size : { 16.f, 20.f, 32.f, 64.f })
            {
                float x = 20.f;
                for (int i = 0; i < int(padGlyphs::glyph::count); i++)
                {
                    padGlyphs::draw(_list, padGlyphs::glyph(i), kind, ImVec2(x, y), size, bright());
                    x += padGlyphs::width(padGlyphs::glyph(i), size) + size * 0.25f;
                }
                y += size + 10.f;
            }
            ImGui::SetCursorScreenPos(ImVec2(20.f, y));
            padGlyphs::text("[rt] thrust  [lt] back  [ls-sides] turn  [lb] [rb] slide  [b] let go", kind, uiTheme::mid(), uiTheme::bright());
            y += 50.f;
        }
    }
}

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "controller";
    const unsigned W = 1200, H = 860;
    sf::RenderWindow window(sf::VideoMode(W, H), "controller render", sf::Style::None);
    window.setVisible(false);
    if (!ImGui::SFML::Init(window, false)) return 2;
    ImGui::GetIO().IniFilename = nullptr;
    ImFontConfig crisp;
    crisp.OversampleH = 1; crisp.OversampleV = 1; crisp.PixelSnapH = true;
    if (!ImGui::GetIO().Fonts->AddFontFromFileTTF(uiTheme::fontFile, 20.f, &crisp) || !ImGui::SFML::UpdateFontTexture()) return 3;
    uiTheme::apply();
    const char* names[] = { "xbox", "deck", "glyphs" };
    for (int shot = 0; shot < 3; shot++)
    {
        for (int warm = 0; warm < 2; warm++)   // (the first frame only sizes things)
        {
            ImGui::SFML::Update(window, sf::milliseconds(16));
            window.clear(sf::Color(9, 6, 3));
            ImGui::SetNextWindowPos(ImVec2(0, 0));
            ImGui::SetNextWindowSize(ImVec2(float(W), float(H)));
            ImGui::Begin(names[shot], nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings);
            ImDrawList& list = *ImGui::GetWindowDrawList();
            if (shot == 2)
                glyphs(list);
            else
            {
                list.AddText(ImVec2(60.f, 20.f), bright(), shot == 0 ? "XBOX ONE CONTROLLER" : "STEAM DECK");
                shot == 0 ? xbox(list) : deck(list);
                table(shot == 0 ? padKind::xbox : padKind::deck, 430.f, float(W));
            }
            ImGui::End();
            ImGui::SFML::Render(window);
        }
        sf::Texture capture;
        capture.create(W, H);
        capture.update(window);
        if (!capture.copyToImage().saveToFile(out + "_" + names[shot] + ".png")) return 4;
        window.display();
    }
    ImGui::SFML::Shutdown();
    return 0;
}
