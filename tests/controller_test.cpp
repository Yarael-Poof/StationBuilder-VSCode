// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from)
// game controllers (controller.h), with a made-up one in place of a real one: found when it is plugged in and missed when it
// is pulled out, dead zones, whether its buttons or the keys are shown, the Steam Deck told from an Xbox controller, and a
// ship flown with it
#include <SFML/Graphics.hpp>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <imgui.h>
#include <iostream>
#include "content.h"
#include "controller.h"
#include "controllerGlyphs.h"
#include "decks.h"
#include "helm.h"
#include "navView.h"
#include "player.h"
#include "tileCatalogue.h"
#include "world.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}
static double size(vec2 _v) { return std::hypot(_v.x, _v.y); }
static void setDeck(const char* _value)
{
#ifdef _WIN32
    _putenv_s("SteamDeck", _value);
#else
    setenv("SteamDeck", _value, 1);
#endif
}

struct madeUp : padSource
{
    struct port { bool in = false; padState is; };
    port* ports;
    explicit madeUp(port* _ports) : ports(_ports) {}
    int slots() const override { return 4; }
    bool read(int _slot, padState& _state) override
    {
        if (!ports[_slot].in)
            return false;
        _state = ports[_slot].is;
        return true;
    }
};

int main()
{
    std::filesystem::current_path(SB_GAME_DIR);
    const double frame = 1.0 / 60.0;
    madeUp::port ports[4];
    gamepad pad(std::make_unique<madeUp>(ports), padKind::xbox);
    auto frames = [&](int _count) { for (int i = 0; i < _count; i++) pad.update(frame); };

    // ---- plugged in, and pulled out ----
    frames(10);
    check(!pad.connected() && !pad.inUse() && pad.takeNews().empty(), "none: the keys are shown");
    ports[0].in = true;
    frames(70);
    check(pad.connected() && pad.inUse(), "plugged in while playing: found within about a second, and its buttons shown");
    check(pad.takeNews() == "controller connected" && pad.takeNews().empty(), "it says so, once");
    pad.keyboardUsed();
    frames(5);
    check(pad.connected() && !pad.inUse(), "a key pressed: the keys are shown again");
    ports[0].is.leftX = 0.1f;
    frames(5);
    check(!pad.inUse() && pad.now().leftX == 0.f, "a stick that rests a little off its middle does nothing");
    ports[0].is.leftX = 0.f;
    ports[0].is.down[size_t(padButton::a)] = true;
    frames(1);
    check(pad.inUse() && pad.pressed(padButton::a), "a button: its buttons are shown again");
    frames(1);
    check(pad.held(padButton::a) && !pad.pressed(padButton::a), "held, it is pressed only once");
    pad.update(frame, false);
    check(!pad.held(padButton::a), "the game's window not in front: nothing counts");
    ports[0].is = padState();
    frames(2);
    ports[2].in = true;
    ports[2].is.down[size_t(padButton::b)] = true;
    frames(70);
    check(pad.held(padButton::b), "a second controller takes over when it is used");
    ports[2].in = false;
    ports[0].in = false;
    ports[2].is = padState();
    ports[2].is.rightTrigger = 1.f;
    frames(1);
    check(!pad.connected() && !pad.inUse() && !pad.held(padButton::b) && pad.flying().thrust == 0.0, "pulled out: nothing stays held, and the keys are shown");
    check(pad.takeNews() == "controller disconnected", "and it says so");
    ports[2] = madeUp::port();
    ports[0].in = true;
    frames(70);

    // ---- how it flies ----
    padState& is = ports[0].is;
    is.rightTrigger = 1.f;
    frames(1);
    check(pad.flying().thrust == 1.0, "right trigger: full thrust");
    is.rightTrigger = 0.56f;
    frames(1);
    check(std::abs(pad.flying().thrust - 0.5) < 0.01, "half way: half thrust");
    is = padState();
    is.leftTrigger = is.rightTrigger = 1.f;
    frames(1);
    check(pad.flying().thrust == 1.0 && pad.flying().back == 1.0, "both triggers are told apart");
    is = padState();
    is.leftX = -1.f;
    frames(1);
    check(pad.flying().turn == -1.0, "left stick to the left: anticlockwise");
    is.leftX = 0.12f;
    is.leftY = -0.99f;
    frames(1);
    check(pad.flying().turn == 0.0, "pushed up, a little off straight: no turn");
    is = padState();
    is.down[size_t(padButton::rb)] = true;
    frames(1);
    check(pad.flying().slide == 1.0, "RB: a slide to the right");
    is.down[size_t(padButton::lb)] = true;
    frames(1);
    check(pad.flying().slide == 0.0, "LB too: they cancel");
    manualControls keys;
    keys.turn = 1.0;
    is = padState();
    is.rightTrigger = 1.f;
    frames(1);
    const manualControls both = together(keys, pad.flying());
    check(both.turn == 1.0 && both.thrust == 1.0, "keys and controller at once");

    // ---- the Deck ----
    setDeck("1");
    check(gamepad::kindHere() == padKind::deck, "started by Steam on a Deck: the Deck's names");
    setDeck("0");
    check(gamepad::kindHere() == padKind::xbox, "anywhere else: the Xbox names");
    for (int i = 0; i < int(padGlyphs::glyph::count); i++)
    {
        padGlyphs::glyph found;
        if (!padGlyphs::find(padGlyphs::name(padGlyphs::glyph(i)), found) || int(found) != i)
            check(false, std::string("the glyph is found by its name: ") + padGlyphs::name(padGlyphs::glyph(i)));
    }

    // ---- a real ship, from its console ----
    textureManager tm;
    content::load("content");
    content::loadArt(tm);
    simulationManager sim;
    world w(tm, sim);
    vessel& home = w.add("Test_Port", false);
    decks::startingStation(home.layout);
    w.placeOnGrid(home, { 0, 0 }, 0);
    vessel& ship = w.newShip();
    for (int i = 0; i < 30; i++) sim.step();
    if (ship.onGrid) w.leaveGrid(ship);
    flightSystem& f = ship.flight;
    f.position = home.flight.position + vec2(400.0, 0.0);
    f.holdHere();
    const isometricLevel& deck = *ship.layout.getIsoLevel(0.f);
    player you;
    you.placed = true;
    you.vessel = w.numberOf(ship);
    walking::ground under(deck);
    for (int y = 1; y <= int(deck.getSizeH()); y++)
        for (int x = 1; x <= int(deck.getSizeW()); x++)
        {
            const sf::Vector2f was = you.position;
            you.position = sf::Vector2f(float(x), float(y));
            if (!walking::walkable(under, { x, y }) || !helmControl::consoleNear(w, you))
                you.position = was;
        }
    helmControl helm;
    check(helm.take(w, you), "the helm is taken");
    is = padState();
    frames(1);
    auto fly = [&](int _ticks) { for (int i = 0; i < _ticks; i++) { frames(6); helm.update(w, you, pad.flying()); sim.step(); } };
    fly(3);
    check(!f.manual, "the controller at rest leaves the autopilot alone");
    f.velocity = vec2(0.0, 0.0);
    f.spin = 0.0;
    auto speedAfter = [&](float _trigger) {
        f.velocity = vec2(0.0, 0.0);
        is = padState();
        is.rightTrigger = _trigger;
        fly(20);
        const double v = std::hypot(f.velocity.x, f.velocity.y);
        is = padState();
        fly(2);
        return v;
    };
    const double full = speedAfter(1.f), half = speedAfter(0.56f);
    check(f.manual && full > 0.1, "right trigger: it flies: " + std::to_string(full) + " m/s");
    check(half > full * 0.35 && half < full * 0.65, "half the trigger, about half the push: " + std::to_string(half) + " m/s");
    f.heading = f.spin = 0.0;
    f.setManual(false);
    f.setManual(true);
    is.leftX = 1.f;
    fly(1);
    is = padState();
    fly(80);   // (the starter ship is a heavy one)
    const double eighth = 3.14159265358979 / 4.0;
    check(std::abs(std::remainder(f.heading - eighth, 8.0 * eighth)) < 0.03, "a flick of the stick: an eighth clockwise, and it stays there");
    is.rightTrigger = 1.f;
    fly(2);
    ports[0].in = false;
    fly(2);
    check(f.controls.thrust == 0.0, "pulled out with the trigger down: the engines stop");

    // ---- the nav map's pointer ----
    ports[0] = madeUp::port();
    ports[0].in = true;
    frames(70);
    ImGui::CreateContext();
    ImGui::GetIO().DisplaySize = ImVec2(1280.f, 800.f);
    ImGui::GetIO().IniFilename = nullptr;
    unsigned char* pixels;
    int wide, high;
    ImGui::GetIO().Fonts->GetTexDataAsRGBA32(&pixels, &wide, &high);
    w.setViewed(w.numberOf(ship));
    f.setManual(false);
    f.holdHere();
    navMap nav;
    nav.picked = w.numberOf(ship);
    ImGui::NewFrame();
    nav.draw(w, 1.f, nullptr);
    ImGui::Render();
    auto map = [&](int _frames) { for (int i = 0; i < _frames; i++) { frames(1); nav.usePad(w, pad, frame); } };
    auto press = [&](padButton _button) { is = padState(); map(1); is.down[size_t(_button)] = true; map(1); is = padState(); map(1); };
    map(1);
    check(nav.pointerAt().x == 640.f && nav.pointerAt().y == 400.f, "the pointer starts in the middle");
    is.leftX = 1.f;
    map(15);
    const float along = nav.pointerAt().x;
    check(along > 700.f && nav.pointerAt().y == 400.f, "left stick: the pointer goes right");
    map(600);
    check(nav.pointerAt().x == 1280.f, "and stops at the edge of the screen");
    is.leftX = -1.f;
    is.leftY = 1.f;
    map(20);
    press(padButton::x);
    check(nav.takeSent() == w.numberOf(ship) && f.order == flightOrder::goTo, "X: the picked ship is sent to the pointer");
    const vec2 near = f.target;
    is.rightX = 1.f;
    map(20);
    press(padButton::x);
    check(f.target.x > near.x + 1.0 && std::abs(f.target.y - near.y) < 1e-6, "right stick: the map moves under the pointer");
    const vec2 moved = f.target;
    is.rightTrigger = 1.f;
    map(20);
    press(padButton::x);
    check(size(f.target - moved) < 1e-6, "zoomed in, what is under the pointer stays there");
    const int was = nav.picked;
    press(padButton::rb);
    check(nav.sector, "RB: the sector map");
    nav.takeSent();
    press(padButton::x);
    check(nav.takeSent() == -1 && nav.picked == was, "where X sends nothing");
    press(padButton::lb);
    check(!nav.sector, "LB: the nav map again");
    ImGui::DestroyContext();

    std::cout << (failures ? "FAILED " + std::to_string(failures) : std::string("all passed")) << std::endl;
    return failures ? 1 : 0;
}
