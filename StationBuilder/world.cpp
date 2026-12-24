#include "world.h"
#include "progression.h"
#include "simulation.h"
#include "gameManager.h"
#include "decks.h"
#include "blueprint.h"
#include <toml++/toml.hpp>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>

const char* bodyKindName(bodyKind _kind)
{
	switch (_kind)
	{
	case bodyKind::ship: return "ship";
	case bodyKind::derelict: return "derelict";
	case bodyKind::asteroid: return "asteroid";
	case bodyKind::surface: return "surface";
	default: return "station";
	}
}

bodyKind bodyKindFrom(const std::string& _name, bodyKind _otherwise)
{
	for (bodyKind k : { bodyKind::station, bodyKind::ship, bodyKind::derelict, bodyKind::asteroid, bodyKind::surface })
		if (_name == bodyKindName(k))
			return k;
	return _otherwise;
}

vessel::vessel(textureManager& _textures, const std::string& _name, bool _ship)
	: name(_name), ship(_ship), kind(_ship ? bodyKind::ship : bodyKind::station), layout(&_textures),
	power(layout), liquid(layout, &power), heat(layout, &power), items(layout),
	machines(layout, &power, &liquid, &heat), flight(layout, &power, &liquid, _ship), repairs(layout), levelling(layout),
	mining(layout, &power)
{
	art = &_textures;
	//as main.cpp wired the station's: heat exchangers and machines warm the air; the liquid, the thermostats, hot
	//generators and cables read the air's temperature
	heat.addHeatSource(&liquid);
	heat.addHeatSource(&machines);
	liquid.setTemperatureSource(&heat);
	power.setTemperatureSource(&heat);
	layout.setStationName(_name);
}

terrain* vessel::makeGround()
{
	ground = std::make_unique<terrain>();
	flight.setGround(ground.get());
	layout.setGround(ground.get());
	levelling.setGround(ground.get());
	return ground.get();
}

world::world(textureManager& _textures, simulationManager& _simulation)
	: textures(&_textures), sim(&_simulation)
{
	//docking goes first each tick: docked ships held in place before they (don't) fly
	ticker.owner = this;
	sim->addSystem(&ticker);
	//home: the station's region
	region home;
	home.name = "Home";
	home.kind = "home";
	regions.push_back(home);
}

world::~world()
{
	sim->removeSystem(&ticker);
	for (const std::unique_ptr<vessel>& v : vessels)
		setTicking(*v, false);
}

void world::setTicking(vessel& _body, bool _on)
{
	if (_body.ticking == _on)
		return;
	_body.ticking = _on;
	//each tick: its power, then liquids, heat, item tubes and machines (as before), then its flight, which uses that
	//tick's power and fuel
	for (simulationSystem* s : std::initializer_list<simulationSystem*>{ &_body.power, &_body.liquid, &_body.heat, &_body.items, &_body.machines,
		&_body.flight, &_body.repairs, &_body.levelling, &_body.mining, &_body.limpets })
	{
		if (_on)
			sim->addSystem(s);
		else
			sim->removeSystem(s);
	}
}

double world::gameSeconds() const
{
	return sim->getSimTime();
}

vessel& world::add(const std::string& _name, bool _ship)
{
	vessels.push_back(std::make_unique<vessel>(*textures, _name, _ship));
	vessel& v = *vessels.back();
	//the first body is the station: on its region's grid, where the grid is set from
	if (vessels.size() == 1 && !_ship)
		v.onGrid = true;
	//levelling its terrain may use the containers on the bodies beside it (ships landed or parked there) as well
	vessel* body = &v;
	v.levelling.setMoreStores([this, body](std::vector<tileObject*>& _list) {
		for (const besideVessel& b : beside(*body))
			levellingSystem::storesOn(b.other->layout, _list);
	});
	//a ship's mining lasers work on the asteroids it is parked beside
	v.mining.setTargets([this, body](std::vector<miningTarget>& _list) {
		if (!body->ship || !body->onGrid)
			return false;
		for (const besideVessel& b : beside(*body))
			if (b.other->kind == bodyKind::asteroid && b.other->ground)
				_list.push_back({ b.other->ground.get(), b.other->name, b.corner, b.turn, b.deckOffset });
		return true;
	});
	//what they cut flies off as loose pieces, and floats a little over the ground near by
	auto onRegionGrid = [this, body](const miningTarget& _at, sf::Vector2i _tile) {
		gridSpot spot;
		spotOf(*body, spot);
		const vec2 on = spot.toGrid(_at.toShip(vec2(_tile.x, _tile.y)));
		return sf::Vector2i(int(std::lround(on.x)), int(std::lround(on.y)));
	};
	v.mining.setLoose([this, body, onRegionGrid](const miningTarget& _from, sf::Vector2i _tile, int _top, const std::vector<std::pair<std::string, double>>& _yields) {
		const sf::Vector2i on = onRegionGrid(_from, _tile);
		const double top = double(_top + (_from.deckOffset + body->deckOffset) * terrainTuning::stepsPerDeck);
		int k = int(pieces.all().size());
		for (const auto& [material, kg] : _yields)
		{
			const int parts = std::clamp(int(std::ceil(kg / limpetTuning::pieceKg - 1e-9)), 1, limpetTuning::mostPieces);
			for (int i = 0; i < parts; i++, k++)
			{
				orePiece p;
				p.region = body->region;
				p.material = material;
				p.kg = kg / parts;
				p.thrown = gameSeconds();
				p.from = sf::Vector2<double>(on.x, on.y);
				p.fromHeight = top;
				//round the cut, no two the same way
				const double way = 2.399963 * (k + on.x * 3 + on.y * 7), far = 0.8 + 0.35 * ((k * 5 + on.x) % 5);
				p.at = p.from + sf::Vector2<double>(std::cos(way), std::sin(way)) * far;
				p.height = std::max(top, topAt(p.region, p.at)) + 1.0 + 0.3 * ((k * 3 + on.y) % 4);
				pieces.add(p);
			}
		}
	}, [this, body, onRegionGrid](const miningTarget& _at, sf::Vector2i _tile) {
		const sf::Vector2i on = onRegionGrid(_at, _tile);
		return pieces.countNear(body->region, sf::Vector2<double>(on.x, on.y), limpetTuning::pileRadius);
	});
	v.limpets.setWorld(this);
	updateActive();
	return v;
}

//---- regions ----

int world::addRegion(const std::string& _name, const std::string& _kind, std::uint32_t _seed)
{
	region r;
	r.name = _name;
	r.kind = _kind;
	r.seed = _seed;
	r.active = false;
	regions.push_back(r);
	updateActive();
	return int(regions.size()) - 1;
}

int world::regionNamed(const std::string& _name) const
{
	for (int i = 0; i < regionCount(); i++)
		if (regions[size_t(i)].name == _name)
			return i;
	return -1;
}

std::vector<int> world::bodiesIn(int _region) const
{
	std::vector<int> list;
	for (int i = 0; i < count(); i++)
		if (vessels[size_t(i)]->region == _region)
			list.push_back(i);
	return list;
}

void world::updateActive()
{
	for (region& r : regions)
		r.active = false;
	auto activate = [&](int _region) {
		if (_region >= 0 && _region < regionCount())
			regions[size_t(_region)].active = true;
	};
	for (const std::unique_ptr<vessel>& v : vessels)
		if (v->owned)
			activate(v->region);
	if (character.placed && character.vessel >= 0 && character.vessel < count())
		activate(vessels[size_t(character.vessel)]->region);
	//(a ship in transit is in no region: it ticks if it is the player's)
	for (const std::unique_ptr<vessel>& v : vessels)
		setTicking(*v, v->region < 0 ? v->owned : v->region < regionCount() && regions[size_t(v->region)].active);
}

world::step world::walkPlayer(sf::Vector2f _way, float _seconds)
{
	step done;
	player& you = character;
	if (!you.placed || you.vessel < 0 || you.vessel >= count())
		return done;
	vessel& here = at(you.vessel);
	if (you.deck < 0 || you.deck >= here.layout.getLayerListSize())
		return done;
	//what it walks on: its deck, and the decks of the bodies beside it on the region grid at its height
	walking::ground under(*here.layout.getIsoLevel(float(you.deck)));
	//on a body with terrain, the player walks on its surface, and the deck goes with the height
	under.land = here.ground.get();
	under.decks = here.layout.getLayerListSize();
	//(off terrain, its height is its deck's floor)
	if (!here.ground)
		you.height = double(you.deck * terrainTuning::stepsPerDeck);
	under.height = you.height;
	std::vector<besideVessel> nextTo, nextToLand, turned;
	for (const besideVessel& b : beside(here))
	{
		//a body with terrain beside it (the ground a ship has landed on): its floors, at its heights
		const bool ontoGround = b.other->ground && !here.ground;
		const double heightOffset = -double(b.deckOffset * terrainTuning::stepsPerDeck);
		const int theirDeck = you.deck - b.deckOffset;
		if (!ontoGround && (theirDeck < 0 || theirDeck >= b.other->layout.getLayerListSize()))
			continue;
		const isometricLevel* deck = ontoGround ? nullptr : b.other->layout.getIsoLevel(float(theirDeck));
		if (b.apart)
		{
			//(only those the player is by)
			const vec2 on = b.toOther(vec2(you.position));
			if (deck && (on.x < -2.0 || on.y < -2.0 || on.x > deck->getSizeW() + 3.0 || on.y > deck->getSizeH() + 3.0))
				continue;
			under.turned.push_back({ deck, ontoGround ? b.other->ground.get() : nullptr, b.corner, b.turn, heightOffset });
			turned.push_back(b);
		}
		else if (ontoGround)
		{
			under.besideLand.push_back({ b.other->ground.get(), b.offset, heightOffset });
			nextToLand.push_back(b);
		}
		else
		{
			under.beside.push_back({ deck, b.offset });
			nextTo.push_back(b);
		}
	}
	done.moved = you.walk(under, _way, _seconds);
	//stepped onto a body beside it: it is on that one now
	const int onto = walking::deckUnder(under, you.position);
	if (onto < 0)
		return done;
	std::vector<besideVessel> all = nextTo;
	all.insert(all.end(), nextToLand.begin(), nextToLand.end());
	all.insert(all.end(), turned.begin(), turned.end());
	const besideVessel& b = all[size_t(onto)];
	done.onto = b;
	you.position = sf::Vector2f(b.toOther(vec2(you.position)));
	you.facing = sf::Vector2f(turning::turnedPlace(vec2(you.facing), -b.turn));
	you.deck -= b.deckOffset;
	//its height in the other body's heights: onto terrain, the floor it stepped onto there; onto decks, the deck's floor
	you.height -= double(b.deckOffset * terrainTuning::stepsPerDeck);
	if (b.other->ground && !here.ground)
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
	you.vessel = numberOf(*b.other);
	updateActive();
	return done;
}

//---- the region grid ----

bool world::gridPlace(const vessel& _body, sf::Vector2i& _offset, int& _deckOffset) const
{
	if (_body.onGrid)
	{
		_offset = _body.gridOffset;
		_deckOffset = _body.deckOffset;
		return true;
	}
	//docked to something on the grid: its tile + the link's offset is the host's tile
	for (const dockLink& l : dockLinks)
	{
		sf::Vector2i hostOffset;
		int hostDecks = 0;
		if (l.docked && l.ship == &_body && l.host->onGrid && gridPlace(*l.host, hostOffset, hostDecks))
		{
			_offset = l.offset + hostOffset;
			_deckOffset = l.deckOffset + hostDecks;
			return true;
		}
	}
	return false;
}

namespace
{
	//two tiles meet (more than touch), or come within _gap tiles: the middle of one among the other's, and how it is turned
	bool tilesMeet(vec2 _off, int _turn, double _gap = 0.0)
	{
		const bool slanting = (_turn & 1) != 0;
		const double half = std::sqrt(0.5), reach = (slanting ? 0.5 + half : 1.0) + _gap - 0.02;
		if (std::abs(_off.x) >= reach || std::abs(_off.y) >= reach)
			return false;
		return !slanting || (std::abs(_off.x + _off.y) * half < reach && std::abs(_off.x - _off.y) * half < reach);
	}
}

bool gridSpot::over(sf::Vector2i _own, sf::Vector2i _grid) const
{
	return tilesMeet(toGrid(vec2(_own.x, _own.y)) - vec2(_grid.x, _grid.y), turn);
}

gridSpot world::spotAt(const vessel& _body, sf::Vector2i _offset, int _deckOffset, int _turn)
{
	gridSpot spot;
	spot.offset = _offset;
	spot.deckOffset = _deckOffset;
	spot.turn = turning::wrap(_turn);
	station& decks = const_cast<station&>(_body.layout);
	if (decks.getLayerListSize() > 0)
	{
		const isometricLevel& low = *decks.getIsoLevel(0.f);
		spot.pivot = sf::Vector2i((int(low.getSizeW()) + 1) / 2, (int(low.getSizeH()) + 1) / 2);
	}
	return spot;
}

bool world::spotOf(const vessel& _body, gridSpot& _spot) const
{
	sf::Vector2i offset;
	int decks = 0;
	if (!gridPlace(_body, offset, decks))
		return false;
	//(docked, it is as square as what it is docked to)
	_spot = spotAt(_body, offset, decks, _body.onGrid ? _body.gridTurn : 0);
	return true;
}

double world::heightOf(const vessel& _body) const
{
	sf::Vector2i offset;
	int decks = 0;
	return gridPlace(_body, offset, decks) ? double(decks) : _body.height;
}

