// built by CMake (tests/CMakeLists.txt): SB_GAME_DIR is the game's folder (StationBuilder/, where it runs from),
// SB_WORK_DIR a folder in the build tree for the files a test writes
// made regions: the kinds of region read from the content files (and what a bad file gets told); a new game's regions
// charted from a seed, unexplored (the same seed, the same regions); a region made from its kind: asteroids in its
// ranges, of its rocks (the largest share their body, the others in clusters), clear of each other; derelicts from
// their layouts (pasted whole), weathered (damage in range, the dock whole, a way in), their containers holding the
// loot, their tanks mostly drained; a ship docking at a derelict's jetty and the way across to it; saving and loading
// what is made and what isn't
#include <iostream>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <cmath>
#include "small_ship.h"
#include "gameManager.h"
#include "tileCatalogue.h"
#include "content.h"
#include "decks.h"
#include "simulation.h"
#include "world.h"
#include "player.h"
#include "blueprint.h"

static int failures = 0;
static void check(bool _ok, const std::string& _what)
{
    std::cout << (_ok ? "PASS " : "FAIL ") << _what << std::endl;
    if (!_ok) failures++;
}
static std::string f(double _x, int _d = 1) { char t[48]; snprintf(t, sizeof(t), "%.*f", _d, _x); return t; }
static double len(vec2 _v) { return std::sqrt(_v.x * _v.x + _v.y * _v.y); }
namespace fs = std::filesystem;
static const std::string game = SB_GAME_DIR;
static const std::string cases = SB_WORK_DIR "/regiongen_cases";
static textureManager tm;

// the ground of an asteroid's terrain in its column at a tile: the one most of its cells are, "" for none
static std::string rockOn(const vessel& _v, int _x, int _y)
{
    if (!_v.ground || !_v.ground->inside(_x, _y)) return "";
    std::map<std::string, int> n;
    for (int z = 0; z < _v.ground->height(); z++)
        if (const std::uint8_t c = _v.ground->cell(_x, _y, z)) n[_v.ground->groundKey(c)]++;
    std::string best;
    for (const auto& [k, c] : n) if (best.empty() || c > n[best]) best = k;
    return best;
}
// an asteroid's cells of each ground
static std::map<std::string, int> rockCounts(vessel& _v)
{
    std::map<std::string, int> counts;
    if (!_v.ground) return counts;
    for (int y = 1; y <= _v.ground->depth(); y++)
        for (int x = 1; x <= _v.ground->width(); x++)
            for (int z = 0; z < _v.ground->height(); z++)
                if (const std::uint8_t c = _v.ground->cell(x, y, z)) counts[_v.ground->groundKey(c)]++;
    return counts;
}
// every thing on a deck once (a machine by its own object)
static std::vector<tileObject*> things(isometricLevel& _level)
{
    std::vector<tileObject*> list;
    std::set<const tileObject*> seen;
    for (tile& t : _level.levelTiles)
        t.forEachObject([&](tileObject* _o) {
            tileObject& m = _o->machine();
            if (m.type && seen.insert(&m).second) list.push_back(&m);
        });
    return list;
}
static double lootIn(vessel& _v, const std::string& _material)
{
    double kg = 0.0;
    for (tileObject* t : things(*_v.layout.getIsoLevel(0.f)))
        if (storage::isStore(*t)) kg += storage::amountOf(*t, _material);
    return kg;
}
static int brokenIn(vessel& _v)
{
    int n = 0;
    for (tileObject* t : things(*_v.layout.getIsoLevel(0.f))) n += t->broken();
    return n;
}

