#include "limpets.h"
#include "levelling.h"
#include "station.h"
#include "terrain.h"
#include "textureManager.h"
#include "tileCatalogue.h"
#include "world.h"
#include <SFML/Graphics.hpp>
#include <algorithm>
#include <cmath>

namespace
{
	using place = sf::Vector2<double>;
	double apart(place _a, place _b) { return std::hypot(_a.x - _b.x, _a.y - _b.y); }
}

void orePiece::placeAt(double _now, place& _at, double& _height) const
{
	const double t = std::clamp((_now - thrown) / limpetTuning::throwSeconds, 0.0, 1.0);
	const double way = 1.0 - (1.0 - t) * (1.0 - t);   //quick off the rock, slowing to a stop
	_at = from + (at - from) * way;
	_height = fromHeight + (height - fromHeight) * way;
}

orePiece* orePieces::find(int _id)
{
	for (orePiece& p : list)
		if (p.id == _id)
			return &p;
	return nullptr;
}

int orePieces::add(orePiece _piece)
{
	_piece.id = nextId++;
	list.push_back(_piece);
	return _piece.id;
}

void orePieces::remove(int _id)
{
	list.erase(std::remove_if(list.begin(), list.end(), [&](const orePiece& _p) { return _p.id == _id; }), list.end());
}

int orePieces::countNear(int _region, place _at, double _radius) const
{
	return int(std::count_if(list.begin(), list.end(), [&](const orePiece& _p) { return _p.region == _region && apart(_p.at, _at) <= _radius; }));
}

const char* limpetStatusName(limpetStatus _status)
{
	switch (_status)
	{
	case limpetStatus::broken: return "broken";
	case limpetStatus::notParked: return "on its bay: it flies while the ship is parked";
	case limpetStatus::nothingLoose: return "on its bay: nothing loose in reach";
	case limpetStatus::charging: return "on its bay, charging itself";
	case limpetStatus::noRoom: return "no room for it in the containers";
	case limpetStatus::going: return "flying to a piece";
	case limpetStatus::taking: return "taking hold of a piece";
	case limpetStatus::returning: return "bringing it back";
	case limpetStatus::unloading: return "unloading";
	default: return "off";
	}
}

const limpet* limpetSystem::limpetOf(const tileObject& _bay) const
{
	for (const limpet& l : list)
		if (l.bay == &_bay)
			return &l;
	return nullptr;
}

void limpetSystem::update()
{
	station& decks = body->layout;
	if (built && seenRevision == decks.getRevision())
		return;
	built = true;
	seenRevision = decks.getRevision();
	std::vector<limpet> before;
	before.swap(list);
	for (int lv = 0; lv < decks.getLayerListSize(); lv++)
	{
		isometricLevel& level = *decks.getIsoLevel(float(lv));
		const int w = int(level.getSizeW());
		for (int i : level.builtTiles())
			level.levelTiles[size_t(i)].forEachObject([&](tileObject* _o) {
				if (!_o->type || _o->isPart() || !_o->type->limpet.isBay())
					return;
				limpet l;
				const sf::Vector2i at(i % w + 1, i / w + 1);
				for (limpet& old : before)
					if (old.level == lv && old.tile == at)
					{
						l = old;
						old.kg = 0.0;   //(it goes on with it)
					}
				l.bay = _o;
				l.level = lv;
				l.tile = at;
				list.push_back(l);
			});
	}
	//a bay taken away: what its limpet carried is left where it was
	for (limpet& gone : before)
		letGo(gone);
}

void limpetSystem::letGo(limpet& _l)
{
	if (_l.kg > 1e-6 && universe)
	{
		orePiece p;
		p.region = _l.region;
		p.at = p.from = _l.at;
		p.height = p.fromHeight = _l.height;
		p.material = _l.material;
		p.kg = _l.kg;
		universe->pieces.add(p);
	}
	_l.kg = 0.0;
	_l.material.clear();
}