void world::tickHeights(double _dt)
{
	for (const std::unique_ptr<vessel>& v : vessels)
	{
		if (!v->ship || !v->ticking)
			continue;
		const dockLink* link = linkOf(*v);
		if (v->onGrid || v->region < 0 || (link && link->docked))
		{
			v->height = v->region < 0 ? 0.0 : heightOf(*v);
			v->climbing = 0.0;
			continue;
		}
		if (v->aloft())
		{
			v->height = dockTuning::overGround;
			v->climbing = 0.0;
			continue;
		}
		//in space it stays as high as it is until it has somewhere to come level with
		const vessel* site = surfaceOf(v->region);
		const bool overPlanet = site && site->ground->width() > 64;
		double wanted = overPlanet ? dockTuning::overGround : v->height;
		if (v->flight.order == flightOrder::dock && (v->parking || link))
		{
			const double there = link ? link->deckOffset + heightOf(*link->host) : double(v->parkDeck);
			const vec2 d = v->flight.berth - v->flight.position;
			const double metres = std::sqrt(d.x * d.x + d.y * d.y);
			if (overPlanet)
				wanted = there + std::max(wanted - there, 0.0) * std::clamp((metres - 1.0) / dockTuning::descendWithin, 0.0, 1.0);
			else if (metres < dockTuning::levelWithin)
				wanted = there;
		}
		const double climb = std::clamp(wanted - v->height, -dockTuning::climbRate * _dt, dockTuning::climbRate * _dt);
		v->height += climb;
		v->climbing = _dt > 0.0 ? climb / _dt : 0.0;
	}
}

vec2 world::middleAt(const vessel& _body, const gridSpot& _spot)
{
	return (_spot.toGrid(_body.flight.centreOnGrid()) - vec2(0.5, 0.5)) * shipTuning::tileMetres;
}

vec2 world::gridCorner(int _region)
{
	region& r = regions[size_t(_region)];
	if (!r.gridSet)
	{
		//from the first body on it (the station): the grid is where that body's grid is now
		r.gridCorner = r.middle;
		for (const std::unique_ptr<vessel>& v : vessels)
		{
			if (v->region != _region || !v->onGrid)
				continue;
			v->flight.update();
			r.gridCorner = v->flight.position - middleAt(*v, spotAt(*v, v->gridOffset, v->deckOffset, v->gridTurn));
			break;
		}
		r.gridSet = true;
	}
	return r.gridCorner;
}

void world::placeOnGrid(vessel& _body, sf::Vector2i _offset, int _deckOffset, int _turn)
{
	const vec2 corner = gridCorner(_body.region);
	_body.onGrid = true;
	_body.gridOffset = _offset;
	_body.gridTurn = turning::wrap(_turn);
	_body.deckOffset = _deckOffset;
	_body.parking = false;
	flightSystem& f = _body.flight;
	f.update();
	f.position = corner + middleAt(_body, spotAt(_body, _offset, _deckOffset, _turn));
	f.velocity = vec2(0.0, 0.0);
	f.heading = _body.gridTurn * turning::eighth;
	f.spin = 0.0;
	if (_body.ship)
	{
		f.docked = true;   //held by the world, as a docked ship is
		f.order = flightOrder::none;
		f.clearTrail();
	}
}

void world::clearGrounds(int _region)
{
	for (const std::unique_ptr<vessel>& v : vessels)
		if (v->ground && v->region == _region)
			clearGround(*v);
}

void world::clearGround(vessel& _body)
{
	if (!_body.ground)
		return;
	//only when something has changed: its own decks, or what is on the grid with it
	const std::vector<besideVessel> others = beside(_body);
	std::vector<std::uint64_t> now = { _body.ground->revision(), _body.layout.getRevision() };
	for (const besideVessel& b : others)
		for (std::uint64_t v : { b.other->layout.getRevision(), std::uint64_t(b.gridOffset.x), std::uint64_t(b.gridOffset.y), std::uint64_t(b.heading), std::uint64_t(b.deckOffset) })
			now.push_back(v);
	if (now == _body.clearedFor)
		return;
	_body.clearedFor = now;
	terrain& ground = *_body.ground;
	auto under = [&](station& _decks, const besideVessel* _beside, int _deckOffset) {
		for (int k = 0; k < _decks.getLayerListSize(); k++)
		{
			const isometricLevel& level = *_decks.getIsoLevel(float(k));
			const int floor = (k + _deckOffset) * terrainTuning::stepsPerDeck, across = int(level.getSizeW());
			for (int i : level.builtTiles())
			{
				const vec2 own(i % across + 1, i / across + 1), at = _beside ? _beside->toViewed(own) : own;
				const sf::Vector2i middle(int(std::lround(at.x)), int(std::lround(at.y)));
				//(a turned ship's tile lies over parts of several)
				const int round = _beside && _beside->apart ? 1 : 0;
				for (int dy = -round; dy <= round; dy++)
					for (int dx = -round; dx <= round; dx++)
					{
						const sf::Vector2i t = middle + sf::Vector2i(dx, dy);
						if (!ground.inside(t.x, t.y) || ground.detailCleared(t.x, t.y) || (round && !tilesMeet(at - vec2(t.x, t.y), _beside->turn)))
							continue;
						//(a deck well over the ground, or down in a cave under it, leaves it be)
						const std::array<int, 4> top = ground.topOf(t.x, t.y);
						if (std::abs(*std::max_element(top.begin(), top.end()) - floor) <= terrainTuning::stepsPerDeck)
							ground.clearDetail(t.x, t.y);
					}
			}
		}
	};
	under(_body.layout, nullptr, 0);
	for (const besideVessel& b : others)
		under(b.other->layout, &b, b.deckOffset);
}

void world::holdGrounded()
{
	for (const std::unique_ptr<vessel>& v : vessels)
	{
		if (!v->ticking)
			continue;
		flightSystem& f = v->flight;
		if (v->onGrid)
		{
			//at its place on the grid, still (its centre of mass moves as it is built on; its grid doesn't)
			const vec2 corner = gridCorner(v->region);
			f.update();
			f.position = corner + middleAt(*v, spotAt(*v, v->gridOffset, v->deckOffset, v->gridTurn));
			f.velocity = vec2(0.0, 0.0);
			f.heading = v->gridTurn * turning::eighth;
			f.spin = 0.0;
			if (v->ship)
				f.docked = true;
		}
		else if (v->parking)
		{
			//flying in to park: given another order, it is off; there and still, it is on the grid
			if (f.order != flightOrder::dock)
			{
				v->parking = false;
				continue;
			}
			const vec2 corner = gridCorner(v->region);
			f.berth = corner + middleAt(*v, spotAt(*v, v->parkOffset, v->parkDeck, v->parkTurn));
			f.berthHeading = v->parkTurn * turning::eighth;
			f.berthOutwards = vec2(0.0, 0.0);
			if (f.readyToLatch() && std::abs(v->height - v->parkDeck) < 0.01)   //(come down to it)
				placeOnGrid(*v, v->parkOffset, v->parkDeck, v->parkTurn);
		}
	}
}

vessel* world::overlapping(const vessel& _body, sf::Vector2i _offset, int _deckOffset, int _gap, bool _wholeAreas, int _turn) const
{
	station& mine = const_cast<station&>(_body.layout);
	const gridSpot here = spotAt(_body, _offset, _deckOffset, _turn);
	for (const std::unique_ptr<vessel>& other : vessels)
	{
		if (other.get() == &_body || other->region != _body.region)
			continue;
		gridSpot there;
		if (!spotOf(*other, there))
			continue;
		const int theirDecks = there.deckOffset, turnedBy = here.turn - there.turn;
		//(square to each other, their tiles lie on each other's)
		const bool square = here.turn == 0 && there.turn == 0;
		const int round = square ? _gap : _gap + 1;
		station& theirs = other->layout;
		for (int deck = 0; deck < mine.getLayerListSize(); deck++)
		{
			const int theirDeck = deck + _deckOffset - theirDecks;
			if (theirDeck < 0 || theirDeck >= theirs.getLayerListSize())
				continue;
			const isometricLevel& a = *mine.getIsoLevel(float(deck));
			const isometricLevel& b = *theirs.getIsoLevel(float(theirDeck));
			const int w = int(a.getSizeW()), h = int(a.getSizeH());
			for (int y = 1; y <= h; y++)
				for (int x = 1; x <= w; x++)
				{
					if (!a.inArea({ x, y }) || !takenAt(_body, deck, { x, y }))
						continue;
					//its tile on their grid, and round it by the gap
					const vec2 on = there.toOwn(here.toGrid(vec2(x, y)));
					const sf::Vector2i at(int(std::lround(on.x)), int(std::lround(on.y)));
					for (int dy = -round; dy <= round; dy++)
						for (int dx = -round; dx <= round; dx++)
						{
							const sf::Vector2i t(at.x + dx, at.y + dy);
							if ((square || tilesMeet(on - vec2(t.x, t.y), turnedBy, _gap)) && b.isInLevel(t) && b.inArea(t) && (_wholeAreas || takenAt(*other, theirDeck, t)))
								return other.get();
						}
				}
		}
	}
	return nullptr;
}

bool world::takenAt(const vessel& _body, int _deck, sf::Vector2i _tile)
{
	station& decks = const_cast<station&>(_body.layout);
	if (_deck >= 0 && _deck < decks.getLayerListSize())
	{
		const isometricLevel& level = *decks.getIsoLevel(float(_deck));
		if (level.isInLevel(_tile) && level.levelTiles[size_t(level.coords2TileIndex(_tile.x, _tile.y))].hasAnything())
			return true;
	}
	return _body.ground && _body.ground->solidWithin(_tile.x, _tile.y, _deck * terrainTuning::stepsPerDeck, (_deck + 1) * terrainTuning::stepsPerDeck);
}

double world::topAt(int _region, sf::Vector2<double> _at) const
{
	double top = -1e6;
	for (const std::unique_ptr<vessel>& v : vessels)
	{
		gridSpot spot;
		if (v->region != _region || !spotOf(*v, spot))
			continue;
		const vec2 at = spot.toOwn(_at);
		const sf::Vector2i tile(int(std::lround(at.x)), int(std::lround(at.y)));
		const double base = double(spot.deckOffset * terrainTuning::stepsPerDeck);
		if (v->ground && v->ground->inside(tile.x, tile.y) && v->ground->hasGround(tile.x, tile.y))
			top = std::max(top, base + v->ground->columnTop(tile.x, tile.y));
		for (int lv = v->layout.getLayerListSize() - 1; lv >= 0; lv--)
		{
			const isometricLevel& level = *v->layout.getIsoLevel(float(lv));
			if (level.isInLevel(tile) && level.levelTiles[size_t(level.coords2TileIndex(tile.x, tile.y))].hasAnything())
			{
				top = std::max(top, base + (lv + 1) * terrainTuning::stepsPerDeck);
				break;
			}
		}
	}
	return top;
}

double world::groundUnder(const vessel& _body) const
{
	const vessel* site = _body.region >= 0 ? surfaceOf(_body.region) : nullptr;
	if (!site || !site->ground)
		return 0.0;
	const sf::Vector2<double> middle = site->flight.centreOnGrid();
	const vec2 off = _body.flight.position - site->flight.position;
	const double x = std::clamp(middle.x + off.x / shipTuning::tileMetres, 1.0, double(site->ground->width()));
	const double y = std::clamp(middle.y + off.y / shipTuning::tileMetres, 1.0, double(site->ground->depth()));
	return heightOf(*site) + site->ground->surfaceAt(x, y) / terrainTuning::stepsPerDeck;
}

sf::Vector2i world::nearestGridOffset(const vessel& _body, int _turn)
{
	const vec2 corner = gridCorner(_body.region);
	const_cast<vessel&>(_body).flight.update();
	const vec2 at = (_body.flight.position - middleAt(_body, spotAt(_body, sf::Vector2i(), 0, _turn)) - corner) / shipTuning::tileMetres;
	return sf::Vector2i(int(std::lround(at.x)), int(std::lround(at.y)));
}

bool world::parkHere(vessel& _ship, std::string* _whyNot)
{
	auto refuse = [&](const std::string& _why) {
		if (_whyNot)
			*_whyNot = _why;
		return false;
	};
	if (!_ship.ship)
		return refuse("only ships park");
	if (_ship.region < 0 || _ship.travel.phase != 0)
		return refuse("it is travelling: call that off first");
	if (_ship.onGrid)
		return refuse("it is parked already");
	if (_ship.aloft())
	{
		//from orbit: down to the site's middle, and on from there
		if (_ship.orbit.phase != orbitPhase::orbit)
			return refuse(_ship.orbit.phase == orbitPhase::up ? "it is going up to orbit" : "it is coming down already");
		_ship.flight.update();
		if (_ship.flight.status().helms == 0)
			return refuse("it has no flight console");
		if (!_ship.flight.status().helmPowered)
			return refuse("its flight console has no power");
		_ship.orbit.phase = orbitPhase::down;
		_ship.orbit.down = 0.0;
		_ship.orbit.note.clear();
		_ship.flight.position = siteMiddle(_ship.region);
		return true;
	}
	_ship.orbit = orbitPlan();   //(about to go up: not now)
	if (const dockLink* link = linkOf(_ship); link && link->docked)
		return refuse("it is docked: undock first");
	//as it points now, to the nearest of the eight headings
	const int pointing = turning::nearest(_ship.flight.heading);
	int turn = pointing;
	sf::Vector2i offset = nearestGridOffset(_ship, turn);
	int deck = 0;
	if (surfaceOf(_ship.region))
	{
		//a planet's surface: down onto the nearest flat ground. where it fits no other way, turned as little as it can be
		bool found = false;
		for (const int by : { 0, 1, -1, 2, -2, 3, -3, 4 })
		{
			turn = turning::wrap(pointing + by);
			if ((found = landingPlace(_ship, nearestGridOffset(_ship, turn), offset, deck, 80, turn)))
				break;
		}
		if (!found)
			return refuse("no flat ground near enough to land on: fly over flatter ground, or level some");
	}
	//(it may park flush against something, touching: the player can walk across where their floors meet)
	else if (const vessel* in = overlapping(_ship, offset, 0, 0, false, turn))
		return refuse("it would overlap " + in->name + ": fly it clear first");
	if (const dockLink* link = linkOf(_ship))
		dropLinks(_ship);   //(on its way to a dock: that is off)
	_ship.parking = true;
	_ship.parkOffset = offset;
	_ship.parkDeck = deck;
	_ship.parkTurn = turn;
	_ship.flight.update();
	_ship.flight.dockAt(gridCorner(_ship.region) + middleAt(_ship, spotAt(_ship, offset, deck, turn)), turn * turning::eighth, vec2(0.0, 0.0));
	return true;
}

