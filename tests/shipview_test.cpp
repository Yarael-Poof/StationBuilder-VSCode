// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// a ship under way on the screen (shipView.h): which way and how fast the stars go past it, still when paused; what the
// flight strip says and its Stop; and the nav map handing a ship it sent off over to the screen
#include <SFML/Graphics.hpp>
#include <imgui.h>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <map>
#include "small_ship.h"
#include "content.h"
#include "decks.h"
#include "navView.h"
#include "shipView.h"
#include "lineArt.h"
#include "player.h"
#include "tileCatalogue.h"
#include "turning.h"
#include "world.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << "\n";
    if (!_ok) failures++;
}
static bool near2(sf::Vector2f _a, sf::Vector2f _b, float _by = 0.05f) { return std::abs(_a.x - _b.x) < _by && std::abs(_a.y - _b.y) < _by; }
//the short way round a cell
static float hop(float _d) { const float c = shipView::starfield::cell; return _d > c / 2 ? _d - c : _d < -c / 2 ? _d + c : _d; }

int main()
{
    std::filesystem::current_path(SB_GAME_DIR);
    textureManager tm;
    content::load("content");
    content::loadArt(tm);
    simulationManager sim;
    world w(tm, sim);
    vessel& home = w.add("Test_Port", false);
    decks::startingStation(home.layout);
    vessel& ship = w.newShip(smallShip::layout);
    const int shipNumber = w.numberOf(ship);
    for (int i = 0; i < 5; i++) sim.step();
    flightSystem& f = ship.flight;

    // ---- which way it goes on the screen ----
    f.heading = 0.0;
    f.velocity = vec2(2.0, 0.0);   // a tile a second along the grid's x: to the lower right
    check(near2(shipView::motionOf(ship).way, { 32.f, 16.f }), "a tile a second along x goes 32 right, 16 down");
    f.velocity = vec2(0.0, 2.0);
    check(near2(shipView::motionOf(ship).way, { -32.f, 16.f }), "along y: 32 left, 16 down");
    f.heading = 3.14159265358979 / 2.0;
    check(near2(shipView::motionOf(ship).way, { -32.f, 16.f }), "turned a quarter, the same way is still the same way on the screen");
    shipView::attitude at;
    at.update(ship, false, 0.f, true);
    check(at.heading == 2, "a quarter turn is the second heading");
    f.heading = 3.14159265358979;
    at.update(ship, true, 0.1f, false);
    check(at.heading == 2, "it doesn't turn on in the middle of a drag");
    at.update(ship, false, 0.1f, false);
    check(at.heading == 4, "but does once that is let go");

    // ---- which of the eight headings ----
    const double degree = 3.14159265358979 / 180.0;
    check(shipView::headingFor(20.0 * degree, 0) == 0 && shipView::headingFor(25.0 * degree, 0) == 0 && shipView::headingFor(28.0 * degree, 0) == 1,
        "it steps to the next heading a little past half way");
    check(shipView::headingFor(20.0 * degree, 1) == 1 && shipView::headingFor(17.0 * degree, 1) == 0, "and back a little past it the other way");
    check(shipView::headingFor(-44.0 * degree, 0) == 7 && shipView::headingFor(359.0 * degree, 7) == 0 && shipView::headingFor(720.0 * degree + 90.0 * degree, 1) == 2,
        "round past nothing, and after whole turns");
    auto ahead = [&]() { return vec2(f.forwards().x * std::cos(f.heading) - f.forwards().y * std::sin(f.heading), f.forwards().x * std::sin(f.heading) + f.forwards().y * std::cos(f.heading)) * 4.0; };
    f.heading = 50.0 * degree;
    at = shipView::attitude();
    at.update(ship, false, 0.f, true);
    f.velocity = ahead();
    const sf::Vector2f nose = shipView::motionOf(ship, at.lean).way;
    check(at.heading == 1, "50 degrees round is the first of them");
    f.heading = 45.0 * degree;
    f.velocity = ahead();
    check(near2(nose, shipView::motionOf(ship).way, 0.2f), "flying straight, the stars go straight back past the nose as it is drawn");
    f.heading = 0.0;
    f.velocity = vec2(0.0, 2.0);
    f.velocity = vec2(0.0, 0.0);
    check(near2(shipView::motionOf(ship).way, { 0.f, 0.f }) && !shipView::motionOf(ship).transit, "at rest: no motion");

    // ---- the stars ----
    shipView::starfield stars;
    const sf::View view(sf::FloatRect(0.f, 0.f, 1920.f, 1080.f));
    const sf::Vector2u window(1920, 1080);
    shipView::motion m;
    m.way = sf::Vector2f(100.f, 50.f);
    stars.update(m, 0.f, view, window);
    std::vector<sf::Vector2f> before;
    for (const auto& l : stars.layers()) before.push_back(l.moved);
    stars.update(m, 0.f, view, window);
    bool still = true;
    for (size_t i = 0; i < before.size(); i++) still = still && near2(before[i], stars.layers()[i].moved, 1e-4f);
    check(before.size() == 3 && still, "paused, the three layers keep still");
    stars.update(m, 0.5f, view, window);
    bool backwards = true, nearerFaster = true, trailsAhead = true;
    float last = 0.f;
    for (size_t i = 0; i < before.size(); i++)
    {
        const auto& l = stars.layers()[i];
        const sf::Vector2f by(hop(l.moved.x - before[i].x), hop(l.moved.y - before[i].y));
        backwards = backwards && near2(by, { -50.f * l.depth, -25.f * l.depth });
        nearerFaster = nearerFaster && -by.x > last;
        last = -by.x;
        const sf::Vector2f t = stars.trail(l);
        trailsAhead = trailsAhead && t.x > 0.f && std::abs(t.x - 2.f * t.y) < 0.01f;
    }
    check(backwards, "they go the other way to the ship");
    check(nearerFaster, "the nearer the faster");
    check(trailsAhead, "their trails lie back along the way they came");
    m.way = sf::Vector2f(1e5f, 0.f);
    stars.update(m, 0.1f, view, window);
    check(stars.trail(stars.layers()[2]).x < 91.f, "a trail has a longest length");
    stars.update(shipView::motion(), 0.1f, view, window);
    check(near2(stars.trail(stars.layers()[2]), { 0.f, 0.f }), "at rest they are points");
    check(shipView::inSpace(w, home) && shipView::inSpace(w, ship), "the station and the ship are out in space");

    // ---- the deck turned ----
    {
        station& s = ship.layout;
        isometricLevel& deck = *s.getIsoLevel(0.f);
        auto sprites = [&]() {
            std::vector<std::pair<const sf::Texture*, sf::Vector2f>> list;
            for (const tile& t : deck.levelTiles)
                t.forEachObject([&](tileObject* o) { if (!o->isPart()) list.push_back({ o->getTexture(), o->getPosition() }); });
            return list;
        };
        lineArt::update(s, tm);
        const auto square = sprites();
        const std::uint64_t revision = s.getRevision();
        const sf::Vector2f x0 = deck.tileCentreWorld({ 1.f, 1.f });
        bool picks = true, drawnOnce = true, inOrder = true, haveArt = true, edgesMeet = true;
        for (int h = 0; h < 8; h++)
        {
            s.turnTo(h);
            for (int y = 1; y <= int(deck.getSizeH()); y++)
                for (int x = 1; x <= int(deck.getSizeW()); x++)
                    for (const sf::Vector2f& in : { sf::Vector2f(0.f, 0.f), sf::Vector2f(0.45f, 0.45f), sf::Vector2f(-0.45f, 0.45f), sf::Vector2f(0.45f, -0.45f) })
                        picks = picks && deck.tileAtWorld(deck.tileCentreWorld(sf::Vector2f(float(x), float(y)) + in)) == sf::Vector2i(x, y);
            // every thing on it is drawn once, a big machine with the last of its tiles
            std::map<const tileObject*, int> times;
            const turning::order order{ h, 1, 1, int(deck.getSizeW()), int(deck.getSizeH()) };
            float down = -1e9f;
            for (int row = 0; row < order.rows(); row++)
                for (int column = 0; column < order.columns(); column++)
                {
                    const sf::Vector2i t = order.at(row, column);
                    // (straight down the screen: later on is never behind on the odd headings)
                    if (h & 1)
                    {
                        const float y = deck.tileCentreWorld(sf::Vector2f(t)).y;
                        inOrder = inOrder && y > down - 0.1f;
                        down = y;
                    }
                    deck.eachOnTile(t, [&](tileObject* o) { if (!o->isPart()) times[o]++; });
                }
            size_t things = 0;
            for (const tile& t : deck.levelTiles)
                t.forEachObject([&](tileObject* o) {
                    things += o->isPart() ? 0 : 1;
                    if (!o->isPart() && !tm.hasTexture(o->artKey()))
                        haveArt = false;
                });
            drawnOnce = drawnOnce && times.size() == things;
            for (const auto& [o, n] : times) drawnOnce = drawnOnce && n == 1;
            sf::Vector2f c[4];
            deck.outline({ 3, 3 }, { 4, 5 }, c);
            edgesMeet = edgesMeet && c[0].y <= c[2].y && c[1].x >= c[3].x && c[0].y <= c[1].y + 0.1f && c[0].y <= c[3].y + 0.1f;
        }
        check(picks, "at every heading, the tile under a point is the one drawn there");
        check(drawnOnce, "everything on the deck is drawn once at every heading");
        check(inOrder, "from the back of the screen to the front");
        check(haveArt, "with a picture for each heading");
        check(edgesMeet, "an outline starts at its top, and goes clockwise");
        s.turnTo(1);
        const sf::Vector2f x1 = deck.tileCentreWorld({ 2.f, 1.f }) - x0, y1 = deck.tileCentreWorld({ 1.f, 2.f }) - x0;
        check(near2(x1, { 0.f, 22.63f }) && near2(y1, { -45.25f, 0.f }), "an eighth round: x straight down the screen, y to the left");
        check(near2(walking::screenToGrid({ 0.f, 1.f }, 1), { 1.f, 0.f }) && near2(walking::screenToGrid({ 1.f, 0.f }, 2), walking::screenToGrid({ 0.f, -1.f }, 0)),
            "walking keeps to the screen's ways");
        // ---- working on it turned: a ghost shows just what a click places ----
        {
            station yard(&tm);
            yard.appendNewIsoLevel(9, 9, 64, "floor");
            isometricLevel& ground = *yard.getIsoLevel(0.f);
            int placed = 0;
            std::string wrong;
            for (const tileTypeInfo& type : tileCatalogue())
            {
                if (type.layer == tileLayer::background || type.layer == tileLayer::floor || type.outside || type.removed || !tm.hasTexture(type.key))
                    continue;
                for (int h = 0; h < 8; h++)
                {
                    yard.turnTo(h);
                    const std::string settings = footprint::isMachine(type) ? "r=" + std::to_string(h % 4) : "";
                    if (!ground.addObjectToTile({ 5.f, 5.f }, type.key, settings))
                        continue;
                    placed++;
                    tileObject* real = nullptr;
                    for (const tile& t : ground.levelTiles)
                        t.forEachObject([&](tileObject* o) { if (!o->isPart() && o->type == &type) real = o; });
                    const sf::Vector2i from = footprint::originFor({ 5, 5 }, footprint::turnedSize(type, footprint::isMachine(type) ? h % 4 : 0));
                    const tileObject ghost = ground.ghostOf(type.key, settings, from);
                    if (!real || ghost.getPosition() != real->getPosition() || ghost.getScale() != real->getScale() || ghost.getOrigin() != real->getOrigin() ||
                        ghost.getTextureRect() != real->getTextureRect() || (!tm.hasTexture(lineArt::variantKey(real->artKey(), 0)) && ghost.getTexture() != real->getTexture()))
                        wrong += " " + type.key + "@" + std::to_string(h);
                    if (real)
                    {
                        // (built on a turned deck, it is where it belongs when the deck comes square)
                        const sf::Vector2f there = real->getPosition();
                        yard.turnTo(h + 3);
                        yard.turnTo(h);
                        if (real->getPosition() != there)
                            wrong += " " + type.key + " moved";
                    }
                    ground.removeTopObjectFromTile({ 5.f, 5.f });
                }
            }
            check(placed > 100 && wrong.empty(), std::to_string(placed) + " things built on a deck at every heading, each where its ghost was" + wrong);
        }
        check(std::string(turning::sideName(0, 0)) == "upper left" && std::string(turning::sideName(0, 1)) == "upper" && std::string(turning::sideName(3, 3)) == "left" &&
            connections::describe(1 | 8, 0) == "upper left, lower right" && connections::describe(1 | 8, 1) == "upper, lower", "sides are named as they lie on the screen");
        check(lineArt::screenArms(1 | 8, 2) == (2 | 4), "a cable's arms turn with the deck");
        {
            sf::Vector2f a, b, c[4];
            bool on = true;
            for (int h = 0; h < 8; h++)
            {
                s.turnTo(h);
                deck.outline({ 4, 4 }, { 4, 4 }, c);
                for (int side = 0; side < 4; side++)
                {
                    deck.sideEnds({ 4, 4 }, side, a, b);
                    int corners = 0;
                    for (const sf::Vector2f& corner : c) corners += near2(corner, a) + near2(corner, b);
                    const sf::Vector2f out = (a + b) * 0.5f - deck.tileCentreWorld({ 4.f, 4.f });
                    on = on && corners == 2 && (out.y > 1.f ? turning::inFront(side, h) : out.y < -1.f ? !turning::inFront(side, h) : true);
                }
            }
            check(on, "a tile's side runs between two of its corners, on the side of it the walls are drawn");
        }
        s.turnTo(0);
        lineArt::update(s, tm);
        check(sprites() == square, "square again, every sprite is back where it was");
        check(s.getRevision() == revision, "turning changes nothing the simulations see");
        // a wall's picture and place in the order follow the side it comes to
        bool walls = true;
        for (int h = 0; h < 8; h++)
        {
            const int* sides = turning::sidesInOrder(h);
            for (int i = 1; i < 4; i++) walls = walls && !(turning::inFront(sides[i - 1], h) && !turning::inFront(sides[i], h));
            walls = walls && footprint::pictureFile(*findTileType("wallUR"), h) == footprint::pictureFile(*findTileType("wallUL"), h + 2);
        }
        check(walls && turning::screenSide(0, 2) == 1 && turning::screenSide(2, 3) == 0, "walls: the back ones first, each with the picture of its side");
    }

    // ---- the strip ----
    check(!shipView::noteOf(w, home).show, "the station has no flight strip");
    f.heading = 0.0;
    f.goTo(f.position + vec2(300.0, 0.0));
    shipView::flightNote note = shipView::noteOf(w, ship);
    check(note.show && note.canStop && std::abs(note.metresLeft - 300.0) < 0.5, "sent 300 m off: it says how far is left");
    f.velocity = vec2(5.0, 0.0);
    shipView::stop(w, ship);
    check(f.order == flightOrder::stop && shipView::noteOf(w, ship).order == "stopping", "Stop takes its speed off");
    f.velocity = vec2(0.0, 0.0);
    std::string why;
    w.addTestRegion(5);
    const bool going = w.travelTo(ship, 1, &why);
    check(going && shipView::noteOf(w, ship).order.find("to the edge") == 0, "travelling: to the edge first " + why);
    shipView::stop(w, ship);
    check(ship.travel.phase == 0 && f.order == flightOrder::stop, "Stop calls the travel off");
    w.placeOnGrid(ship, sf::Vector2i(60, 60), 0);
    check(!shipView::noteOf(w, ship).show, "parked: no strip");
    w.leaveGrid(ship);

    // ---- the nav map hands over ----
    ImGui::CreateContext();
    ImGui::GetIO().DisplaySize = ImVec2(1920.f, 1080.f);
    navMap nav;
    nav.picked = shipNumber;
    auto rightClick = [&]() {
        sf::Event e;
        e.type = sf::Event::MouseButtonPressed;
        e.mouseButton.button = sf::Mouse::Right;
        e.mouseButton.x = 1200;
        e.mouseButton.y = 500;
        nav.handleEvent(e, w, false);
        e.type = sf::Event::MouseButtonReleased;
        nav.handleEvent(e, w, false);
    };
    check(nav.takeSent() == -1, "nothing sent yet");
    rightClick();
    check(f.order == flightOrder::goTo && nav.takeSent() == shipNumber, "a right click sends the ship, and hands it over");
    check(nav.takeSent() == -1, "once");
    nav.picked = 0;
    rightClick();
    check(nav.takeSent() == -1, "the station can't be sent");
    ImGui::DestroyContext();

    // ---- between two headings: how far past one it is drawn ----
    {
        vessel& s = w.at(shipNumber);
        s.flight.heading = 60.0 * degree;
        s.flight.spin = 0.2;
        shipView::attitude a;
        a.update(s, false, 0.f, true, true);
        for (int i = 0; i < 60; i++) a.update(s, false, 1.f / 60.f, false, true);
        check(a.heading == 1 && std::abs(a.past(s, 0.0) - 15.0 * degree) < 1e-6, "60 degrees: 15 past the first heading");
        check(std::abs(a.past(s, 0.1) - (15.0 * degree - 0.02)) < 1e-6, "and a tenth of a second before, less by what it has turned");
        check(std::abs(shipView::pastHeading(s, 1, 0.0) - 15.0 * degree) < 1e-6, "the same for a ship that isn't on screen");
        s.flight.heading = 46.0 * degree;
        s.flight.spin = 0.0;
        for (int i = 0; i < 60; i++) a.update(s, false, 1.f / 60.f, false, true);
        check(a.past(s, 0.0) == 0.0 && shipView::pastHeading(s, 1, 0.0) == 0.0, "still, and a degree off: it settles square");
        lighting::swing turn;
        const sf::Vector2f at(130.f, 90.f);
        check(!turn.on() && near2(turn.place(at, 12.f), at, 0.001f), "no swing, nothing moves");
        turn.by = float(45.0 * degree);
        turn.about = sf::Vector2f(100.f, 100.f);
        check(near2(turn.placeAt(turn.place(at, 12.f), 12.f), at, 0.01f), "there and back again");
        // the same as the deck itself turned to the next heading, about the same place
        isometricLevel& level = *s.layout.getIsoLevel(0.f);
        s.layout.turnTo(1);
        turn.about = level.tileCentreWorld({ 5.f, 5.f });
        const sf::Vector2f swung = turn.place(level.tileCentreWorld({ 9.f, 6.f })) - turn.about;
        s.layout.turnTo(2);
        check(near2(swung, level.tileCentreWorld({ 9.f, 6.f }) - level.tileCentreWorld({ 5.f, 5.f }), 0.05f), "an eighth's swing is the next heading");
    }

    std::cout << (failures ? std::to_string(failures) + " FAILED" : std::string("all passed")) << "\n";
    return failures ? 1 : 0;
}
