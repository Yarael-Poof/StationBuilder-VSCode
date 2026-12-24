// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// text typing itself in (textDecode.h): new text in a window does, the text on a progress bar never does, however far
// along the bar has moved it
#include <imgui.h>
#include <algorithm>
#include <iostream>
#include <string>
#include "textDecode.h"
#include "uiTheme.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}

int main()
{
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(800.f, 600.f);
    io.IniFilename = nullptr;
    io.DeltaTime = 1.f / 60.f;
    unsigned char* pixels = nullptr;
    int wide = 0, high = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &wide, &high);
    textDecode decoder;
    // a frame with a line of text and a bar; how many characters are hidden or flickering
    auto frame = [&](bool _line, bool _themed, float _full) {
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(10.f, 10.f));
        ImGui::SetNextWindowSize(ImVec2(400.f, 200.f));
        ImGui::Begin("panel", nullptr, ImGuiWindowFlags_NoTitleBar);
        if (_line)
            ImGui::TextUnformatted("a line of text");
        const std::string text = std::to_string(int(_full * 100.f)) + "%, 12.3 s to go";
        if (_themed)
            uiTheme::progressBar(_full, ImVec2(300.f, 0.f), text.c_str());
        else
            ImGui::ProgressBar(_full, ImVec2(300.f, 0.f), text.c_str());
        ImGui::End();
        ImGui::Render();
        decoder.apply(ImGui::GetDrawData(), 1.f / 60.f);
        return decoder.last.hidden + decoder.last.flickering;
    };
    // the most in a second of the bar filling, after the first frames
    auto filling = [&](bool _themed) {
        int most = 0;
        for (int i = 0; i < 60; i++)
            most = std::max(most, frame(false, _themed, 0.2f + 0.01f * float(i)));
        return most;
    };
    check(filling(false) > 0, "a plain bar's text would scramble as it fills (what the themed one is for)");
    for (int i = 0; i < 60; i++) frame(false, true, 0.f);
    check(filling(true) == 0, "the themed bar's text never does");
    check(frame(true, true, 0.5f) > 0, "a new line beside it still types itself in");
    for (int i = 0; i < 60; i++) frame(true, true, 0.5f);
    check(frame(true, true, 0.6f) == 0, "and settles");
    ImGui::DestroyContext();

    std::cout << (failures ? std::to_string(failures) + " FAILED" : std::string("all passed")) << "\n";
    return failures ? 1 : 0;
}