bool world::planetIn(int _region) const
{
	if (_region < 0 || _region >= regionCount())
		return false;
	if (const vessel* site = surfaceOf(_region))
		return site->ground->width() > 64;
	const region& r = regions[size_t(_region)];
	const regionKindInfo* kind = r.generated ? nullptr : findRegionKind(r.kind);
	return kind && kind->hasSurface;
}

vec2 world::siteMiddle(int _region)
{
	const vessel* site = surfaceOf(_region);
	if (!site)
		return regions[size_t(_region)].middle;
	return gridCorner(_region) + (vec2(site->gridOffset.x, site->gridOffset.y) + vec2(site->ground->width(), site->ground->depth()) * 0.5) * shipTuning::tileMetres;
}

void world::holdInOrbit(vessel& _ship)
{
	_ship.orbit = orbitPlan();
	_ship.orbit.phase = orbitPhase::orbit;
	_ship.height = dockTuning::overGround;
	_ship.climbing = 0.0;
	flightSystem& f = _ship.flight;
	f.manual = false;
	f.order = flightOrder::none;
	f.velocity = vec2(0.0, 0.0);
	f.spin = 0.0;
	f.docked = true;   //(held: nothing fires)
	f.clearTrail();
}

bool world::goToOrbit(vessel& _ship, std::string* _whyNot)
{
	auto refuse = [&](const std::string& _why) {
		if (_whyNot)
			*_whyNot = _why;
		return false;
	};
	if (!_ship.ship)
		return refuse("only ships fly");
	if (_ship.region < 0)
		return refuse("it is in transit");
	if (!planetIn(_ship.region) || !surfaceOf(_ship.region))
		return refuse("there is no planet here to orbit");
	if (_ship.aloft())
		return refuse(_ship.orbit.phase == orbitPhase::orbit ? "it is in orbit already" : _ship.orbit.phase == orbitPhase::up ? "it is on its way up" : "it is coming down: let it finish");
	if (const dockLink* link = linkOf(_ship); link && link->docked)
		return refuse("it is docked: undock first");
	_ship.flight.update();
	const flightStatus& st = _ship.flight.status();
	if (st.helms == 0)
		return refuse("it has no flight console");
	if (!st.helmPowered)
		return refuse("its flight console has no power");
	if (st.engines == 0)
		return refuse("it has no main engine");
	if (_ship.onGrid)
		leaveGrid(_ship);
	_ship.parking = false;
	if (linkOf(_ship))
		dropLinks(_ship);
	if (_ship.travel.phase == 1)
		_ship.travel = travelPlan();
	_ship.orbit = orbitPlan();
	_ship.orbit.phase = orbitPhase::lift;
	_ship.flight.manual = false;
	_ship.flight.holdHere();
	return true;
}

void world::bringDown(vessel& _ship)
{
	if (!_ship.aloft())
		return;
	_ship.orbit = orbitPlan();
	_ship.height = dockTuning::overGround;
	_ship.flight.docked = false;
	_ship.flight.position = siteMiddle(_ship.region);
	_ship.flight.velocity = vec2(0.0, 0.0);
	_ship.flight.holdHere();
}

void world::tickOrbits(double _dt)
{
	for (const std::unique_ptr<vessel>& v : vessels)
	{
		orbitPlan& o = v->orbit;
		if (o.phase == orbitPhase::none || !v->ticking)
			continue;
		flightSystem& f = v->flight;
		if (o.phase == orbitPhase::lift)
		{
			//still flying: another order calls it off. up at its height, and as good as still, it goes
			if (v->onGrid || v->parking || f.manual || f.order != flightOrder::hold || linkOf(*v))
				o = orbitPlan();
			else if (v->height > dockTuning::overGround - 0.01 && std::sqrt(f.velocity.x * f.velocity.x + f.velocity.y * f.velocity.y) < 1.0)
			{
				holdInOrbit(*v);
				o.phase = orbitPhase::up;
				o.down = 1.0;
			}
			continue;
		}
		f.docked = true;
		f.velocity = vec2(0.0, 0.0);
		f.spin = 0.0;
		if (o.phase == orbitPhase::up)
		{
			o.down -= _dt / orbitTuning::seconds;
			if (o.down <= 0.0)
				holdInOrbit(*v);
		}
		else if (o.phase == orbitPhase::down)
		{
			o.down += _dt / orbitTuning::seconds;
			if (o.down < 1.0)
				continue;
			//over the site: it flies again, and lands. (nowhere to: it waits there, and says why)
			bringDown(*v);
			std::string why;
			if (!parkHere(*v, &why))
				o.note = why;
		}
	}
}

const vessel* world::surfaceOf(int _region) const
{
	for (const std::unique_ptr<vessel>& v : vessels)
		if (v->region == _region && v->kind == bodyKind::surface && v->ground && v->onGrid)
			return v.get();
	return nullptr;
}

//a slow noise over the game's time
float world::rainAt(const regionKindInfo& _kind, std::uint32_t _seed, double _seconds)
{
	if (_kind.rainHeavy <= 0.0 || _kind.rainShare <= 0.0)
		return 0.f;
	if (_kind.rainShare >= 1.0)
		return float(_kind.rainHeavy);
	const double at = _seconds / 150.0 + double(_seed % 1000u), k = std::floor(at), f = at - k;
	auto drawn = [](double _k) { const double v = std::sin(_k * 12.9898 + 4.1) * 43758.5453; return v - std::floor(v); };
	const double noise = drawn(k) + (drawn(k + 1.0) - drawn(k)) * f * f * (3.0 - 2.0 * f);
	return float(_kind.rainHeavy * std::clamp((noise - (1.0 - _kind.rainShare)) / 0.12 + 0.5, 0.0, 1.0));
}

lighting::haze world::airOf(int _region) const
{
	lighting::haze air;
	const vessel* site = _region >= 0 && _region < int(regions.size()) ? surfaceOf(_region) : nullptr;
	const regionKindInfo* kind = site ? findRegionKind(regions[size_t(_region)].kind) : nullptr;
	if (!kind)
		return air;
	air.all = float(kind->hazeAll);
	air.low = float(kind->hazeLow);
	air.colour = sf::Vector3f(kind->hazeColour.r / 255.f, kind->hazeColour.g / 255.f, kind->hazeColour.b / 255.f);
	air.rain = rainAt(*kind, regions[size_t(_region)].seed, gameSeconds());
	air.level = site->ground->waterLevel() > 0.0 ? float(site->ground->waterLevel()) : float(-site->deckOffset * terrainTuning::stepsPerDeck);
	return air;
}

bool world::landingPlace(const vessel& _ship, sf::Vector2i _near, sf::Vector2i& _offset, int& _deckOffset, int _reach, int _turn) const
{
	const vessel* site = surfaceOf(_ship.region);
	if (!site || const_cast<station&>(_ship.layout).getLayerListSize() == 0)
		return false;
	const terrain& g = *site->ground;
	//its footprint: the tiles of its lowest deck with something on them
	station& decks = const_cast<station&>(_ship.layout);
	const isometricLevel& low = *decks.getIsoLevel(0.f);
	//(turned, every tile of the grid any of those lies over: moving it by whole tiles moves them with it)
	const gridSpot spot = spotAt(_ship, sf::Vector2i(), 0, _turn);
	std::vector<sf::Vector2i> feet;
	for (int y = 1; y <= int(low.getSizeH()); y++)
		for (int x = 1; x <= int(low.getSizeW()); x++)
		{
			if (!low.levelTiles[size_t(low.coords2TileIndex(x, y))].hasAnything())
				continue;
			const vec2 at = spot.toGrid(vec2(x, y));
			const sf::Vector2i middle(int(std::lround(at.x)), int(std::lround(at.y)));
			for (int dy = -1; dy <= 1; dy++)
				for (int dx = -1; dx <= 1; dx++)
					if (spot.over({ x, y }, middle + sf::Vector2i(dx, dy)))
						feet.push_back(middle + sf::Vector2i(dx, dy));
		}
	auto rowByRow = [](sf::Vector2i _a, sf::Vector2i _b) { return _a.y != _b.y ? _a.y < _b.y : _a.x < _b.x; };
	std::sort(feet.begin(), feet.end(), rowByRow);
	feet.erase(std::unique(feet.begin(), feet.end()), feet.end());
	if (feet.empty())
		return false;
	//would it stand at this offset: every foot over the site's ground, flat at one whole deck. that deck, or -1
	auto flatAt = [&](sf::Vector2i _at) {
		int height = -1;
		for (const sf::Vector2i& f : feet)
		{
			const sf::Vector2i t = f + _at - site->gridOffset;
			if (!g.inside(t.x, t.y) || !g.standable(t.x, t.y))
				return -1;
			const std::array<int, 4> c = g.cornersOf(t.x, t.y);
			if (c[0] != c[1] || c[1] != c[2] || c[2] != c[3] || c[0] % terrainTuning::stepsPerDeck != 0 || (height >= 0 && c[0] != height))
				return -1;
			height = c[0];
		}
		return height;
	};
	for (int ring = 0; ring <= _reach; ring++)
		for (int dy = -ring; dy <= ring; dy++)
			for (int dx = -ring; dx <= ring; dx++)
			{
				if (std::max(std::abs(dx), std::abs(dy)) != ring)
					continue;
				const sf::Vector2i at = _near + sf::Vector2i(dx, dy);
				const int height = flatAt(at);
				if (height < 0)
					continue;
				const int deck = height / terrainTuning::stepsPerDeck + site->deckOffset;
				if (overlapping(_ship, at, deck, 0, false, _turn))
					continue;
				_offset = at;
				_deckOffset = deck;
				return true;
			}
	return false;
}

vessel& world::addSite(int _region, std::uint32_t _seed, const terrainMaker::siteShape& _shape)
{
	vessel& site = add(regions[size_t(_region)].name + " surface", false);
	site.kind = bodyKind::surface;
	site.owned = false;
	site.region = _region;
	site.onGrid = false;
	terrain& ground = *site.makeGround();
	const terrainMaker::siteMade made = terrainMaker::site(ground, _seed, _shape);
	const int size = ground.width();
	const int deckCount = (ground.height() + terrainTuning::stepsPerDeck - 1) / terrainTuning::stepsPerDeck;
	for (int k = 0; k < deckCount; k++)
	{
		site.layout.appendNewIsoLevel(float(size), float(size), 64.f, "");   //(bare tiles: decks over terrain draw only what is built)
		decks::addArea(*site.layout.getIsoLevel(float(k)), sf::Vector2i(1, 1), sf::Vector2i(size, size));
	}
	site.layout.setCurrentLevel(0);
	site.flight.update();
	//its middle on the region's middle, its flat ground at the grid's deck 0
	const vec2 corner = gridCorner(_region);
	const vec2 want = (regions[size_t(_region)].middle - corner) / shipTuning::tileMetres - vec2((size + 1) * 0.5, (size + 1) * 0.5);
	placeOnGrid(site, sf::Vector2i(int(std::lround(want.x)), int(std::lround(want.y))), -made.flatHeight / terrainTuning::stepsPerDeck);
	std::cout << "[INFO] made " << site.name << ": " << size << " x " << size << " tiles, flat ground at half step " << made.flatHeight << ", " << made.caves << " caves" << std::endl;
	updateActive();
	return site;
}

void world::leaveGrid(vessel& _ship)
{
	if (!_ship.ship || !_ship.onGrid)
		return;
	_ship.onGrid = false;
	_ship.flight.docked = false;
	_ship.flight.holdHere();
}

namespace
{
	//0..1 from a seed and two numbers
	double hashed(std::uint32_t _seed, int _a, int _b)
	{
		const double v = std::sin(_a * 127.1 + _b * 311.7 + double(_seed % 10007) * 74.7) * 43758.5453;
		return v - std::floor(v);
	}
	double size(vec2 _v) { return std::sqrt(_v.x * _v.x + _v.y * _v.y); }

	//generation: a well mixed whole number from a seed and two more
	std::uint32_t mixed(std::uint32_t _seed, int _a, int _b = 0)
	{
		std::uint32_t h = _seed * 0x9E3779B9u ^ (std::uint32_t(_a) + 0x7F4A7C15u) * 0x85EBCA6Bu ^ (std::uint32_t(_b) + 0x165667B1u) * 0xC2B2AE35u;
		h ^= h >> 16;
		h *= 0x7FEB352Du;
		h ^= h >> 15;
		h *= 0x846CA68Bu;
		h ^= h >> 16;
		return h;
	}
	//0..1 (below 1)
	double unit(std::uint32_t _seed, int _a, int _b = 0) { return (mixed(_seed, _a, _b) >> 8) * (1.0 / 16777216.0); }
	//a whole number _low.._high
	int between(std::uint32_t _seed, int _a, int _b, int _low, int _high)
	{
		return _high <= _low ? _low : _low + std::min(int(unit(_seed, _a, _b) * (_high - _low + 1)), _high - _low);
	}
	//smooth patches 0..1 over tiles, changing over about _scale of them
	double patches(std::uint32_t _seed, double _x, double _y, double _scale)
	{
		const double gx = _x / _scale, gy = _y / _scale;
		const int ix = int(std::floor(gx)), iy = int(std::floor(gy));
		double fx = gx - ix, fy = gy - iy;
		fx = fx * fx * (3.0 - 2.0 * fx);
		fy = fy * fy * (3.0 - 2.0 * fy);
		auto at = [&](int _i, int _j) { return unit(_seed, ix + _i, iy + _j); };
		return (at(0, 0) * (1.0 - fx) + at(1, 0) * fx) * (1.0 - fy) + (at(0, 1) * (1.0 - fx) + at(1, 1) * fx) * fy;
	}
	//a point within _reach of the origin, evenly over the disc
	vec2 scattered(std::uint32_t _seed, double _reach)
	{
		const double angle = 6.2831853 * unit(_seed, 1), distance = _reach * std::sqrt(unit(_seed, 2));
		return vec2(std::cos(angle), std::sin(angle)) * distance;
	}
	//a kind of region picked by weight (_withAsteroids: only kinds with asteroids, if there are any). nullptr if none
	const regionKindInfo* pickKind(std::uint32_t _seed, bool _withAsteroids = false)
	{
		const std::vector<regionKindInfo>& kinds = regionKindCatalogue();
		auto counts = [&](const regionKindInfo& _k) {
			return _k.weight > 0.0 && progression::knowsPlace(_k.key) && (!_withAsteroids || _k.asteroidsMax > 0);
		};
		double total = 0.0;
		for (const regionKindInfo& k : kinds)
			total += counts(k) ? k.weight : 0.0;
		if (total <= 0.0)
			return _withAsteroids ? pickKind(_seed, false) : nullptr;
		double left = unit(_seed, 97) * total;
		const regionKindInfo* last = nullptr;
		for (const regionKindInfo& k : kinds)
		{
			if (!counts(k))
				continue;
			last = &k;
			left -= k.weight;
			if (left < 0.0)
				return &k;
		}
		return last;
	}
}

