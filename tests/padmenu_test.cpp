// built by CMake (tests/CMakeLists.txt)
// going through panels with a controller (padMenu.h), with a made-up controller and three panels: a column of two icon
// buttons, a list, and one that can't be gone to
#include <iostream>
#include <imgui.h>
#include <imgui_internal.h>
#include "controllerGlyphs.h"
#include "padMenu.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}
static bool plugged = true;
static padState is;
struct madeUp : padSource
{
    int slots() const override { return 1; }
    bool read(int, padState& _state) override { _state = is; return plugged; }
};
static int pressedIcon = -1, pressedRow = -1, pressedForbidden = 0, answered = 0;
static bool ask = false, listOpen = true;
static std::string at;   // what is highlighted

static void panels()
{
    const ImGuiWindowFlags plain = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing;
    at.clear();
    auto button = [&](const std::string& _name) {
        const bool pressed = ImGui::Button(_name.c_str(), ImVec2(48, 48));
        if (padMenu::active() && ImGui::IsItemFocused())
            at = _name;
        return pressed;
    };
    for (int i = 0; i < 2; i++)
    {
        const std::string name = "icon" + std::to_string(i);
        ImGui::SetNextWindowPos(ImVec2(10.f, 100.f + 70.f * float(i)));
        ImGui::Begin(name.c_str(), nullptr, plain | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysAutoResize | padMenu::windowFlags());
        if (button(name)) pressedIcon = i;
        ImGui::End();
    }
    ImGui::SetNextWindowPos(ImVec2(300, 90));
    ImGui::SetNextWindowSize(ImVec2(120, 200));
    ImGui::Begin("forbidden", nullptr, plain | ImGuiWindowFlags_NoNav);
    if (button("no")) pressedForbidden++;
    ImGui::End();
    if (listOpen)
    {
        ImGui::SetNextWindowPos(ImVec2(800, 90));
        ImGui::SetNextWindowSize(ImVec2(200, 260));
        ImGui::Begin("list", nullptr, plain | padMenu::windowFlags());
        ImGui::BeginChild("rows", ImVec2(0, 190), ImGuiChildFlags_NavFlattened);
        for (int i = 0; i < 3; i++)
            if (button("row" + std::to_string(i))) pressedRow = i;
        ImGui::EndChild();
        if (button("under")) pressedRow = 9;
        ImGui::End();
    }
    if (ask)
    {
        ImGui::OpenPopup("sure?");
        ask = false;
    }
    if (ImGui::BeginPopupModal("sure?"))
    {
        if (button("yes")) { answered++; ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
}

int main()
{
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(1280, 800);
    io.IniFilename = nullptr;
    unsigned char* pixels;
    int wide, high;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &wide, &high);
    gamepad pad(std::make_unique<madeUp>(), padKind::xbox);
    bool stepped = false, flying = false;
    auto frames = [&](int _count) {
        for (int i = 0; i < _count; i++)
        {
            pad.update(1.0 / 60.0);
            padMenu::update(pad, 1.f / 60.f, flying, "not there", "list");
            if (pad.pressed(padButton::b) && !padMenu::back()) stepped = true;
            io.DeltaTime = 1.f / 60.f;
            ImGui::NewFrame();
            panels();
            ImGui::Render();
        }
    };
    auto press = [&](padButton _b) { is.down[size_t(_b)] = true; frames(3); is = padState(); frames(5); };
    frames(5);
    press(padButton::a);
    check(!padMenu::active() && pressedRow < 0 && pressedIcon < 0, "no highlight until it is asked for, and A presses nothing");
    press(padButton::down);
    check(padMenu::active() && at == "row0", "the D-pad brings it up, in the panel asked for: " + at);
    press(padButton::down);
    check(at == "row1", "down a row: " + at);
    press(padButton::a);
    check(pressedRow == 1, "A presses it");
    press(padButton::down);
    press(padButton::down);
    check(at == "under", "out of the list to what is under it: " + at);
    press(padButton::down);
    check(at == "under", "nothing below: it stays: " + at);
    press(padButton::up);
    press(padButton::up);
    press(padButton::up);
    press(padButton::left);
    check(at == "icon0", "left, off the panel: on to the nearest that can be gone to: " + at);
    press(padButton::down);
    check(at == "icon1", "down the icons, a window each: " + at);
    press(padButton::a);
    check(pressedIcon == 1, "A presses the icon");
    press(padButton::view);
    check(at.rfind("row", 0) == 0, "View: the next panel: " + at);
    press(padButton::view);
    check(at == "icon0", "and round again, the icons as one: " + at);
    press(padButton::view);
    listOpen = false;
    frames(8);
    check(at.rfind("icon", 0) == 0, "its panel closed: another has it: " + at);
    listOpen = true;
    press(padButton::b);
    check(!padMenu::active() && !stepped, "B puts it away first");
    press(padButton::b);
    check(stepped, "and then steps back");
    press(padButton::down);
    is.leftX = 1.f;
    frames(2);
    check(!padMenu::active(), "walking puts it away");
    is = padState();
    frames(2);
    flying = true;
    press(padButton::down);
    is.leftX = 1.f;
    frames(2);
    check(padMenu::active(), "flying doesn't");
    is = padState();
    flying = false;
    press(padButton::b);
    ask = true;
    frames(6);
    check(padMenu::active() && at == "yes", "a question has it at once: " + at);
    press(padButton::left);
    check(at == "yes", "and it doesn't leave it: " + at);
    stepped = false;
    press(padButton::b);
    check(ImGui::GetTopMostPopupModal() == nullptr && answered == 0 && !stepped, "B closes the question");
    ask = true;
    frames(6);
    press(padButton::a);
    check(answered == 1, "A answers it");
    press(padButton::down);
    pad.keyboardUsed();
    frames(1);
    check(!padMenu::active() && padMenu::windowFlags() == ImGuiWindowFlags_NoNav, "a key: away again");
    check(pressedForbidden == 0, "the panel left out was never pressed");
    ImGui::DestroyContext();
    std::cout << (failures ? "FAILED " + std::to_string(failures) : std::string("all passed")) << std::endl;
    return failures ? 1 : 0;
}