double limpetSystem::unload(limpet& _l)
{
	const materialInfo* material = findMaterial(_l.material);
	std::vector<tileObject*> stores;
	levellingSystem::storesOn(body->layout, stores);
	if (material)
		for (tileObject* store : stores)
			if (_l.kg > 1e-9)
				_l.kg -= storage::put(*store, *material, _l.kg);
	if (_l.kg <= 1e-6)
	{
		_l.kg = 0.0;
		_l.material.clear();
	}
	return _l.kg;
}

bool limpetSystem::choose(limpet& _l, bool& _full)
{
	const limpetProperties& type = _l.bay->type->limpet;
	std::vector<tileObject*> stores;
	levellingSystem::storesOn(body->layout, stores);
	const double now = universe->gameSeconds();
	double nearest = type.reach;
	_l.piece = 0;
	_full = false;
	for (const orePiece& p : universe->pieces.all())
	{
		const double d = apart(p.at, _l.at);
		if (p.region != body->region || d > nearest || !p.settled(now))
			continue;
		bool taken = false;
		for (int i = 0; i < universe->count() && !taken; i++)
			for (const limpet& other : universe->at(i).limpets.limpets())
				taken = taken || (&other != &_l && other.piece == p.id);
		if (taken)
			continue;
		double room = 0.0;
		if (const materialInfo* material = findMaterial(p.material))
			for (const tileObject* store : stores)
				room += storage::room(*store, *material);
		//(the others' loads of it are on their way in)
		for (const limpet& other : list)
			if (&other != &_l && other.material == p.material)
				room -= other.kg;
		if (room < 1.0)
		{
			_full = true;
			continue;
		}
		nearest = d;
		_l.piece = p.id;
	}
	return _l.piece != 0;
}

bool limpetSystem::fly(limpet& _l, place _to, double _height, double _dt)
{
	const limpetProperties& type = _l.bay->type->limpet;
	//with flat cells (or damaged) it still gets home, slowly
	double go = type.speed * std::max(_l.bay->condition(), 0.3) * (_l.battery > 0.0 ? 1.0 : 0.35) * _dt;
	_l.battery = std::max(0.0, _l.battery - _dt);
	const double left = apart(_l.at, _to);
	const bool over = left < 0.35;   //above it: down to it
	const double dx = _to.x - _l.at.x, dy = _to.y - _l.at.y;
	const place ahead = left > 1e-9 ? place(dx / left, dy / left) : place(0.0, 0.0);
	double wanted = _height;
	if (!over)
	{
		//clear of everything under it and a little way on
		double top = std::max(_height, universe->topAt(body->region, _l.at));
		for (double k : { 0.75, 1.5, 2.25 })
			top = std::max(top, universe->topAt(body->region, _l.at + ahead * std::min(k, left)));
		wanted = top + limpetTuning::clearance;
	}
	const double climb = limpetTuning::climb * _dt;
	_l.height += std::clamp(wanted - _l.height, -climb, climb);

	//across: an eighth of a turn at a time, the slanting stretch first
	while (go > 1e-9)
	{
		const double x = _to.x - _l.at.x, y = _to.y - _l.at.y;
		const double ax = std::abs(x), ay = std::abs(y);
		if (ax < 1e-6 && ay < 1e-6)
			break;
		const bool slanting = ax > 1e-6 && ay > 1e-6;
		const double each = slanting ? std::min({ ax, ay, go / std::sqrt(2.0) }) : std::min(std::max(ax, ay), go);
		const int sx = ax > 1e-6 ? (x > 0.0 ? 1 : -1) : 0, sy = ay > 1e-6 ? (y > 0.0 ? 1 : -1) : 0;
		const place next(_l.at.x + sx * each, _l.at.y + sy * each);
		if (each > 0.02)
		{
			static const int eighth[3][3] = { { 5, 4, 3 }, { 6, 0, 2 }, { 7, 0, 1 } };   //[sx + 1][sy + 1]
			_l.heading = eighth[sx + 1][sy + 1];
		}
		//not into anything: it waits until it has climbed over it
		if (!over && _l.height < universe->topAt(body->region, next) + 0.3)
			break;
		_l.at = next;
		go -= slanting ? each * std::sqrt(2.0) : each;
	}
	_l.sincePuff += _dt;
	if (_l.sincePuff >= 0.2 && !over)
	{
		_l.sincePuff = 0.0;
		_l.dust.push_back({ _l.at, _l.height, 0.0 });
	}
	return apart(_l.at, _to) < 1e-3 && std::abs(_l.height - _height) < 1e-3;
}