void world::startingRegions(std::uint32_t _seed)
{
	if (!pickKind(_seed))
	{
		//no kinds of region in the content files: Rock field, a few test asteroids out of sight of home
		const int field = addRegion("Rock field", "test", 7);
		regions[size_t(field)].sector = vec2(42.0, -18.0);
		for (int i = 0; i < 4; i++)
			addAsteroid(field, std::uint32_t(101 + i * 37));
		return;
	}
	std::vector<vec2> placed;
	for (int i = 0; i < regionTuning::startingCount; i++)
	{
		const std::uint32_t seed = mixed(_seed, 11, i);
		//the first is the nearest, and has asteroids: the first trip out is a short one, to something to mine
		const regionKindInfo* kind = pickKind(seed, i == 0);
		vec2 at;
		for (int tries = 0; tries < 60; tries++)
		{
			const double low = regionTuning::nearestMm, high = i == 0 ? low + 12.0 : regionTuning::farthestMm;
			const double angle = 6.2831853 * unit(seed, 13, tries), distance = low + (high - low) * unit(seed, 17, tries);
			at = vec2(std::cos(angle), std::sin(angle)) * distance;
			if (std::none_of(placed.begin(), placed.end(), [&](vec2 _p) { return size(_p - at) < regionTuning::apartMm; }))
				break;
		}
		placed.push_back(at);
		addRegionOfKind(*kind, mixed(seed, 19), at);
	}
}

int world::chart(const std::string& _kind, std::uint32_t _seed)
{
	const regionKindInfo* kind = findRegionKind(_kind);
	if (!kind || std::any_of(regions.begin(), regions.end(), [&](const region& _r) { return _r.kind == _kind; }))
		return -1;
	const double angle = 6.2831853 * unit(_seed, 7), distance = regionTuning::nearestMm + (regionTuning::farthestMm - regionTuning::nearestMm) * unit(_seed, 11);
	return addRegionOfKind(*kind, mixed(_seed, 23), vec2(std::cos(angle), std::sin(angle)) * distance);
}

int world::addTestRegion(std::uint32_t _seed)
{
	const double angle = 6.2831853 * hashed(_seed, 7, 9), distance = 20.0 + 40.0 * hashed(_seed, 11, 13);
	const vec2 at = vec2(std::cos(angle), std::sin(angle)) * distance;
	if (const regionKindInfo* kind = pickKind(_seed))
		return addRegionOfKind(*kind, mixed(_seed, 23), at);
	int n = 1;
	while (regionNamed("Test region " + std::to_string(n)) >= 0)
		n++;
	const int index = addRegion("Test region " + std::to_string(n), "test", _seed);
	regions[size_t(index)].sector = at;
	return index;
}

int world::addRegionOfKind(const regionKindInfo& _kind, std::uint32_t _seed, vec2 _sector)
{
	//a name from its kind's list that isn't taken, starting from one the seed picks; or "<kind name> N"
	std::string name;
	const size_t names = _kind.names.size();
	for (size_t k = 0; k < names && name.empty(); k++)
	{
		const std::string& candidate = _kind.names[(size_t(unit(_seed, 29) * names) + k) % names];
		if (!candidate.empty() && regionNamed(candidate) < 0)
			name = candidate;
	}
	for (int n = 1; name.empty(); n++)
		if (regionNamed(_kind.name + " " + std::to_string(n)) < 0)
			name = _kind.name + " " + std::to_string(n);
	const int index = addRegion(name, _kind.key, _seed);
	region& r = regions[size_t(index)];
	r.radius = _kind.radius;
	r.sector = _sector;
	r.generated = false;
	r.sun.strength = float(_kind.sunStrength);
	r.sun.azimuth = float(_kind.sunAzimuth);
	r.sun.elevation = float(_kind.sunElevation);
	r.sun.dayMinutes = float(_kind.dayMinutes);
	r.sun.setTimeOfDay(0.3 + 0.4 * unit(_seed, 61), gameSeconds());   //(morning to afternoon when first seen, each region its own)
	return index;
}

void world::generateRegion(int _region)
{
	if (_region < 0 || _region >= regionCount() || regions[size_t(_region)].generated)
		return;
	regions[size_t(_region)].generated = true;
	const region r = regions[size_t(_region)];   //(a copy: adding bodies doesn't add regions, but keep it simple)
	const regionKindInfo* kind = findRegionKind(r.kind);
	if (!kind)
	{
		std::cout << "[INFO] " << r.name << ": its kind of region, \"" << r.kind << "\", isn't in the content files (left empty)" << std::endl;
		return;
	}
	//derelicts first, near the middle (the asteroids keep clear of them), each rule with its chance
	int derelicts = 0;
	for (size_t i = 0; i < kind->derelicts.size(); i++)
	{
		const derelictRule& rule = kind->derelicts[i];
		if (unit(r.seed, 31, int(i)) >= rule.chance)
			continue;
		const int count = between(r.seed, 37, int(i), rule.countMin, rule.countMax);
		for (int n = 0; n < count; n++)
		{
			const std::uint32_t seed = mixed(r.seed, 41 + int(i), n);
			const vec2 aim = r.middle + scattered(seed, r.radius * regionTuning::derelictSpread);
			derelicts += addDerelict(_region, rule, seed, &aim) != nullptr;
		}
	}
	//a planet's surface: its landing site, first (the rest keeps clear of it)
	if (kind->hasSurface)
		addSite(_region, mixed(r.seed, 51), kind->surface);
	//asteroids scattered round it
	const int asteroids = between(r.seed, 43, 0, kind->asteroidsMin, kind->asteroidsMax);
	for (int n = 0; n < asteroids; n++)
	{
		const std::uint32_t seed = mixed(r.seed, 47, n);
		const vec2 aim = r.middle + scattered(seed, r.radius * regionTuning::asteroidSpread);
		addAsteroid(_region, seed, between(seed, 53, 0, kind->acrossMin, kind->acrossMax), kind->rocks, &aim);
	}
	std::cout << "[INFO] made " << r.name << " (" << kind->name << "): " << asteroids << " asteroids, " << derelicts << " derelicts" << std::endl;
	updateActive();
}

//---- travel between regions ----

double world::distanceBetween(int _from, int _to) const
{
	return size(regions[size_t(_to)].sector - regions[size_t(_from)].sector);
}

vec2 world::edgeTowards(int _region, int _other) const
{
	const region& here = regions[size_t(_region)];
	vec2 way = _other >= 0 && _other < regionCount() ? regions[size_t(_other)].sector - here.sector : vec2(1.0, 0.0);
	const double length = size(way);
	way = length > 1e-9 ? way / length : vec2(1.0, 0.0);
	return here.middle + way * (here.radius - travelTuning::edgeMargin);
}

world::travelQuote world::quoteTravel(vessel& _ship, int _to)
{
	travelQuote q;
	auto no = [&](const std::string& _why) {
		q.possible = false;
		q.whyNot = _why;
		return q;
	};
	if (!_ship.ship)
		return no("only ships travel");
	if (_to < 0 || _to >= regionCount())
		return no("there is no such region");
	if (_ship.region < 0)
		return no("it is in transit");
	if (_to == _ship.region)
		return no("it is there already");
	q.distance = distanceBetween(_ship.region, _to);
	q.seconds = q.distance * travelTuning::secondsPerMm;
	_ship.flight.update();
	const flightStatus& st = _ship.flight.status();
	//(electric main engines: no fuel; a placeholder until the ships' own drives are designed)
	const bool electric = st.mainThrust > 0.0 && st.electricThrust >= st.mainThrust;
	q.fuelKg = electric ? 0.0 : st.mass / 1000.0 * q.distance * travelTuning::fuelPerTonneMm;
	if (const dockLink* link = linkOf(_ship); link && link->docked)
		return no("it is docked: undock first");
	if (st.helms == 0)
		return no("it has no flight console");
	if (!st.helmPowered)
		return no("its flight console has no power");
	if (st.engines == 0)
		return no("it has no main engine");
	if (q.fuelKg > st.fuelKg + 1e-6)
	{
		char text[128];
		std::snprintf(text, sizeof(text), "not enough fuel: it needs %.0f kg, it has %.0f kg", q.fuelKg, st.fuelKg);
		return no(text);
	}
	q.possible = true;
	return q;
}

bool world::travelTo(vessel& _ship, int _to, std::string* _whyNot)
{
	const travelQuote q = quoteTravel(_ship, _to);
	if (!q.possible)
	{
		if (_whyNot)
			*_whyNot = q.whyNot;
		return false;
	}
	if (_ship.onGrid)
		leaveGrid(_ship);
	_ship.parking = false;
	if (const dockLink* link = linkOf(_ship); link && !link->docked)
		dropLinks(_ship);   //(on its way to a dock: that is off)
	travelPlan& t = _ship.travel;
	t = travelPlan();
	t.from = _ship.region;
	t.to = _to;
	t.phase = 1;
	t.seconds = t.secondsLeft = q.seconds;
	t.fuelKg = q.fuelKg;
	//(from a planet it leaves from orbit: up there first)
	if (planetIn(t.from))
	{
		if (_ship.orbit.phase == orbitPhase::none)
		{
			_ship.orbit.phase = orbitPhase::lift;
			_ship.flight.manual = false;
			_ship.flight.holdHere();
		}
		return true;
	}
	_ship.flight.goTo(edgeTowards(t.from, _to));
	return true;
}

void world::cancelTravel(vessel& _ship)
{
	if (_ship.travel.phase != 1)
		return;
	_ship.travel.phase = 0;
	_ship.travel.note = "called off";
	if (_ship.aloft())
		return;   //(it goes on up, and stays in orbit)
	_ship.orbit = orbitPlan();
	_ship.flight.holdHere();
}

void world::jumpTo(vessel& _ship, int _to)
{
	if (!_ship.ship || _to < 0 || _to >= regionCount())
		return;
	const int from = _ship.region >= 0 ? _ship.region : _ship.travel.from;
	if (from == _to && _ship.region >= 0)
		return;
	if (linkOf(_ship))
	{
		_ship.flight.docked = false;
		dropLinks(_ship);
	}
	if (_ship.onGrid)
		leaveGrid(_ship);
	_ship.parking = false;
	_ship.orbit = orbitPlan();
	_ship.travel = travelPlan();
	arrive(_ship, _to, from);
}

void world::arrive(vessel& _ship, int _to, int _from)
{
	generateRegion(_to);
	flightSystem& f = _ship.flight;
	const bool flown = _ship.travel.phase == 2;   //(it faces the way it came already)
	_ship.region = _to;
	_ship.travel.phase = 0;
	f.docked = false;
	f.update();
	_ship.height = 0.0;
	//on the edge facing the way it came, pointing in
	f.position = edgeTowards(_to, _from >= 0 && _from != _to ? _from : -1);
	f.velocity = vec2(0.0, 0.0);
	f.spin = 0.0;
	const vec2 in = regions[size_t(_to)].middle - f.position;
	const vec2 forwards = f.forwards();
	if (!flown && (forwards.x != 0.0 || forwards.y != 0.0) && size(in) > 1e-9)
		f.heading = std::atan2(in.y, in.x) - std::atan2(forwards.y, forwards.x);
	f.clearTrail();
	f.holdHere();
	if (planetIn(_to) && surfaceOf(_to))
	{
		f.position = siteMiddle(_to);
		holdInOrbit(_ship);
	}
	updateActive();
}

void world::flyTransit(vessel& _ship, double _dt)
{
	flightSystem& f = _ship.flight;
	travelPlan& t = _ship.travel;
	if (t.from < 0 || t.to < 0 || t.from >= regionCount() || t.to >= regionCount() || _dt <= 0.0)
		return;
	const vec2 way = regions[size_t(t.to)].sector - regions[size_t(t.from)].sector, forwards = f.forwards();
	if (size(way) < 1e-9)
		return;
	const vec2 course = way / size(way);
	double off = 0.0;
	if (size(forwards) > 1e-9)
	{
		const double wanted = std::atan2(course.y, course.x) - std::atan2(forwards.y, forwards.x);
		off = std::remainder(wanted - f.heading, 2.0 * 3.14159265358979);
		if (std::abs(off) < 0.002 && std::abs(f.spin) < 0.01)
		{
			f.heading += off;
			f.spin = 0.0;
		}
		else
		{
			const double spin = std::clamp(off * 0.7, -travelTuning::turnSpin, travelTuning::turnSpin);
			const double most = travelTuning::turnAcceleration * _dt;
			f.spin += std::clamp(spin - f.spin, -most, most);
			f.heading += f.spin * _dt;
		}
	}
	//it coasts until it points the right way
	if (std::abs(off) < travelTuning::onCourse)
	{
		t.push = std::min(t.push + _dt / travelTuning::easeIn, 1.0);
		vec2 by = (course * travelTuning::cruise - f.velocity) * 0.5;
		const double most = travelTuning::acceleration * t.push;
		if (size(by) > most)
			by *= most / size(by);
		f.velocity += by * _dt;
	}
	//no faster than leaves it at rest as it arrives
	const double left = std::clamp((t.secondsLeft - _dt) / travelTuning::slowDown, 0.0, 1.0);
	const double limit = travelTuning::cruise * left * left * (3.0 - 2.0 * left);
	if (const double speed = size(f.velocity); left < 1.0 && speed > limit)
		f.velocity *= limit / speed;
}