int main()
{
    fs::current_path(game);
    content::loadArt(tm);

    // ---- the kinds of region, from content/regions.toml ----
    const regionKindInfo* field = findRegionKind("asteroid_field");
    const regionKindInfo* ice = findRegionKind("ice_field");
    const regionKindInfo* relay = findRegionKind("derelict_station");
    check(regionKindCatalogue().size() >= 3 && field && ice && relay, std::to_string(regionKindCatalogue().size()) + " kinds of region read");
    check(field && field->name == "Asteroid field" && field->weight == 3.0 && field->radius == 1000.0 && field->names.size() == 6 &&
        field->asteroidsMin == 8 && field->asteroidsMax == 14 && field->acrossMin == 6 && field->acrossMax == 14 && field->rocks.size() == 3,
        "Asteroid field: its weight, radius, names, asteroids and rocks");
    check(field && field->derelicts.size() == 1 && field->derelicts[0].layout == "wrecked_freighter" && std::abs(field->derelicts[0].chance - 0.35) < 1e-9 &&
        field->derelicts[0].loot.size() == 2 && field->derelicts[0].damageMin == 0.35 && field->derelicts[0].damageMax == 0.85,
        "its derelict: the wrecked freighter, a 35% chance, damage 0.35-0.85, two kinds of loot");
    check(relay && relay->derelicts.size() == 2 && relay->derelicts[0].layout == "old_relay" && relay->derelicts[0].chance == 1.0, "Old relay: the relay always, a freighter sometimes");
    check(content::lastReport().regions >= 3, "the report counts them: " + content::summaryLine(content::lastReport()));

    // a bad file: what it gets told
    {
        const fs::path bad = fs::path(cases) / "bad";
        fs::remove_all(bad);
        fs::create_directories(bad / "content");
        fs::create_directories(bad / "derelicts");
        for (const auto& e : fs::directory_iterator(game + "/content"))
            if (e.path().extension() == ".toml" && e.path().filename() != "regions.toml")
                fs::copy_file(e.path(), bad / "content" / e.path().filename());
        fs::copy_file(game + "/derelicts/old_relay.toml", bad / "derelicts" / "old_relay.toml");
        std::ofstream(bad / "content" / "regions.toml") <<
            "[region.bad]\n"
            "name = \"Bad\"\n"
            "weight = -1\n"
            "asteroids = { count = [5, 2], across = 3 }\n"
            "rocks = { rock = 10, floor = 5, nothing = 1 }\n"
            "colour = \"red\"\n"
            "\n[[region.bad.derelict]]\n"
            "layout = \"missing_layout\"\n"
            "\n[[region.bad.derelict]]\n"
            "layout = \"old_relay\"\n"
            "loot = { water = [1, 2], iron = [5, 1] }\n"
            "chance = 2\n"
            "\n[region.fine]\n"
            "asteroids = { count = 3 }\n";
        const content::report& r = content::load((bad / "content").string());
        int errors = 0, warnings = 0;
        for (const auto& m : r.messages)
            if (m.where.find("regions.toml") != std::string::npos)
            {
                (m.error ? errors : warnings)++;
                std::cout << "    " << (m.error ? "error " : "warning ") << m.where << ": " << m.text << "\n";
            }
        check(errors == 8 && warnings == 1, "a bad regions.toml: " + std::to_string(errors) + " errors (8 expected), " + std::to_string(warnings) + " warning (the unknown field)");
        const regionKindInfo* b = findRegionKind("bad");
        const regionKindInfo* fine = findRegionKind("fine");
        check(b && b->weight == 1.0 && b->asteroidsMax == 0 && b->acrossMin == 3 && b->acrossMax == 3 && b->rocks.size() == 1 && b->rocks[0].first == "rock" &&
            b->derelicts.size() == 1 && b->derelicts[0].layout == "old_relay" && b->derelicts[0].loot.empty() && b->derelicts[0].chance == 1.0,
            "what was wrong left at its default or out; what was right kept");
        check(fine && fine->name == "fine" && fine->asteroidsMin == 3 && fine->asteroidsMax == 3 && fine->rocks.size() == 1 && fine->rocks[0].first == "rock",
            "a kind with asteroids but no rocks: plain rock; its name its key");
        content::load(game + "/content");
        field = findRegionKind("asteroid_field");
        ice = findRegionKind("ice_field");
        relay = findRegionKind("derelict_station");
        check(field && relay && !findRegionKind("bad"), "the game's own content loaded again");
    }

    // ---- a new game's regions, from a seed ----
    simulationManager sim;
    world w(tm, sim);
    vessel& home = w.add("genTest", false);
    decks::startingStation(home.layout);
    w.startingRegions(777);
    simulationManager sim2;
    world twin(tm, sim2);
    decks::startingStation(twin.add("genTwin", false).layout);
    twin.startingRegions(777);
    simulationManager sim3;
    world other(tm, sim3);
    decks::startingStation(other.add("genOther", false).layout);
    other.startingRegions(778);
    bool same = w.regionCount() == twin.regionCount(), differs = false, charted = true, apart = true, far = true;
    for (int r = 1; r < w.regionCount() && same; r++)
    {
        same = same && w.regionAt(r).name == twin.regionAt(r).name && w.regionAt(r).kind == twin.regionAt(r).kind &&
            len(w.regionAt(r).sector - twin.regionAt(r).sector) < 1e-9 && w.regionAt(r).seed == twin.regionAt(r).seed;
        differs = differs || r >= other.regionCount() || w.regionAt(r).name != other.regionAt(r).name || len(w.regionAt(r).sector - other.regionAt(r).sector) > 1e-6;
        charted = charted && !w.regionAt(r).generated && w.bodiesIn(r).empty() && findRegionKind(w.regionAt(r).kind);
        const double d = w.distanceBetween(0, r);
        far = far && d >= regionTuning::nearestMm - 1e-9 && d <= regionTuning::farthestMm + 1e-9;
        for (int q = 1; q < r; q++) apart = apart && w.distanceBetween(q, r) >= regionTuning::apartMm;
        std::cout << "    " << w.regionAt(r).name << " (" << w.regionAt(r).kind << ") " << f(d) << " Mm\n";
    }
    check(w.regionCount() == 1 + regionTuning::startingCount && charted, "seed 777: " + std::to_string(regionTuning::startingCount) + " regions, charted, unexplored, nothing made");
    check(same && differs, "the same seed: the same regions; another seed: others");
    check(far && apart, "18-80 Mm from home, at least 12 Mm apart");
    check(findRegionKind(w.regionAt(1).kind)->asteroidsMax > 0 && w.distanceBetween(0, 1) <= regionTuning::nearestMm + 12.0, "the first, the nearest, has asteroids");

    // ---- an asteroid field made ----
    const int fieldAt = w.addRegionOfKind(*field, 9001, vec2(25.0, 5.0));
    const int fieldTwin = twin.addRegionOfKind(*field, 9001, vec2(25.0, 5.0));
    check(!w.regionAt(fieldAt).generated && std::find(field->names.begin(), field->names.end(), w.regionAt(fieldAt).name) != field->names.end() &&
        w.regionAt(fieldAt).radius == field->radius, "an asteroid field charted: " + w.regionAt(fieldAt).name + ", a name from its kind's list");
    w.generateRegion(fieldAt);
    twin.generateRegion(fieldTwin);
    const size_t countAfter = w.bodiesIn(fieldAt).size();
    w.generateRegion(fieldAt);
    check(w.regionAt(fieldAt).generated && w.bodiesIn(fieldAt).size() == countAfter, "made once: made again, nothing more");
    {
        int asteroids = 0, derelicts = 0, overlaps = 0, outside = 0, cheap = 0;
        std::map<std::string, int> total;
        int secondary = 0, clustered = 0;
        bool sameAsTwin = w.bodiesIn(fieldAt).size() == twin.bodiesIn(fieldTwin).size();
        const std::vector<int> mine = w.bodiesIn(fieldAt), theirs = twin.bodiesIn(fieldTwin);
        for (size_t k = 0; k < mine.size(); k++)
        {
            vessel& v = w.at(mine[k]);
            asteroids += v.kind == bodyKind::asteroid;
            derelicts += v.kind == bodyKind::derelict;
            overlaps += w.overlapping(v, v.gridOffset, 0, 2, true) != nullptr;
            outside += len(v.flight.position - w.regionAt(fieldAt).middle) > w.regionAt(fieldAt).radius;
            cheap += v.owned || !v.onGrid || v.ticking;
            if (sameAsTwin)
            {
                vessel& t = twin.at(theirs[k]);
                sameAsTwin = t.kind == v.kind && t.gridOffset == v.gridOffset && rockCounts(t) == rockCounts(v);
            }
            if (v.kind != bodyKind::asteroid) continue;
            for (const auto& [key, n] : rockCounts(v)) total[key] += n;
            if (!v.ground) continue;
            for (int y = 1; y <= v.ground->depth(); y++)
                for (int x = 1; x <= v.ground->width(); x++)
                {
                    const std::string k = rockOn(v, x, y);
                    if (k.empty() || k == "rock") continue;
                    secondary++;
                    clustered += rockOn(v, x + 1, y) == k || rockOn(v, x - 1, y) == k || rockOn(v, x, y + 1) == k || rockOn(v, x, y - 1) == k;
                }
        }
        int all = 0;
        for (const auto& [key, n] : total) all += n;
        std::string mix;
        for (const auto& [key, n] : total) mix += " " + key + " " + f(100.0 * n / std::max(all, 1), 0) + "%";
        check(asteroids >= field->asteroidsMin && asteroids <= field->asteroidsMax, std::to_string(asteroids) + " asteroids (8-14), " + std::to_string(derelicts) + " derelicts");
        check(overlaps == 0 && outside == 0 && cheap == 0, "on the grid, clear of each other, inside the region, not the player's, frozen");
        check(total.size() == 3 && total["rock"] > total["ironRock"] && total["ironRock"] > total["iceRock"] && total["iceRock"] > 0, "their rock:" + mix);
        check(secondary > 0 && clustered > 0.6 * secondary, "iron and ice rock in clusters: " + std::to_string(clustered) + " of " + std::to_string(secondary) + " columns beside another of theirs");
        check(sameAsTwin, "made again from the same seed in another world: the same bodies, places and rock");
    }

    // ---- an old relay made: the derelict ----
    const int relayAt = w.addRegionOfKind(*relay, 31337, vec2(-30.0, 10.0));
    w.generateRegion(relayAt);
    vessel* wreck = nullptr;
    for (int i : w.bodiesIn(relayAt))
        if (w.at(i).kind == bodyKind::derelict && w.at(i).name.rfind("Old relay", 0) == 0) wreck = &w.at(i);
    check(wreck && !wreck->owned && wreck->onGrid && !wreck->ship, "a derelict: " + (wreck ? wreck->name : std::string("none")) + ", on the grid, nobody's");
    {
        blueprint layout;
        std::string error;
        check(blueprints::load(game + "/derelicts/old_relay.toml", layout, error), "its layout reads (" + error + ")");
        station s(&tm);
        s.appendNewIsoLevel(float(layout.size.x + 4), float(layout.size.y + 4), 64.f);
        decks::addArea(*s.getIsoLevel(0.f), sf::Vector2i(1, 1), layout.size + sf::Vector2i(4, 4));
        const blueprints::pasteResult p = blueprints::paste(*s.getIsoLevel(0.f), layout, sf::Vector2i(3, 3));
        check(p.refused == 0 && p.placed == int(layout.objects.size()), "it pastes whole: " + std::to_string(p.placed) + " things" + (p.refused ? ", refused " + p.firstRefused : ""));
        blueprint fr;
        check(blueprints::load(game + "/derelicts/wrecked_freighter.toml", fr, error), "the freighter's layout reads too");
        station s2(&tm);
        s2.appendNewIsoLevel(float(fr.size.x + 4), float(fr.size.y + 4), 64.f);
        decks::addArea(*s2.getIsoLevel(0.f), sf::Vector2i(1, 1), fr.size + sf::Vector2i(4, 4));
        const blueprints::pasteResult p2 = blueprints::paste(*s2.getIsoLevel(0.f), fr, sf::Vector2i(3, 3));
        check(p2.refused == 0, "and pastes whole: " + std::to_string(p2.placed) + " things" + (p2.refused ? ", refused " + p2.firstRefused : ""));
    }
    if (wreck)
    {
        isometricLevel& deck = *wreck->layout.getIsoLevel(0.f);
        const derelictRule& rule = relay->derelicts[0];
        int inRange = 0, broken = 0, odd = 0, docks = 0, dockBroken = 0;
        double worst = 0.0;
        tileObject* jetty = nullptr;
        tileObject* tank = nullptr;
        for (tileObject* t : things(deck))
        {
            if (t->layer != tileLayer::floor && t->layer != tileLayer::wall && t->layer != tileLayer::fixture) continue;
            const double d = t->damage();
            if (t->type->dock.isDock) { docks++; dockBroken += d > 0.45 + 1e-9; jetty = t; continue; }
            if (t->type->key == "tank") tank = t;
            if (d >= 1.0) broken++;
            else if (d >= rule.damageMin - 1e-9 && d <= rule.damageMax + 1e-9) { inRange++; worst = std::max(worst, d); }
            else odd++;
        }
        check(odd == 0 && inRange > 100 && worst > rule.damageMin + 0.2, "weathered: " + std::to_string(inRange) + " things worn " + f(rule.damageMin, 2) + "-" +
            f(rule.damageMax, 2) + " (the worst " + f(worst, 2) + "), " + std::to_string(broken) + " broken, none outside that");
        check(docks == 1 && dockBroken == 0, "its jetty whole enough to dock at");
        if (jetty)
        {
            const sf::Vector2i hull = jetty->origin - sf::Vector2i(1, 0);
            bool walkway = true;
            for (const sf::Vector2i& t : deck.machineTiles(*jetty)) walkway = walkway && walking::walkable(deck, t);
            check(walkway && walking::walkable(deck, hull) && !walking::wallBetween(deck, jetty->origin, 0) && walking::walkable(deck, hull - sf::Vector2i(1, 0)),
                "a way in: along the jetty, through the door, into the workshop");
        }
        const double iron = lootIn(*wreck, "iron"), iceKg = lootIn(*wreck, "ice"), ore = lootIn(*wreck, "iron_ore");
        const auto range = [&](const std::string& _m) { for (const auto& l : rule.loot) if (l.first == _m) return l.second; return std::pair<double, double>(0, 0); };
        check(iron >= range("iron").first - 1e-6 && iron <= range("iron").second + 1e-6 && iceKg >= range("ice").first - 1e-6 && iceKg <= range("ice").second + 1e-6 &&
            ore <= range("iron_ore").second + 1e-6, "its salvage: " + f(iron, 0) + " kg of iron, " + f(iceKg, 0) + " kg of ice, " + f(ore, 0) + " kg of iron ore, in its containers");
        int holding = 0, stores = 0;
        for (tileObject* t : things(deck))
            if (storage::isStore(*t) && !t->type->dock.isDock) { stores++; holding += storage::usedKg(*t) > 0.0; }
        check(holding >= 2 && lootIn(*wreck, "iron") > 0.0, "spread over " + std::to_string(holding) + " of its " + std::to_string(stores) + " containers");
        if (tank)
        {
            tileObject fresh(&tm, "tank", sf::Vector2f(0.f, 0.f));
            double full = 0.0, left = 0.0;
            for (const auto& h : fresh.contents()) full += h.amount;
            for (const auto& h : tank->contents()) left += h.amount;
            check(full > 0.0 && left <= 0.25 * full + 1e-6, "its tank mostly drained: " + f(left, 0) + " L of " + f(full, 0) + " L left");
        }
    }

    // ---- a ship docks at it, and the way across ----
    vessel& ship = w.newShip(smallShip::layout);
    for (int i = 0; i < 5; i++) sim.step();
    w.jumpTo(ship, relayAt);
    w.character.placed = true;
    w.character.vessel = w.numberOf(ship);
    w.updateActive();
    check(w.regionAt(relayAt).active && wreck && wreck->ticking, "the ship (with the player) there: the region ticks, the derelict with it");
    if (wreck)
    {
        const world::dockChoice* choice = nullptr;
        const std::vector<world::dockChoice> choices = w.dockChoices(ship);
        for (const auto& c : choices)
            if (c.dock.owner == wreck && c.usable) choice = &c;
        std::string why;
        check(choice && w.startDocking(ship, choice->dock, &why), "its jetty is one of the ship's docks: sent to dock (" + why + ")");
        int steps = 0;
        while (steps < 20000 && !(w.linkOf(ship) && w.linkOf(ship)->docked)) { sim.step(); steps++; }
        check(w.linkOf(ship) && w.linkOf(ship)->docked, "docked at the derelict after " + f(steps * 0.1, 0) + " s");
        // across: from the ship's collar onto the jetty and in
        walking::ground g(*ship.layout.getIsoLevel(0.f));
        sf::Vector2i offset;
        for (const besideVessel& b : w.beside(ship))
            if (b.other == wreck)
            {
                g.beside.push_back({ wreck->layout.getIsoLevel(float(0 + 0)), b.offset });
                offset = b.offset;
            }
        check(g.beside.size() == 1, "the derelict beside the docked ship");
        const dockLink* link = w.linkOf(ship);
        if (link && g.beside.size() == 1)
        {
            // the ship's collar, then the derelict's tiles from its dock back along the jetty to the door and in
            bool across = walking::walkable(g, link->shipTile);
            const sf::Vector2i dock = link->hostTile + offset;
            int walked = 0;
            for (sf::Vector2i t = dock; t.x >= dock.x - 5; t.x--, walked++)
            {
                across = across && walking::walkable(g, t);
                if (t != dock) across = across && !walking::wallBetween(g, t + sf::Vector2i(1, 0), 0);
            }
            across = across && link->shipTile == dock + sf::Vector2i(1, 0) && !walking::wallBetween(g, link->shipTile, 0);
            check(across, "walkable from the ship's collar across the jetty (" + std::to_string(walked) + " tiles) and in through the door");
        }
    }

    // ---- saved and loaded ----
    fs::create_directories(cases);
    fs::current_path(cases);
    {
        gameManager files;
        const int unexplored = 2;
        const std::string unexploredName = w.regionAt(unexplored).name, relayName = w.regionAt(relayAt).name;
        const std::string wreckName = wreck ? wreck->name : "";
        const double ironSaved = wreck ? lootIn(*wreck, "iron") : 0.0;
        const int brokenSaved = wreck ? brokenIn(*wreck) : 0;
        const int regionsSaved = w.regionCount(), bodiesSaved = w.count();
        worldFiles::save(w, files);
        check(worldFiles::load(w, files, tm), "saved and loaded");
        vessel* back = nullptr;
        for (int i = 0; i < w.count(); i++) if (w.at(i).name == wreckName) back = &w.at(i);
        check(w.regionCount() == regionsSaved && w.count() == bodiesSaved, "every region and body back (" + std::to_string(regionsSaved) + ", " + std::to_string(bodiesSaved) + ")");
        check(!w.regionAt(w.regionNamed(unexploredName)).generated && w.regionAt(w.regionNamed(relayName)).generated && w.regionAt(w.regionNamed(relayName)).kind == "derelict_station",
            "what was made, made; what wasn't, still unexplored");
        check(back && back->kind == bodyKind::derelict && !back->owned && back->onGrid && std::abs(lootIn(*back, "iron") - ironSaved) < 1e-6 && brokenIn(*back) == brokenSaved,
            "the derelict as it was: its salvage, its damage (" + std::to_string(brokenSaved) + " broken)");
        w.generateRegion(w.regionNamed(unexploredName));
        check(w.regionAt(w.regionNamed(unexploredName)).generated && w.bodiesIn(w.regionNamed(unexploredName)).size() > 0,
            "the unexplored one made when asked: " + std::to_string(w.bodiesIn(w.regionNamed(unexploredName)).size()) + " bodies");
    }
    fs::current_path(game);

    std::cout << (failures == 0 ? "ALL PASSED" : "SOME FAILED") << ", failures=" << failures << std::endl;
    return failures == 0 ? 0 : 1;
}