void limpetSystem::tick(double _dt)
{
	update();
	if (list.empty() || !universe || _dt <= 0.0)
		return;
	sf::Vector2i offset;
	int deckOffset = 0;
	const bool parked = body->region >= 0 && universe->gridPlace(*body, offset, deckOffset);
	for (limpet& l : list)
	{
		const tileTypeInfo& type = *l.bay->type;
		if (l.battery < 0.0)
			l.battery = type.limpet.batterySeconds;
		l.was = l.at;
		l.wasHeight = l.height;
		for (limpet::puff& p : l.dust)
			p.age += _dt;
		while (!l.dust.empty() && l.dust.front().age > 2.0)
			l.dust.pop_front();

		const place home(double(l.tile.x + offset.x), double(l.tile.y + offset.y));
		const double homeHeight = double((l.level + deckOffset) * terrainTuning::stepsPerDeck) + limpetTuning::bayTop;
		if (!parked)
		{
			//its ship is leaving: what it carries stays, and it is back on its bay
			letGo(l);
			l.out = false;
			l.piece = 0;
			l.dust.clear();
			l.status = limpetStatus::notParked;
			l.battery = std::min(type.limpet.batterySeconds, l.battery + limpetTuning::chargeRate * _dt);
			continue;
		}
		l.region = body->region;
		const bool wanted = !l.bay->broken() && !(findSetting(type, "on") && l.bay->getSetting("on") == 0.0);
		if (!l.out)
		{
			if (apart(l.at, home) > 0.01 || std::abs(l.height - homeHeight) > 0.01)   //(its ship has moved since)
			{
				l.at = l.was = home;
				l.height = l.wasHeight = homeHeight;
			}
			l.battery = std::min(type.limpet.batterySeconds, l.battery + limpetTuning::chargeRate * _dt);
			bool full = false;
			if (l.kg > 0.0)
			{
				l.status = limpetStatus::unloading;
				l.working += _dt;
				if (l.working >= limpetTuning::workSeconds && unload(l) > 0.0)
					l.status = limpetStatus::noRoom;
			}
			else if (l.bay->broken())
				l.status = limpetStatus::broken;
			else if (!wanted)
				l.status = limpetStatus::off;
			else if (!choose(l, full))
				l.status = full ? limpetStatus::noRoom : limpetStatus::nothingLoose;
			else
			{
				//enough in its cells to get there and back
				const orePiece& p = *universe->pieces.find(l.piece);
				const double there = apart(p.at, l.at) * std::sqrt(2.0) / std::max(type.limpet.speed * std::max(l.bay->condition(), 0.3), 1e-6);
				if (l.battery < std::min(type.limpet.batterySeconds, there * 2.0 + 10.0) - 1e-6)
				{
					l.piece = 0;
					l.status = limpetStatus::charging;
				}
				else
				{
					l.out = true;
					l.working = 0.0;
					l.status = limpetStatus::going;
				}
			}
			continue;
		}
		//out: to its piece (or straight back, if that is gone or it is switched off)
		orePiece* p = l.piece ? universe->pieces.find(l.piece) : nullptr;
		if (p && wanted && p->region == body->region)
		{
			if (l.status == limpetStatus::going && fly(l, p->at, p->height, _dt))
			{
				l.status = limpetStatus::taking;
				l.working = 0.0;
			}
			else if (l.status == limpetStatus::taking && (l.working += _dt) >= limpetTuning::workSeconds)
			{
				l.material = p->material;
				l.kg = std::min(p->kg, type.limpet.carryKg);
				p->kg -= l.kg;
				if (p->kg <= 1e-6)
					universe->pieces.remove(l.piece);
				l.piece = 0;
				l.status = limpetStatus::returning;
			}
			continue;
		}
		l.piece = 0;
		l.status = limpetStatus::returning;
		if (fly(l, home, homeHeight, _dt))
		{
			l.out = false;
			l.working = 0.0;
		}
	}
}