void world::tickTravel(double _dt)
{
	//(by number: a ship arriving can make its region, adding bodies)
	for (size_t i = 0; i < vessels.size(); i++)
	{
		vessel& v = *vessels[i];
		travelPlan& t = v.travel;
		if (t.phase == 0 || !v.ticking)
			continue;
		flightSystem& f = v.flight;
		if (t.phase == 1)
		{
			const bool planet = planetIn(t.from);
			//from a planet: once it is in orbit
			if (planet && v.region == t.from && v.orbit.phase != orbitPhase::none && v.orbit.phase != orbitPhase::orbit)
				continue;
			//on its way to the edge: another order calls it off
			const vec2 departure = edgeTowards(t.from, t.to);
			if (v.region != t.from || (planet ? !v.orbiting() : f.manual || f.order != flightOrder::goTo || size(f.target - departure) > 1.0))
			{
				t.phase = 0;
				t.note = "called off";
				continue;
			}
			//(straight out through it: it doesn't stop there, so it needn't turn round to brake)
			f.passing = !planet;
			const vec2 out = departure - regions[size_t(t.from)].middle, past = f.position - departure;
			if (!planet && size(past) > travelTuning::atEdge && past.x * out.x + past.y * out.y < 0.0)
				continue;
			//at the edge: it pays its fuel, and goes
			if (t.fuelKg > 0.0)
			{
				f.update();
				if (f.status().fuelKg + 1e-6 < t.fuelKg)
				{
					t.phase = 0;
					t.note = planet ? "not enough fuel left in orbit" : "not enough fuel left at the edge";
					if (!planet)
						f.holdHere();
					continue;
				}
				f.burnFuel(t.fuelKg);
			}
			t.phase = 2;
			t.push = 0.0;
			t.secondsLeft = t.seconds;
			t.note.clear();
			v.region = -1;
			v.orbit = orbitPlan();
			f.docked = true;   //(held: nothing fires in transit)
			f.order = flightOrder::none;
			f.clearTrail();   //(it keeps its speed and its spin)
			updateActive();
			continue;
		}
		//in transit
		flyTransit(v, _dt);
		t.secondsLeft -= _dt;
		if (t.secondsLeft <= 0.0)
			arrive(v, t.to, t.from);
	}
}

vessel& world::addAsteroid(int _region, std::uint32_t _seed, int _across, const std::vector<std::pair<std::string, double>>& _rocks,
	const vec2* _aim)
{
	vessel& rock = add(nextName("Asteroid "), false);
	rock.kind = bodyKind::asteroid;
	rock.owned = false;
	rock.region = _region;
	rock.onGrid = false;
	makeAsteroid(rock, _seed, _across > 0 ? _across : 8 + int(7.0 * hashed(_seed, 1, 2)), _rocks);
	settle(rock, _region, _aim ? *_aim : regions[size_t(_region)].middle, 2, asteroidDeckOffset(rock));
	updateActive();
	return rock;
}

void world::makeAsteroid(vessel& _rock, std::uint32_t _seed, int _across, const std::vector<std::pair<std::string, double>>& _rocks)
{
	//its rocks: the ones that are grounds (none: plain rock)
	std::vector<std::pair<std::string, double>> rocks;
	for (const auto& [key, share] : _rocks)
		if (findGround(key) && share > 0.0)
			rocks.push_back({ key, share });
	if (rocks.empty())
		rocks.push_back({ "rock", 1.0 });
	terrain& ground = *_rock.makeGround();
	const terrainMaker::asteroidShape shape = terrainMaker::asteroid(ground, _seed, _across, rocks);
	//its decks: up through its height, their area the tiles its lump is on
	_rock.layout.deleteAllLevels();
	const int size = ground.width();
	std::vector<sf::Vector2i> lump;
	for (int y = 1; y <= ground.depth(); y++)
		for (int x = 1; x <= size; x++)
			if (ground.hasGround(x, y))
				lump.push_back({ x, y });
	const int deckCount = (ground.height() + terrainTuning::stepsPerDeck - 1) / terrainTuning::stepsPerDeck;
	for (int k = 0; k < deckCount; k++)
	{
		_rock.layout.appendNewIsoLevel(float(size), float(size), 64.f, "");   //(bare tiles: decks over terrain draw only what is built)
		decks::setArea(*_rock.layout.getIsoLevel(float(k)), lump);
	}
	_rock.layout.setCurrentLevel(0);
	_rock.flight.update();
	std::cout << "[INFO] " << _rock.name << ": an asteroid " << _across << " tiles across, " << (shape.roughness < 0.35 ? "rounded" : shape.roughness < 0.7 ? "rough" : "very rough")
		<< (shape.knobs > 0 ? ", " + std::to_string(shape.knobs) + " knobs" : std::string()) << (shape.cave ? ", a cave in it" : "") << std::endl;
}

bool world::convertOldAsteroid(vessel& _rock)
{
	if (_rock.kind != bodyKind::asteroid || _rock.ground || _rock.layout.getLayerListSize() == 0)
		return false;
	//what it was: its rock tiles, and how many of each
	const isometricLevel& old = *_rock.layout.getIsoLevel(0.f);
	std::vector<std::pair<std::string, double>> rocks;
	int tiles = 0;
	for (const tile& t : old.levelTiles)
	{
		bool counted = false;
		t.forEachObject([&](tileObject* _o) {
			if (counted || !_o->type || !_o->type->solid)
				return;
			counted = true;
			tiles++;
			auto it = std::find_if(rocks.begin(), rocks.end(), [&](const auto& _r) { return _r.first == _o->type->key; });
			if (it == rocks.end())
				rocks.push_back({ _o->type->key, 1.0 });
			else
				it->second += 1.0;
		});
	}
	if (tiles == 0)
		return false;
	const int oldSize = int(old.getSizeW());
	const int across = std::max(3, int(std::lround(2.0 * std::sqrt(tiles / 3.14159265))));
	std::uint32_t seed = 2166136261u;
	for (char c : _rock.name)
		seed = (seed ^ std::uint32_t(std::uint8_t(c))) * 16777619u;
	const bool wasOnGrid = _rock.onGrid;
	const sf::Vector2i wasAt = _rock.gridOffset;
	makeAsteroid(_rock, seed, across, rocks);
	const int wasDeck = asteroidDeckOffset(_rock);   //(its rim where its one deck was)
	//where it was: its middle where the old one's was
	if (wasOnGrid && _rock.region >= 0)
	{
		const int shift = (oldSize - _rock.ground->width()) / 2;
		const sf::Vector2i at = wasAt + sf::Vector2i(shift, shift);
		if (!overlapping(_rock, at, wasDeck, 2, true))
			placeOnGrid(_rock, at, wasDeck);
		else
		{
			const vec2 middle = gridCorner(_rock.region) + vec2(at.x + (_rock.ground->width() + 1) * 0.5, at.y + (_rock.ground->depth() + 1) * 0.5) * shipTuning::tileMetres;
			settle(_rock, _rock.region, middle, 2, wasDeck);
		}
	}
	std::cout << "[INFO] " << _rock.name << ": an asteroid from before, made again as a lump of terrain (" << tiles << " rock tiles)" << std::endl;
	return true;
}

vessel& world::addTerrainPatch(int _region, std::uint32_t _seed, int _size)
{
	vessel& patch = add(nextName("Terrain patch "), false);
	patch.kind = bodyKind::surface;
	patch.owned = false;
	patch.region = _region;
	patch.onGrid = false;
	terrain& ground = *patch.makeGround();
	terrainMaker::testPatch(ground, _size, _seed);
	//its decks: one for each deck its ground reaches up through, all open (to build on, later)
	const int size = ground.width();
	const int deckCount = (ground.height() + terrainTuning::stepsPerDeck - 1) / terrainTuning::stepsPerDeck;
	for (int k = 0; k < deckCount; k++)
	{
		patch.layout.appendNewIsoLevel(float(size), float(size), 64.f, "");   //(bare tiles: decks over terrain draw only what is built)
		decks::addArea(*patch.layout.getIsoLevel(float(k)), sf::Vector2i(1, 1), sf::Vector2i(size, size));
	}
	settle(patch, _region, regions[size_t(_region)].middle, 2);
	//(a test: the region's sun on, if it has none, so the ground can be seen lit)
	if (!regions[size_t(_region)].sun.on())
		regions[size_t(_region)].sun.strength = 1.f;
	updateActive();
	return patch;
}

vessel* world::addDerelict(int _region, const derelictRule& _rule, std::uint32_t _seed, const vec2* _aim)
{
	blueprint layout;
	std::string error;
	const std::string file = std::string(regionTuning::derelictFolder) + "/" + _rule.layout + ".toml";
	if (!blueprints::load(file, layout, error))
	{
		std::cout << "[ERROR] the derelict " << file << " can't be read: " << error << " (left out)" << std::endl;
		return nullptr;
	}
	vessel& wreck = add(nextName((layout.name.empty() ? _rule.layout : layout.name) + " "), false);
	wreck.kind = bodyKind::derelict;
	wreck.owned = false;
	wreck.region = _region;
	wreck.onGrid = false;
	//one deck, the layout with two tiles round it; all of it area (its jetty, out in the open, is walked on)
	const sf::Vector2i grid = layout.size + sf::Vector2i(4, 4);
	wreck.layout.appendNewIsoLevel(float(grid.x), float(grid.y), 64.f);
	isometricLevel& deck = *wreck.layout.getIsoLevel(0.f);
	decks::addArea(deck, sf::Vector2i(1, 1), grid);
	const blueprints::pasteResult pasted = blueprints::paste(deck, layout, sf::Vector2i(3, 3));
	if (pasted.refused > 0)
		std::cout << "[ERROR] the derelict " << file << ": " << pasted.refused << " things wouldn't go (the first: " << pasted.firstRefused << ")" << std::endl;
	//years adrift: worn, with holes
	decks::weather(deck, _rule.damageMin, _rule.damageMax, int(_seed % 100000u));
	//what it held: its tanks mostly gone (up to a quarter left), its containers emptied and given the salvage, spread
	//over them (inside ones: not its docks, nothing mounted outside)
	std::vector<tileObject*> stores;
	std::set<const tileObject*> seen;
	for (tile& t : deck.levelTiles)
		t.forEachObject([&](tileObject* _o) {
			tileObject& thing = _o->machine();
			if (!thing.type || !thing.holdsContents() || !seen.insert(&thing).second)
				return;
			if (storage::isStore(thing))
			{
				storage::empty(thing);
				if (!thing.type->dock.isDock && !thing.type->outside)
					stores.push_back(&thing);
			}
			else
			{
				const double keep = 0.25 * unit(_seed, 67, int(seen.size()));
				for (tileObject::heldMaterial& held : thing.contentsToChange())
					held.amount *= keep;
			}
		});
	for (size_t i = 0; i < _rule.loot.size() && !stores.empty(); i++)
	{
		const materialInfo* material = findMaterial(_rule.loot[i].first);
		if (!material)
			continue;
		const auto [low, high] = _rule.loot[i].second;
		double kg = low + (high - low) * unit(_seed, 71, int(i));
		const size_t start = size_t(unit(_seed, 73, int(i)) * double(stores.size())) % stores.size();
		const double each = kg / double(stores.size());
		for (size_t k = 0; k < stores.size() && kg > 1e-6; k++)
			kg -= storage::put(*stores[(start + k) % stores.size()], *material, std::min(kg, each));
		for (size_t k = 0; k < stores.size() && kg > 1e-6; k++)
			kg -= storage::put(*stores[(start + k) % stores.size()], *material, kg);
	}
	settle(wreck, _region, _aim ? *_aim : regions[size_t(_region)].middle, 3);
	updateActive();
	return &wreck;
}

void world::settle(vessel& _body, int _region, vec2 _aim, int _gap, int _deckOffset)
{
	_body.layout.setCurrentLevel(0);
	_body.flight.update();
	const isometricLevel& deck = *_body.layout.getIsoLevel(0.f);
	const vec2 middle((deck.getSizeW() + 1.0) * 0.5, (deck.getSizeH() + 1.0) * 0.5);
	//the nearest place on the grid to _aim clear of everything, searching outwards
	const vec2 corner = gridCorner(_region);
	const vec2 want = (_aim - corner) / shipTuning::tileMetres - middle;
	const sf::Vector2i from(int(std::lround(want.x)), int(std::lround(want.y)));
	sf::Vector2i place = from;
	bool found = false;
	for (int ring = 0; ring < 200 && !found; ring++)
		for (int dy = -ring; dy <= ring && !found; dy++)
			for (int dx = -ring; dx <= ring && !found; dx++)
			{
				if (std::max(std::abs(dx), std::abs(dy)) != ring)
					continue;
				const sf::Vector2i at = from + sf::Vector2i(dx, dy);
				if (!overlapping(_body, at, _deckOffset, _gap, true))
				{
					place = at;
					found = true;
				}
			}
	placeOnGrid(_body, place, _deckOffset);
}

int world::asteroidDeckOffset(const vessel& _rock)
{
	if (!_rock.ground)
		return 0;
	//its rim: the corners round its grid's edge are all at it
	return -(_rock.ground->corner(0, 0) / terrainTuning::stepsPerDeck);
}

std::string world::nextName(const std::string& _start) const
{
	for (int n = 1;; n++)
	{
		const std::string name = _start + std::to_string(n);
		if (std::none_of(vessels.begin(), vessels.end(), [&](const std::unique_ptr<vessel>& _v) { return _v->name == name; }))
			return name;
	}
}

std::string world::nextShipName() const
{
	for (int n = 1;; n++)
	{
		const std::string name = "Ship " + std::to_string(n);
		const bool taken = std::any_of(vessels.begin(), vessels.end(), [&](const std::unique_ptr<vessel>& _v) { return _v->name == name; });
		if (!taken)
			return name;
	}
}

vessel& world::newShip(void (*_layout)(station&))
{
	home().flight.update();
	const double homeRadius = home().flight.radius();
	int ships = 0;
	for (const std::unique_ptr<vessel>& v : vessels)
		ships += v->ship;
	vessel& ship = add(nextShipName(), true);
	(_layout ? _layout : shipLayout::starter)(ship.layout);
	ship.flight.update();
	//below the station on the map, each new one further along, facing up the map
	const double r = ship.flight.radius();
	ship.flight.position = vec2(-60.0 + 70.0 * (ships % 3), homeRadius + 30.0 + r + (ships / 3) * (2.0 * r + 30.0));
	const vec2 forwards = ship.flight.forwards();
	ship.flight.heading = (forwards.x != 0.0 || forwards.y != 0.0) ? std::atan2(-1.0, 0.0) - std::atan2(forwards.y, forwards.x) : 0.0;
	ship.flight.holdHere();
	return ship;
}

int world::numberOf(const vessel& _vessel) const
{
	for (int i = 0; i < count(); i++)
		if (vessels[size_t(i)].get() == &_vessel)
			return i;
	return -1;
}

void world::clearShips()
{
	dockLinks.clear();
	for (size_t i = 1; i < vessels.size(); i++)
		setTicking(*vessels[i], false);
	vessels.resize(1);
	vessels[0]->limpets.forget();
	pieces.clear();
	regions.resize(1);
	regions[0].gridSet = false;   //found again from the station as loaded (or as saved)
	viewedIndex = 0;
	wantedView = -1;
}

std::vector<station*> world::stations()
{
	std::vector<station*> list;
	for (const std::unique_ptr<vessel>& v : vessels)
		list.push_back(&v->layout);
	return list;
}

void world::setViewed(int _index)
{
	viewedIndex = std::clamp(_index, 0, count() - 1);
}

namespace shipLayout
{
	//a bulk hauler, nose to the upper left (low x): a bridge, a hold and an engine room joined by two necks, with a big tank
	//either side of each neck: ore at the first, propellant at the second. slopes go round the hull, and two humps on its roof
	void starter(station& _ship)
	{
		//its floors, from x 4, y 8 down
		static const char* const plan[8] = {
			"..........######........######",
			"..##.....########......#######",
			"####....##########....########",
			"##############################",
			"##############################",
			"####....##########....########",
			"..##.....########......#######",
			"..........######........######",
		};
		const int left = 4, top = 8;
		for (int k = 0; k < 2; k++)
			_ship.appendNewIsoLevel(float(gridWidth), float(gridDepth), 64.f);
		isometricLevel& deck = *_ship.getIsoLevel(0.f);
		isometricLevel& roof = *_ship.getIsoLevel(1.f);
		const std::string under = std::string(subfloor::settingKey) + "=1";
		auto putOn = [&](isometricLevel& _on, int _x, int _y, const std::string& _key, const std::string& _settings = "") {
			if (!_on.addObjectToTile(sf::Vector2f(float(_x), float(_y)), _key, _settings))
				std::cout << "[SHIP] the starter ship couldn't place " << _key << " at " << _x << "," << _y << std::endl;
		};
		auto put = [&](int _x, int _y, const std::string& _key, const std::string& _settings = "") { putOn(deck, _x, _y, _key, _settings); };
		auto inside = [&](int _x, int _y) {
			return _y >= top && _y < top + 8 && _x >= left && _x < left + 30 && plan[_y - top][_x - left] == '#';
		};
		for (int y = 1; y <= gridDepth; y++)
			for (int x = 1; x <= gridWidth; x++)
				if (inside(x, y))
					put(x, y, (y == 11 || y == 12) && ((x >= 8 && x <= 11) || (x >= 22 && x <= 25) || (x >= 14 && x <= 19)) ? "bwGrate" : "bwFloor");
		//its walls, a door at the nose, and one each end of both necks
		static const char* const sides[4] = { "UL", "UR", "LL", "LR" };
		for (int y = 1; y <= gridDepth; y++)
			for (int x = 1; x <= gridWidth; x++)
				for (int side = 0; inside(x, y) && side < 4; side++)
				{
					const sf::Vector2i next = sf::Vector2i(x, y) + footprint::step(side);
					if (!inside(next.x, next.y))
						put(x, y, std::string(x == left && y == 11 && side == 0 ? "bwDoor" : (x + 2 * y) % 5 == 0 ? "bwPipes" : "bwWall") + sides[side]);
				}
		for (const int x : { 8, 12, 22, 26 })
		{
			put(x, 11, "bwDoorUL");
			put(x, 12, "bwWallUL");
		}

		//under the floor from nose to stern: pipes along y 11, cables and item tubes along y 12
		for (int x = left; x <= 33; x++)
		{
			put(x, 11, "pipe", under);
			put(x, 12, "cable", under);
			if (x <= 17)
				put(x, 12, "tube", under);
		}
		auto cableTo = [&](int _x, int _y) {
			for (int y = 12; y != _y;)
				put(_x, y += _y > y ? 1 : -1, "cable", under);
		};
		put(4, 11, "tube", under);    //to the collar
		put(9, 11, "tube", under);    //to the ore tank on the upper right
		put(24, 12, "pipe", under);   //to the propellant tank on the lower left
		//the engine room's own: to the engines and thrusters behind it, and from the generators
		for (const int y : { 9, 10, 12, 13 })
			put(33, y, "pipe", under);
		for (const int y : { 11, 10, 9, 13, 14 })
			put(33, y, "cable", under);
		put(32, 9, "cable", under);
		put(32, 14, "cable", under);

		//the bridge
		for (const int y : { 10, 13 })
		{
			cableTo(5, y);
			put(5, y, "flightConsole");
		}
		put(7, 9, "crate");
		//the hold: containers down its sides, two crates on the tubes
		put(15, 8, "cargoContainer");
		put(18, 8, "cargoContainer");
		put(15, 15, "cargoContainer");
		put(18, 15, "cargoContainer");
		for (const int x : { 15, 17 })
		{
			put(x, 13, "tube", under);
			put(x, 13, "crate");
		}
		//the engine room: two generators and four gyroscopes
		put(31, 9, "largeGenerator");
		put(31, 14, "largeGenerator");
		for (const int x : { 28, 30 })
			for (const int y : { 10, 13 })
			{
				cableTo(x, y);
				put(x, y, "gyroscope");
			}
		for (const sf::Vector2i at : { sf::Vector2i(7, 13), sf::Vector2i(10, 12), sf::Vector2i(13, 10), sf::Vector2i(20, 13), sf::Vector2i(17, 10), sf::Vector2i(24, 12), sf::Vector2i(27, 10), sf::Vector2i(7, 10), sf::Vector2i(13, 13), sf::Vector2i(20, 10), sf::Vector2i(27, 13),
			sf::Vector2i(29, 8), sf::Vector2i(29, 15),
			sf::Vector2i(32, 12) })
		{
			cableTo(at.x, at.y);
			put(at.x, at.y, "light");
		}

		//outside: the collar on its nose (turned twice: its ring to the upper left), the engines and thrusters behind, and the
		//tanks beside the necks (a machine is placed by its middle). the propellant tanks are far from full: full ones would weigh more than the rest of the ship
		put(3, 11, "dockingCollar", "r=2");
		const int tankFuel = 20000;   //L in each
		const std::string fuel = "@propellant=" + std::to_string(tankFuel);
		auto big = [&](int _x, int _y, const char* _key, int _turns, const std::string& _more = "") {
			const sf::Vector2i size = footprint::turnedSize(*findTileType(_key), _turns);
			for (int k = 0; k < size.x * size.y; k++)
			{
				const sf::Vector2i at(_x + k % size.x, _y + k / size.x);
				if (footprint::originFor(at, size) == sf::Vector2i(_x, _y))
					return put(at.x, at.y, _key, "r=" + std::to_string(_turns) + (_more.empty() ? "" : ";" + _more));
			}
		};
		big(34, 9, "mainEngine", 0);
		big(34, 13, "mainEngine", 0);
		put(34, 11, "thrusters");
		put(34, 12, "thrusters");
		big(8, 8, "oreTank", 0);
		big(8, 13, "oreTank", 2);
		big(22, 8, "fuelTank", 0, fuel);
		big(22, 13, "fuelTank", 2, fuel);

		//slopes round a shape, on every tile beside it (or at a corner) with nothing on it. a tile's corners (upper, right,
		//lower, left on the screen) that touch the shape are high, the others low
		auto plate = [&](isometricLevel& _on, auto&& _in, auto&& _slope) {
			auto high = [&](int _x, int _y, int _corner) {
				const int cx = _x + (_corner == 1 || _corner == 2 ? 1 : 0), cy = _y + (_corner >= 2 ? 1 : 0);
				return _in(cx - 1, cy - 1) || _in(cx, cy - 1) || _in(cx - 1, cy) || _in(cx, cy);
			};
			auto highs = [&](int _x, int _y) {
				int n = 0;
				for (int c = 0; c < 4; c++)
					n += high(_x, _y, c);
				return _in(_x, _y) ? 4 : n;
			};
			for (int y = 1; y <= gridDepth; y++)
				for (int x = 1; x <= gridWidth; x++)
				{
					const int n = highs(x, y);
					if (n == 0 || _in(x, y) || _on.levelTiles[size_t(_on.coords2TileIndex(x, y))].hasAnything())
						continue;
					//where the edge goes a tile in and a tile along, it is cut straight across
					bool bevel = false;
					for (int side = 0; side < 4; side++)
					{
						const sf::Vector2i next = sf::Vector2i(x, y) + footprint::step(side);
						bevel = bevel || (n != 2 && !_in(next.x, next.y) && highs(next.x, next.y) == 4 - n);
					}
					int turns = 0;
					std::string key = n == 1 ? (bevel ? "hullBevel" : "hullCorner") : n == 3 ? (bevel ? "hullBevelInner" : "hullInner") : "hullTop";
					for (int c = 0; c < 4; c++)
					{
						if (n == 1 && high(x, y, c))
							turns = (c + 2) % 4;
						else if (n == 3 && !high(x, y, c))
							turns = c;
						else if (n == 2 && high(x, y, c) && high(x, y, (c + 1) % 4))
						{
							turns = (c + 3) % 4;
							key = _slope(x, y, turns);
						}
					}
					putOn(_on, x, y, key, "r=" + std::to_string(turns));
				}
		};
		plate(deck, inside, [&](int _x, int _y, int _turns) {
			return _x == 3 ? "hullSlopeWindow" : _turns != 1 && (_x + _y) % 3 == 0 ? "hullSlopeLamp" : (_x * 5 + _y) % 7 == 0 ? "hullSlopeVent" : "hullSlope";
		});
		//the humps: one over the hold, one over the engine room with a canopy
		auto hump = [&](int _x, int _y) { return _y >= 10 && _y <= 13 && _x >= 15 && _x <= 17; };
		auto canopy = [&](int _x, int _y) { return _y >= 10 && _y <= 13 && _x >= 29 && _x <= 31; };
		for (int y = 10; y <= 13; y++)
			for (int x = 1; x <= gridWidth; x++)
				if (hump(x, y) || canopy(x, y))
					putOn(roof, x, y, "hullTop");
		plate(roof, hump, [](int, int, int) { return "hullSlope"; });
		plate(roof, canopy, [](int, int, int _turns) { return _turns == 2 ? "hullSlopeRed" : "hullSlopeWindow"; });
		//and small things on the rest of it
		for (int y = 1; y <= gridDepth; y++)
			for (int x = 1; x <= gridWidth; x++)
				if (inside(x, y) && !roof.levelTiles[size_t(roof.coords2TileIndex(x, y))].hasAnything())
				{
					const int k = (x * 37 + y * 61 + x * y * 7) % 17;
					if (k < 7)
						putOn(roof, x, y, k < 3 ? "hullVent" : k < 5 ? "hullCap" : "hullBoxes", k < 3 || k > 4 ? "r=" + std::to_string((x + y) % 4) : "");
				}
		//both decks' area: all of that, and a tile round it
		for (isometricLevel* level : { &deck, &roof })
		{
			std::vector<sf::Vector2i> area;
			for (int y = 1; y <= gridDepth; y++)
				for (int x = 1; x <= gridWidth; x++)
				{
					bool near = false;
					for (int k = 0; k < 9 && !near; k++)
						if (const sf::Vector2i by(x + k % 3 - 1, y + k / 3 - 1); deck.isInLevel(by))
							near = deck.levelTiles[size_t(deck.coords2TileIndex(by.x, by.y))].hasAnything();
					if (near)
						area.push_back(sf::Vector2i(x, y));
				}
			decks::setArea(*level, area);
		}
		_ship.setCurrentLevel(0);
	}
}

namespace
{
	std::string folderFor(const std::string& _name, const char* _under = "ships/")
	{
		std::string folder = _under;
		for (char c : _name)
			folder += std::isalnum(static_cast<unsigned char>(c)) ? c : '_';
		return folder;
	}
	std::string num(double _value)
	{
		if (!std::isfinite(_value))
			_value = 0.0;
		std::ostringstream text;
		text.precision(12);
		text << _value;
		std::string s = text.str();
		if (s.find_first_of(".eE") == std::string::npos)
			s += ".0";
		return s;
	}
	std::string quoted(const std::string& _text)
	{
		std::string q = "\"";
		for (char c : _text)
		{
			if (c == '"' || c == '\\')
				q += '\\';
			q += c;
		}
		return q + "\"";
	}
	const char* orderName(flightOrder _order)
	{
		switch (_order)
		{
		case flightOrder::goTo: return "go_to";
		case flightOrder::stop: return "stop";
		case flightOrder::hold: return "hold";
		default: return "none";
		}
	}
	flightOrder orderFrom(const std::string& _name)
	{
		if (_name == "go_to") return flightOrder::goTo;
		if (_name == "stop") return flightOrder::stop;
		if (_name == "hold") return flightOrder::hold;
		return flightOrder::none;
	}
	vec2 pair(const toml::table& _table, const char* _field)
	{
		vec2 v(0.0, 0.0);
		if (const toml::array* a = _table[_field].as_array(); a && a->size() == 2)
		{
			v.x = (*a)[0].value<double>().value_or(0.0);
			v.y = (*a)[1].value<double>().value_or(0.0);
		}
		return v;
	}
}