namespace miningView
{
	void loadArt(textureManager& _textures)
	{
		_textures.addTexture("limpet", "tiles/limpet.png");
		_textures.addTexture("orePiece", "tiles/orePiece.png");
	}

	void drawLoose(sf::RenderTarget& _target, textureManager& _textures, world& _world, vessel& _viewed, int _shownDeck, bool _uncut, float _fraction, bool _dim)
	{
		sf::Vector2i offset;
		int deckOffset = 0;
		if (_viewed.region < 0 || !_world.gridPlace(_viewed, offset, deckOffset) || !_textures.hasTexture("limpet") || !_textures.hasTexture("orePiece"))
			return;
		const isometricLevel& shown = *_viewed.layout.getIsoLevel(float(_shownDeck));
		const int region = _viewed.region;
		const double floor = double((_shownDeck + deckOffset) * terrainTuning::stepsPerDeck);
		const double cut = floor + terrainTuning::stepsPerDeck;   //(what is above the shown deck isn't drawn)
		const double now = _world.gameSeconds() + _fraction * simulationManager::tickLength;
		const float light = _dim ? 0.72f : 1.f;
		auto topAt = [&](place _at) { return _uncut ? _world.topAt(region, _at) : std::min(_world.topAt(region, _at), cut); };
		auto screen = [&](place _at, double _height) {
			return shown.tileCentreWorld(sf::Vector2f(float(_at.x - offset.x), float(_at.y - offset.y))) - sf::Vector2f(0.f, float(_height - floor) * terrainTuning::stepPx);
		};
		auto shade = [&](sf::Color _c, float _by, float _alpha) {
			return sf::Color(sf::Uint8(_c.r * _by), sf::Uint8(_c.g * _by), sf::Uint8(_c.b * _by), sf::Uint8(255.f * _alpha));
		};
		//behind something taller nearer the screen: seen faintly
		auto seen = [&](place _at, double _height) {
			for (int k = 1; k <= 8; k++)
				if (topAt(_at + place(k, k)) > _height + 1.6 * k + 0.4)
					return 0.35f;
			return 1.f;
		};
		auto blob = [&](sf::Vector2f _at, float _rx, float _ry, sf::Color _colour, const sf::BlendMode& _blend) {
			sf::VertexArray fan(sf::TriangleFan);
			fan.append({ _at, _colour });
			for (int k = 0; k <= 14; k++)
				fan.append({ _at + sf::Vector2f(std::cos(k * 0.448799f) * _rx, std::sin(k * 0.448799f) * _ry), sf::Color(_colour.r, _colour.g, _colour.b, 0) });
			_target.draw(fan, _blend);
		};
		auto shadow = [&](place _at, double _height, float _size) {
			const double top = topAt(_at);
			if (top > _height || _height - top > 14.0)
				return;
			blob(screen(_at, top), _size, _size * 0.5f, sf::Color(0, 0, 0, sf::Uint8(130.0 * (1.0 - (_height - top) / 16.0))), sf::BlendAlpha);
		};
		auto stone = [&](sf::Vector2f _at, int _look, const std::string& _material, double _kg, float _alpha) {
			const materialInfo* m = findMaterial(_material);
			sf::Sprite s(*_textures.getTexture("orePiece"), sf::IntRect(24 * (std::abs(_look) % 3), 0, 24, 24));
			s.setOrigin(12.f, 12.f);
			s.setPosition(_at);
			//(by its size: a full piece is about a metre and a half across)
			const float size = float(std::clamp(std::cbrt(_kg / limpetTuning::pieceKg), 0.45, 1.5));
			s.setScale(size, size);
			const sf::Color c = m ? m->colour : sf::Color(140, 130, 120);
			s.setColor(shade(sf::Color(sf::Uint8(std::min(255, c.r + 60)), sf::Uint8(std::min(255, c.g + 60)), sf::Uint8(std::min(255, c.b + 60))), light, _alpha));
			_target.draw(s);
		};
		//(over the cutaway, not up where the rock it hides was)
		auto drawnHeight = [&](double _height, double _over) { return _uncut ? _height : std::min(_height, cut + _over); };

		//the far ones first
		struct thing { double depth; const orePiece* piece; const limpet* drone; int deck; };
		std::vector<thing> things;
		for (const orePiece& p : _world.pieces.all())
			if (p.region == region)
				things.push_back({ p.at.x + p.at.y, &p, nullptr, 0 });
		for (int i = 0; i < _world.count(); i++)
		{
			const vessel& v = _world.at(i);
			sf::Vector2i theirs;
			int theirDecks = 0;
			if (v.region != region || !_world.gridPlace(v, theirs, theirDecks))
				continue;
			for (const limpet& l : v.limpets.limpets())
				if (l.battery >= 0.0 && l.status != limpetStatus::notParked)
					things.push_back({ l.at.x + l.at.y, nullptr, &l, l.level + theirDecks });
		}
		std::sort(things.begin(), things.end(), [](const thing& _a, const thing& _b) { return _a.depth < _b.depth; });
		for (const thing& t : things)
		{
			if (t.piece)
			{
				place at;
				double height = 0.0;
				t.piece->placeAt(now, at, height);
				height = drawnHeight(height + 0.12 * std::sin(now * 0.9 + t.piece->id), 0.8);
				shadow(at, height, 11.f);
				stone(screen(at, height), t.piece->id, t.piece->material, t.piece->kg, seen(at, height));
				continue;
			}
			const limpet& l = *t.drone;
			if (!l.out && !_uncut && t.deck > _shownDeck + deckOffset)
				continue;
			const place at = l.was + (l.at - l.was) * double(_fraction);
			const double height = drawnHeight(l.wasHeight + (l.height - l.wasHeight) * double(_fraction), limpetTuning::clearance);
			const float alpha = seen(at, height);
			for (const limpet::puff& p : l.dust)
			{
				const float age = float(p.age) / 2.f;
				blob(screen(p.at, drawnHeight(p.height, limpetTuning::clearance) - 0.25 - 0.5 * age), 3.f + 6.f * age, 2.f + 4.f * age,
					shade(sf::Color(190, 178, 160), light, 0.38f * (1.f - age) * alpha), sf::BlendAlpha);
			}
			if (l.out)
				shadow(at, height, 13.f);
			const sf::Vector2f p = screen(at, height);
			//what it carries, held under it
			if (l.kg > 0.0)
				stone(p + sf::Vector2f(0.f, l.out ? 5.f : -1.f), int(l.tile.x + l.tile.y), l.material, l.kg, alpha);
			sf::Sprite s(*_textures.getTexture("limpet"), sf::IntRect(32 * l.heading, 0, 32, 32));
			s.setOrigin(16.f, 22.f);
			s.setPosition(sf::Vector2f(std::round(p.x), std::round(p.y)) - sf::Vector2f(0.f, l.kg > 0.0 ? 5.f : 0.f));
			s.setColor(shade(sf::Color::White, light, alpha));
			_target.draw(s);
			//its light: a blink each second, amber out and green on its bay
			if (l.status != limpetStatus::broken && l.status != limpetStatus::off && std::fmod(now + l.tile.x * 0.3, 1.0) < 0.22)
			{
				const sf::Vector2f lamp = s.getPosition() - sf::Vector2f(0.f, 15.f);
				const sf::Color c = l.out ? sf::Color(255, 170, 50) : sf::Color(90, 255, 130);
				blob(lamp, 11.f, 11.f, sf::Color(c.r, c.g, c.b, sf::Uint8(190.f * alpha)), sf::BlendAdd);
				blob(lamp, 3.f, 3.f, sf::Color(255, 255, 255, sf::Uint8(255.f * alpha)), sf::BlendAdd);
			}
		}
	}
}