namespace worldFiles
{
	void save(world& _world, gameManager& _files)
	{
		vessel& home = _world.home();
		const std::string stationName = home.layout.getStationName();
		_files.saveStationToDisc(&home.layout, stationName);
		std::ofstream out(stationName + ".world");
		out << "# The regions round " << stationName << ", and the bodies in them (ships, asteroids, derelicts): where they are, how\n";
		out << "# they move, and what they were told to do. Their decks are saved in the folder each one names. Positions are in\n";
		out << "# metres in their region, headings in radians. The first region is home, the station's.\n";
		for (int r = 0; r < _world.regionCount(); r++)
		{
			region& at = _world.regionAt(r);
			out << "\n[[region]]\n";
			out << "name = " << quoted(at.name) << "\n";
			out << "kind = " << quoted(at.kind) << "\n";
			out << "seed = " << at.seed << "\n";
			out << "radius = " << num(at.radius) << "\n";
			out << "middle = [" << num(at.middle.x) << ", " << num(at.middle.y) << "]\n";
			out << "sector = [" << num(at.sector.x) << ", " << num(at.sector.y) << "]\n";
			const vec2 corner = _world.gridCorner(r);
			out << "grid_corner = [" << num(corner.x) << ", " << num(corner.y) << "]\n";
			if (!at.generated)
				out << "generated = false   # charted, not visited: its bodies are made when a ship first arrives\n";
			if (at.sun.on())
				out << "sun = { strength = " << num(at.sun.strength) << ", azimuth = " << num(at.sun.azimuth) << ", elevation = " << num(at.sun.elevation) <<
					", colour = [" << num(at.sun.colour.x) << ", " << num(at.sun.colour.y) << ", " << num(at.sun.colour.z) << "], day_minutes = " <<
					num(at.sun.dayMinutes) << ", time_of_day = " << num(at.sun.timeOfDay(_world.gameSeconds())) << " }\n";
		}
		//what a body has marked for repair (deck, tile), and its terrain marked for levelling (with what each started job has
		//moved so far)
		auto writeMarks = [&](const vessel& _v) {
			if (!_v.repairs.jobs().empty())
			{
				out << "repairs = [";
				for (size_t k = 0; k < _v.repairs.jobs().size(); k++)
				{
					const repairJob& job = _v.repairs.jobs()[k];
					out << (k ? ", " : "") << "[" << job.level << ", " << job.tile.x << ", " << job.tile.y << "]";
				}
				out << "]\n";
			}
			if (!_v.levelling.jobs().empty())
			{
				out << "levelling = [";
				for (size_t k = 0; k < _v.levelling.jobs().size(); k++)
				{
					const levelJob& job = _v.levelling.jobs()[k];
					out << (k ? ", " : "") << "{ x = " << job.tile.x << ", y = " << job.tile.y << ", moved = [";
					for (size_t m = 0; m < job.moved.size() && m < job.plan.moves.size(); m++)
						out << (m ? ", " : "") << "{ material = " << quoted(job.plan.moves[m].material) << ", cut = " <<
							(job.plan.moves[m].cut ? "true" : "false") << ", kg = " << num(job.moved[m]) << " }";
					out << "] }";
				}
				out << "]\n";
			}
		};
		//the home station's marks (its decks are saved as the station's)
		if (!_world.home().repairs.jobs().empty() || !_world.home().levelling.jobs().empty())
		{
			out << "\n[home]\n";
			writeMarks(_world.home());
		}
		for (int i = 1; i < _world.count(); i++)
		{
			vessel& v = _world.at(i);
			if (v.folder.empty())
				v.folder = v.ship ? folderFor(v.name) : folderFor(v.name, "bodies/");
			const std::string& folder = v.folder;
			boost::system::error_code ignored;
			boost::filesystem::create_directories(folder, ignored);
			_files.saveStationToDisc(&v.layout, folder);
			if (v.ground)
			{
				std::string error;
				if (!v.ground->save(folder + "/terrain.dat", error))
					std::cout << "[ERROR] " << v.name << "'s terrain: " << error << std::endl;
			}
			const flightSystem& f = v.flight;
			out << "\n[[body]]\n";
			out << "name = " << quoted(v.name) << "\n";
			out << "kind = " << quoted(bodyKindName(v.kind)) << "\n";
			out << "owned = " << (v.owned ? "true" : "false") << "\n";
			//(in transit: no region)
			out << "region = " << quoted(v.region >= 0 && v.region < _world.regionCount() ? _world.regionAt(v.region).name : std::string()) << "\n";
			if (v.travel.phase != 0)
				out << "travel = { from = " << quoted(_world.regionAt(v.travel.from).name) << ", to = " << quoted(_world.regionAt(v.travel.to).name) <<
					", phase = " << v.travel.phase << ", seconds = " << num(v.travel.seconds) << ", left = " << num(v.travel.secondsLeft) <<
					", fuel_kg = " << num(v.travel.fuelKg) << " }\n";
			if (v.region >= 0 && v.orbit.phase != orbitPhase::none)
				out << "orbit = { phase = " << quoted(v.orbit.phase == orbitPhase::lift ? "lift" : v.orbit.phase == orbitPhase::up ? "up" : v.orbit.phase == orbitPhase::down ? "down" : "orbit") <<
					", down = " << num(v.orbit.down) << " }\n";
			out << "folder = " << quoted(folder) << "\n";
			if (v.onGrid)
			{
				out << "grid_offset = [" << v.gridOffset.x << ", " << v.gridOffset.y << "]\n";
				out << "deck_offset = " << v.deckOffset << "\n";
				if (v.gridTurn != 0)
					out << "grid_turn = " << v.gridTurn << "\n";
			}
			else if (v.ship)
				out << "height = " << num(v.height) << "\n";
			if (v.parking)
				out << "parking_at = [" << v.parkOffset.x << ", " << v.parkOffset.y << "]\nparking_deck = " << v.parkDeck << "\nparking_turn = " << v.parkTurn << "\n";
			writeMarks(v);
			out << "position = [" << num(f.position.x) << ", " << num(f.position.y) << "]\n";
			out << "velocity = [" << num(f.velocity.x) << ", " << num(f.velocity.y) << "]\n";
			out << "heading = " << num(f.heading) << "\n";
			out << "spin = " << num(f.spin) << "\n";
			out << "manual = " << (f.manual ? "true" : "false") << "\n";
			out << "order = " << quoted(orderName(f.order)) << "\n";
			out << "target = [" << num(f.target.x) << ", " << num(f.target.y) << "]\n";
			out << "max_speed = " << num(f.maxSpeed) << "\n";
			if (const dockLink* link = _world.linkOf(v); link && link->docked)
			{
				out << "docked_to = " << quoted(link->host->name) << "\n";
				out << "host_dock = [" << link->hostLevel << ", " << link->hostTile.x << ", " << link->hostTile.y << "]\n";
				out << "ship_dock = [" << link->shipLevel << ", " << link->shipTile.x << ", " << link->shipTile.y << "]\n";
				out << "cargo = " << link->cargo << "\n";
				out << "liquid = " << link->liquid << "\n";
			}
		}
		//the loose pieces from mining, and those the limpets are carrying (they are back on their bays when it is loaded)
		auto writePiece = [&](int _region, sf::Vector2<double> _at, double _height, const std::string& _material, double _kg) {
			if (_region < 0 || _region >= _world.regionCount() || _kg <= 0.0)
				return;
			out << "\n[[piece]]\nregion = " << quoted(_world.regionAt(_region).name) << "\nat = [" << num(_at.x) << ", " << num(_at.y) << "]\nheight = " <<
				num(_height) << "\nmaterial = " << quoted(_material) << "\nkg = " << num(_kg) << "\n";
		};
		for (const orePiece& p : _world.pieces.all())
			writePiece(p.region, p.at, p.height, p.material, p.kg);
		for (int i = 0; i < _world.count(); i++)
			for (const limpet& l : _world.at(i).limpets.limpets())
				writePiece(l.region, l.at, l.height, l.material, l.kg);
		//the player: where it is, and what it carries (slots numbered the pack's 0-31, then the hotbar's 32-36)
		const player& you = _world.character;
		if (you.placed && you.vessel >= 0 && you.vessel < _world.count())
		{
			out << "\n[player]\n";
			out << "vessel = " << quoted(_world.at(you.vessel).name) << "\n";
			out << "deck = " << you.deck << "\n";
			out << "height = " << num(you.height) << "\n";   //(on terrain: the floor it stands on, in half steps)
			out << "position = [" << num(you.position.x) << ", " << num(you.position.y) << "]\n";
			out << "facing = [" << num(you.facing.x) << ", " << num(you.facing.y) << "]\n";
			out << "torch = " << (you.torch ? "true" : "false") << "\n";
			out << "in_hand = " << you.inHand << "\n";
			out << "slots = [";
			bool first = true;
			for (int i = 0; i < inventory::slotCount; i++)
			{
				const inventorySlot& slot = you.carried.slot(i);
				if (slot.empty())
					continue;
				out << (first ? "\n" : ",\n") << "    { slot = " << i << ", material = " << quoted(slot.material) << ", kg = " << num(slot.kg) << " }";
				first = false;
			}
			out << (first ? "]\n" : "\n]\n");
		}
		out << progression::toText();   //the techs learnt
		std::cout << "[INFO] saved " << _world.regionCount() << " region(s) and " << (_world.count() - 1) << " other bodies in " << stationName << ".world" << std::endl;
	}

	bool load(world& _world, gameManager& _files, textureManager& _textures)
	{
		vessel& home = _world.home();
		const std::string stationName = home.layout.getStationName();
		//what the station had marked goes with its old decks (marked again from the save below)
		home.repairs.cancelAll();
		home.levelling.cancelAll();
		if (!_files.loadStationFromDisc(&home.layout, stationName, &_textures))
			return false;
		_world.clearShips();
		progression::restore(true, {});   //(unless the save says what is known, below)
		//the station back at the middle (an older save's positions are from it there; a newer one says where its grid is)
		home.flight.position = vec2(0.0, 0.0);
		home.flight.velocity = vec2(0.0, 0.0);
		//the player as saved, or (an older save, without one) put at its start again by the game
		_world.character = player();
		_world.updateActive();
		const std::string file = stationName + ".world";
		if (!boost::filesystem::exists(file))
			return true;   //an older save: just the station
		toml::table table;
		try
		{
			table = toml::parse_file(file);
		}
		catch (const toml::parse_error& _error)
		{
			std::cout << "[ERROR] " << file << " can't be read: " << _error.description() << " (the ships are left out)" << std::endl;
			return true;
		}
		if (const toml::table* p = table["progress"].as_table())
		{
			std::vector<std::string> techs;
			if (const toml::array* list = (*p)["techs"].as_array())
				for (const toml::node& tech : *list)
					if (const auto key = tech.value<std::string>())
						techs.push_back(*key);
			progression::restore((*p)["everything"].value<bool>().value_or(false), techs);
		}
		//docked ships go back on their docks once every ship is in
		struct dockedShip { vessel* ship; std::string host; int hostDock[3]; int shipDock[3]; int cargo; int liquid; };
		std::vector<dockedShip> docked;
		auto triple = [](const toml::table& _t, const char* _field, int _out[3]) {
			const toml::array* a = _t[_field].as_array();
			if (!a || a->size() != 3)
				return false;
			for (int i = 0; i < 3; i++)
				_out[i] = int((*a)[size_t(i)].value<int64_t>().value_or(0));
			return true;
		};
		//the regions: the first is home (the station's), the rest added after it
		if (const toml::array* list = table["region"].as_array())
		{
			for (size_t n = 0; n < list->size(); n++)
			{
				const toml::table* t = (*list)[n].as_table();
				if (!t)
					continue;
				const int index = n == 0 ? 0 : _world.addRegion((*t)["name"].value<std::string>().value_or("Region " + std::to_string(n)),
					(*t)["kind"].value<std::string>().value_or(""), std::uint32_t((*t)["seed"].value<int64_t>().value_or(0)));
				region& r = _world.regionAt(index);
				if (n == 0)
					r.name = (*t)["name"].value<std::string>().value_or(r.name);
				r.radius = (*t)["radius"].value<double>().value_or(regionTuning::radius);
				r.middle = pair(*t, "middle");
				r.sector = pair(*t, "sector");
				r.generated = (*t)["generated"].value<bool>().value_or(true);
				r.sun = lighting::sunlight();
				if (const toml::table* sun = (*t)["sun"].as_table())
				{
					r.sun.strength = float((*sun)["strength"].value<double>().value_or(0.0));
					r.sun.azimuth = float((*sun)["azimuth"].value<double>().value_or(r.sun.azimuth));
					r.sun.elevation = float((*sun)["elevation"].value<double>().value_or(r.sun.elevation));
					if (const toml::array* c = (*sun)["colour"].as_array(); c && c->size() == 3)
						r.sun.colour = sf::Vector3f(float((*c)[0].value<double>().value_or(1.0)), float((*c)[1].value<double>().value_or(1.0)),
							float((*c)[2].value<double>().value_or(1.0)));
					r.sun.dayMinutes = float((*sun)["day_minutes"].value<double>().value_or(0.0));
					r.sun.setTimeOfDay((*sun)["time_of_day"].value<double>().value_or(0.5), _world.gameSeconds());
				}
				if ((*t)["grid_corner"].as_array())
				{
					r.gridCorner = pair(*t, "grid_corner");
					r.gridSet = true;
				}
			}
		}
		//the bodies: [[body]] tables, and an older save's [[ship]] tables (ships, in the home region)
		struct grounded { vessel* body; sf::Vector2i offset; int decks; int turn; };
		std::vector<grounded> onGrid;
		std::vector<std::pair<vessel*, const toml::table*>> marks;   //(what each had marked, marked again once all are in place)
		if (const toml::table* h = table["home"].as_table())
			marks.push_back({ &home, h });
		for (const char* tableName : { "ship", "body" })
		{
			const toml::array* bodies = table[tableName].as_array();
			if (!bodies)
				continue;
			for (const toml::node& node : *bodies)
			{
				const toml::table* t = node.as_table();
				if (!t)
					continue;
				const bodyKind kind = bodyKindFrom((*t)["kind"].value<std::string>().value_or("ship"), bodyKind::ship);
				const std::string name = (*t)["name"].value<std::string>().value_or(_world.nextShipName());
				const std::string folder = (*t)["folder"].value<std::string>().value_or(folderFor(name));
				if (!boost::filesystem::exists(folder + "/0.level"))
				{
					std::cout << "[ERROR] " << name << "'s decks aren't in " << folder << " (left out)" << std::endl;
					continue;
				}
				vessel& v = _world.add(name, kind == bodyKind::ship);
				v.kind = kind;
				v.owned = (*t)["owned"].value<bool>().value_or(kind == bodyKind::ship);
				v.folder = folder;
				const int in = _world.regionNamed((*t)["region"].value<std::string>().value_or(_world.regionAt(0).name));
				v.region = in >= 0 ? in : 0;
				//on its way to another region: to its region's edge, or in transit (in none)
				if (const toml::table* travel = (*t)["travel"].as_table())
				{
					travelPlan& plan = v.travel;
					plan.from = _world.regionNamed((*travel)["from"].value<std::string>().value_or(""));
					plan.to = _world.regionNamed((*travel)["to"].value<std::string>().value_or(""));
					plan.phase = int((*travel)["phase"].value<int64_t>().value_or(0));
					plan.seconds = (*travel)["seconds"].value<double>().value_or(0.0);
					plan.secondsLeft = (*travel)["left"].value<double>().value_or(plan.seconds);
					plan.fuelKg = (*travel)["fuel_kg"].value<double>().value_or(0.0);
					if (plan.from < 0 || plan.to < 0 || plan.phase < 1 || plan.phase > 2)
						plan = travelPlan();
					else if (plan.phase == 2)
						v.region = -1;
				}
				_files.loadStationFromDisc(&v.layout, folder, &_textures);
				v.layout.setStationName(name);
				if (boost::filesystem::exists(folder + "/terrain.dat"))
				{
					std::string error;
					if (!v.makeGround()->load(folder + "/terrain.dat", error))
					{
						std::cout << "[ERROR] " << name << "'s terrain can't be read: " << error << " (left out)" << std::endl;
						v.ground.reset();
						v.flight.setGround(nullptr);
						v.layout.setGround(nullptr);
						v.levelling.setGround(nullptr);
					}
				}
				marks.push_back({ &v, t });
				if (const toml::array* g = (*t)["grid_offset"].as_array(); g && g->size() == 2)
					onGrid.push_back({ &v, sf::Vector2i(int((*g)[0].value<int64_t>().value_or(0)), int((*g)[1].value<int64_t>().value_or(0))),
						int((*t)["deck_offset"].value<int64_t>().value_or(0)), int((*t)["grid_turn"].value<int64_t>().value_or(0)) });
				if (const toml::array* g = (*t)["parking_at"].as_array(); g && g->size() == 2)
				{
					v.parking = true;
					v.parkOffset = sf::Vector2i(int((*g)[0].value<int64_t>().value_or(0)), int((*g)[1].value<int64_t>().value_or(0)));
					v.parkDeck = int((*t)["parking_deck"].value<int64_t>().value_or(0));
					v.parkTurn = turning::wrap(int((*t)["parking_turn"].value<int64_t>().value_or(0)));
				}
				flightSystem& f = v.flight;
				f.update();
				v.height = (*t)["height"].value<double>().value_or(0.0);
				f.position = pair(*t, "position");
				f.velocity = pair(*t, "velocity");
				f.heading = (*t)["heading"].value<double>().value_or(0.0);
				f.spin = (*t)["spin"].value<double>().value_or(0.0);
				f.maxSpeed = (*t)["max_speed"].value<double>().value_or(shipTuning::defaultMaxSpeed);
				f.order = orderFrom((*t)["order"].value<std::string>().value_or("none"));
				f.target = pair(*t, "target");
				f.manual = (*t)["manual"].value<bool>().value_or(false);
				dockedShip d;
				d.ship = &v;
				d.host = (*t)["docked_to"].value<std::string>().value_or("");
				d.cargo = int((*t)["cargo"].value<int64_t>().value_or(0));
				d.liquid = int((*t)["liquid"].value<int64_t>().value_or(0));
				if (!d.host.empty() && triple(*t, "host_dock", d.hostDock) && triple(*t, "ship_dock", d.shipDock))
					docked.push_back(d);
				if (v.parking)
					f.dockAt(f.position, v.parkTurn * turning::eighth, vec2(0.0, 0.0));   //(its berth is set each tick, from its place on the grid)
				if (v.travel.phase == 2)
					f.docked = true;   //(held in transit)
				if (const toml::table* orbit = (*t)["orbit"].as_table(); orbit && v.region >= 0)
				{
					const std::string phase = (*orbit)["phase"].value<std::string>().value_or("");
					v.orbit.phase = phase == "lift" ? orbitPhase::lift : phase == "up" ? orbitPhase::up : phase == "down" ? orbitPhase::down :
						phase == "orbit" ? orbitPhase::orbit : orbitPhase::none;
					v.orbit.down = std::clamp((*orbit)["down"].value<double>().value_or(0.0), 0.0, 1.0);
					f.docked = v.aloft();
				}
			}
		}
		//on their grid again, where they were
		for (const grounded& g : onGrid)
			_world.placeOnGrid(*g.body, g.offset, g.decks, g.turn);
		//what was marked for repair (deck, tile) and for levelling (tile, and what a started job had moved), marked again
		for (const auto& [v, t] : marks)
		{
			if (const toml::array* list = (*t)["repairs"].as_array())
				for (const toml::node& r : *list)
					if (const toml::array* a = r.as_array(); a && a->size() == 3)
						v->repairs.mark(int((*a)[0].value<int64_t>().value_or(-1)),
							sf::Vector2i(int((*a)[1].value<int64_t>().value_or(0)), int((*a)[2].value<int64_t>().value_or(0))));
			if (const toml::array* list = (*t)["levelling"].as_array())
				for (const toml::node& l : *list)
					if (const toml::table* job = l.as_table())
					{
						std::vector<levelPlan::move> moved;
						if (const toml::array* m = (*job)["moved"].as_array())
							for (const toml::node& each : *m)
								if (const toml::table* e = each.as_table())
									moved.push_back({ (*e)["material"].value<std::string>().value_or(""), (*e)["kg"].value<double>().value_or(0.0),
										(*e)["cut"].value<bool>().value_or(true) });
						v->levelling.restore(sf::Vector2i(int((*job)["x"].value<int64_t>().value_or(0)), int((*job)["y"].value<int64_t>().value_or(0))), moved);
					}
		}
		//the loose pieces from mining
		if (const toml::array* list = table["piece"].as_array())
			for (const toml::node& each : *list)
				if (const toml::table* t = each.as_table())
				{
					orePiece p;
					p.region = _world.regionNamed((*t)["region"].value<std::string>().value_or(""));
					const vec2 at = pair(*t, "at");
					p.at = p.from = sf::Vector2<double>(at.x, at.y);
					p.height = p.fromHeight = (*t)["height"].value<double>().value_or(0.0);
					p.material = (*t)["material"].value<std::string>().value_or("");
					p.kg = (*t)["kg"].value<double>().value_or(0.0);
					if (p.region >= 0 && p.kg > 0.0 && findMaterial(p.material))
						_world.pieces.add(p);
				}
		//asteroids from before they were terrain: made again as lumps of terrain (where they were)
		for (int i = 0; i < _world.count(); i++)
			_world.convertOldAsteroid(_world.at(i));
		//the player
		if (const toml::table* p = table["player"].as_table())
		{
			player& you = _world.character;
			const std::string on = (*p)["vessel"].value<std::string>().value_or(stationName);
			for (int i = 0; i < _world.count(); i++)
				if (_world.at(i).name == on)
					you.vessel = i;
			you.deck = std::clamp(int((*p)["deck"].value<int64_t>().value_or(0)), 0, std::max(_world.at(you.vessel).layout.getLayerListSize() - 1, 0));
			const vec2 at = pair(*p, "position"), facing = pair(*p, "facing");
			you.position = sf::Vector2f(float(at.x), float(at.y));
			//its height (on terrain, which floor it is on); a save from before: on terrain, its surface there
			const vessel& under = _world.at(you.vessel);
			const double surface = under.ground ? under.ground->surfaceAt(you.position.x, you.position.y) : 0.0;
			you.height = (*p)["height"].value<double>().value_or(surface);
			if (std::abs(facing.x) + std::abs(facing.y) > 1e-6)
				you.facing = sf::Vector2f(float(facing.x), float(facing.y)) / float(std::sqrt(facing.x * facing.x + facing.y * facing.y));
			you.torch = (*p)["torch"].value<bool>().value_or(false);
			you.inHand = std::clamp(int((*p)["in_hand"].value<int64_t>().value_or(0)), 0, inventory::hotbarSlots - 1);
			if (const toml::array* slots = (*p)["slots"].as_array())
				for (const toml::node& node : *slots)
					if (const toml::table* s = node.as_table())
					{
						const int index = int((*s)["slot"].value<int64_t>().value_or(-1));
						const std::string material = (*s)["material"].value<std::string>().value_or("");
						if (!you.carried.setSlot(index, material, (*s)["kg"].value<double>().value_or(0.0)))
							std::cout << "[ERROR] the player's slot " << index << " (" << material << ") can't be put back: left empty" << std::endl;
					}
			you.placed = true;
		}
		for (const dockedShip& d : docked)
		{
			vessel* host = nullptr;
			for (int i = 0; i < _world.count(); i++)
				if (_world.at(i).name == d.host)
					host = &_world.at(i);
			if (!host || !_world.relink(*d.ship, d.shipDock[0], sf::Vector2i(d.shipDock[1], d.shipDock[2]), *host, d.hostDock[0],
				sf::Vector2i(d.hostDock[1], d.hostDock[2]), d.cargo, d.liquid))
				std::cout << "[ERROR] " << d.ship->name << " couldn't go back on its dock at " << d.host << " (left floating)" << std::endl;
		}
		_world.updateActive();
		std::cout << "[INFO] loaded " << _world.regionCount() << " region(s) and " << (_world.count() - 1) << " other bodies from " << file << std::endl;
		return true;
	}
}

int world::debugLand(const regionKindInfo& _kind, std::string* _whyNot)
{
	auto refuse = [&](const std::string& _why) { if (_whyNot) *_whyNot = _why; return -1; };
	if (!_kind.hasSurface)
		return refuse(_kind.name + " has no landing site");
	//a region of the kind, or a new one charted near home
	int to = -1;
	for (int r = 0; r < regionCount() && to < 0; r++)
		if (regions[size_t(r)].kind == _kind.key)
			to = r;
	if (to < 0)
		to = addRegionOfKind(_kind, std::uint32_t(regionCount() * 7919 + 101), regions[0].sector + vec2(20.0 + 5.0 * regionCount(), 10.0));
	//the player's ship: the first they own, else a new one
	vessel* ship = nullptr;
	for (const std::unique_ptr<vessel>& v : vessels)
		if (v->ship && v->owned)
		{
			ship = v.get();
			break;
		}
	if (!ship)
		ship = &newShip();
	if (ship->region != to || ship->region < 0)
		jumpTo(*ship, to);
	else if (ship->onGrid)
		leaveGrid(*ship);
	bringDown(*ship);
	ship->orbit = orbitPlan();
	const vessel* site = surfaceOf(to);
	if (!site)
		return refuse("the landing site wasn't made");
	//down on the flat ground round the site's middle
	ship->flight.update();
	const sf::Vector2<double> middle = ship->flight.centreOnGrid();
	const sf::Vector2i near = site->gridOffset + sf::Vector2i((site->ground->width() + 1) / 2, (site->ground->depth() + 1) / 2) -
		sf::Vector2i(int(middle.x), int(middle.y));
	sf::Vector2i offset;
	int deck = 0;
	if (!landingPlace(*ship, near, offset, deck))
		return refuse("no flat ground near the site's middle");
	ship->parking = false;
	placeOnGrid(*ship, offset, deck);
	updateActive();
	return numberOf(*ship);
}

bool world::debugTeleport(int _body, int _deck, const sf::Vector2i* _near, std::string* _whyNot)
{
	auto refuse = [&](const std::string& _why) { if (_whyNot) *_whyNot = _why; return false; };
	if (_body < 0 || _body >= count())
		return refuse("nothing is picked");
	vessel& to = at(_body);
	const int decks = to.layout.getLayerListSize();
	bool stands = false;
	if (to.ground)
	{
		walking::ground onLand(*to.layout.getIsoLevel(0.f));
		onLand.land = to.ground.get();
		onLand.decks = decks;
		stands = character.placeOnLand(_body, onLand);
	}
	else
	{
		if (_deck >= 0 && _deck < decks)
			stands = character.placeAtStart(_body, _deck, *to.layout.getIsoLevel(float(_deck)), _near);
		for (int d = 0; d < decks && !stands; d++)
			stands = character.placeAtStart(_body, d, *to.layout.getIsoLevel(float(d)));
		if (stands)
			character.height = double(character.deck * terrainTuning::stepsPerDeck);
	}
	if (!stands)
		return refuse("there is nowhere to stand on " + to.name + " (no clear, floored tile)");
	updateActive();
	return true;
}
