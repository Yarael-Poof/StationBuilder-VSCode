#include "surroundings.h"
#include "exteriorView.h"
#include "lineArt.h"
#include "shipView.h"
#include "turning.h"
#include <algorithm>
#include <cmath>

namespace
{
	const size_t mostLit = 4;           //groups with a lighting of their own; any more are drawn unlit
	const float cullMargin = 160.f;     //px round a body's tiles: its art stands out over them

	//a way in the region (metres) on the screen, world px
	sf::Vector2f onScreen(vec2 _metres)
	{
		const double x = _metres.x / shipTuning::tileMetres, y = _metres.y / shipTuning::tileMetres;
		return sf::Vector2f(float((x - y) * 32.0), float((x + y) * 16.0));
	}
	sf::Vector2f rounded(sf::Vector2f _v) { return sf::Vector2f(std::round(_v.x), std::round(_v.y)); }
	sf::Vector2f middleOf(vessel& _body, int _deck)
	{
		const sf::Vector2<double> m = _body.flight.centreOnGrid();
		return _body.layout.getIsoLevel(float(_deck))->tileCentreWorld(sf::Vector2f(float(m.x), float(m.y)));
	}

	//everything placed from the body on screen
	struct placing
	{
		world& all;
		vessel& here;
		int shown;
		double lag;
		vec2 at(const vessel& _body) const { return _body.flight.position - _body.flight.velocity * lag; }
		vec2 corner(const vessel& _body) const { return at(_body) - _body.flight.gridCentreMetres(); }
		double high(const vessel& _body) const { return all.heightOf(_body) - (_body.onGrid || _body.flight.docked ? 0.0 : _body.climbing * lag); }
		//how many decks lower than the shown deck's floor a body's deck is
		double below(const vessel& _body, int _deck) const { return double(shown) + high(here) - high(_body) - double(_deck); }
		//from a place on a body's own grid to its place on the screen's
		sf::Vector2f shiftOf(vessel& _body, int _deck) const
		{
			return middleOf(here, shown) + onScreen(at(_body) - at(here)) - middleOf(_body, _deck) + sf::Vector2f(0.f, float(below(_body, _deck)) * exteriorView::deckHeight);
		}
		//all of it on the screen, and a margin round it
		sf::FloatRect boxOf(vessel& _body) const
		{
			const isometricLevel& level = *_body.layout.getIsoLevel(0.f);
			sf::Vector2i first(1, 1), last(int(level.getSizeW()), int(level.getSizeH()));
			if (!_body.ground)
			{
				//only what is built (a station's grid is mostly empty)
				const int wide = last.x;
				std::swap(first, last);
				for (int k = 0; k < _body.layout.getLayerListSize(); k++)
					for (const int i : _body.layout.getIsoLevel(float(k))->builtTiles())
					{
						const sf::Vector2i t(i % wide + 1, i / wide + 1);
						first = sf::Vector2i(std::min(first.x, t.x), std::min(first.y, t.y));
						last = sf::Vector2i(std::max(last.x, t.x), std::max(last.y, t.y));
					}
				if (last.x < first.x || last.y < first.y)
					return sf::FloatRect();
			}
			const float l = float(first.x) - 0.5f, t = float(first.y) - 0.5f, w = float(last.x) + 0.5f, h = float(last.y) + 0.5f;
			sf::Vector2f least(1e9f, 1e9f), most(-1e9f, -1e9f);
			for (const sf::Vector2f c : { sf::Vector2f(l, t), sf::Vector2f(w, t), sf::Vector2f(l, h), sf::Vector2f(w, h) })
			{
				const sf::Vector2f p = level.tileCentreWorld(c);
				least = sf::Vector2f(std::min(least.x, p.x), std::min(least.y, p.y));
				most = sf::Vector2f(std::max(most.x, p.x), std::max(most.y, p.y));
			}
			//(an asteroid's underside hangs below its deck 0)
			const float up = float(_body.layout.getLayerListSize() + 1) * exteriorView::deckHeight, down = _body.ground ? up : 0.f;
			return sf::FloatRect(least + shiftOf(_body, 0) - sf::Vector2f(cullMargin, cullMargin + up), most - least + sf::Vector2f(2.f * cullMargin, 2.f * cullMargin + up + down));
		}
		//beside another body turned as it is: whole tiles and decks for the drawing order, and the rest of the way
		besideVessel beside(const vessel& _of, vessel& _body) const
		{
			besideVessel b;
			b.other = &_body;
			const vec2 off = (corner(_body) - corner(_of)) / shipTuning::tileMetres;
			b.offset = sf::Vector2i(int(std::lround(off.x)), int(std::lround(off.y)));
			b.corner = vec2(b.offset.x, b.offset.y);
			const double higher = high(_body) - high(_of);
			b.deckOffset = int(std::lround(higher));
			b.nudge = onScreen(vec2(off.x - b.offset.x, off.y - b.offset.y) * shipTuning::tileMetres) +
				sf::Vector2f(0.f, float(double(b.deckOffset) - higher) * exteriorView::deckHeight);
			return b;
		}
	};

	void turnTo(vessel& _body, int _heading)
	{
		if (_body.layout.getHeading() != _heading)
		{
			//(its own view of itself stays on its middle)
			const int deck = _body.layout.getCurrentLevel();
			const sf::Vector2f before = middleOf(_body, deck);
			_body.layout.turnTo(_heading);
			_body.camera.move(middleOf(_body, deck) - before);
			_body.lineArtRevision = 0;
		}
		if (_body.art && _body.layout.getRevision() != _body.lineArtRevision)
		{
			lineArt::update(_body.layout, *_body.art);
			_body.lineArtRevision = _body.layout.getRevision();
		}
	}
}

namespace surroundings
{
	scene around(world& _world, vessel& _here, int _shown, bool _whole, bool _roofs, bool _uncut, const sf::View& _view, double _lag, bool _smooth, float _past)
	{
		scene s;
		s.together = _world.beside(_here);
		for (const besideVessel& b : s.together)
			turnTo(*b.other, b.heading);
		//(high over a planet nothing of its ground is drawn as it is: planetView.h)
		if (_here.region < 0 || (_here.aloft() && shipView::inSpace(_world, _here)))
			return s;
		const placing place{ _world, _here, _shown, _lag };
		const bool flying = shipView::turns(_here);
		//(what is drawn on the grid of a ship on the move is made again as it moves, so only what may hide some of it is; and
		//it flies over all of a planet's ground)
		const bool joins = _here.layout.getHeading() == 0 && _past == 0.f && (!flying || shipView::inSpace(_world, _here));
		const sf::FloatRect mine = place.boxOf(_here), screen(_view.getCenter() - _view.getSize() * 0.5f, _view.getSize());
		std::vector<vessel*> square;     //those at heading 0 that don't go on its grid
		auto pastOf = [&](vessel& _v) {
			return !_smooth ? 0.f : &_v == &_here ? _past : float(shipView::pastHeading(_v, _v.layout.getHeading(), _lag));
		};
		auto addGroup = [&](const std::vector<vessel*>& _bodies, bool _over) {
			//seen from a deck level with the shown one, on a body that has it (the whole stack: from any)
			vessel* first = nullptr;
			int deck = 0;
			bool overLand = false;
			for (vessel* b : _bodies)
			{
				const int level = int(std::lround(place.below(*b, 0))), decks = b->layout.getLayerListSize();
				//(from inside a ship in the air too, a planet's ground is all seen: it is cut at the shown deck once landed)
				overLand = flying && b->ground && b->ground->width() > 64;
				if (!_whole && !overLand && (level < 0 || level >= decks))
					continue;
				first = b;
				deck = std::clamp(level, 0, decks - 1);
				//a planet's ground, all of it seen: from the deck a ship lands at, however high this one flies now (another deck
				//has the whole of it made and lit anew: a jerk at every deck on the way down)
				if (overLand || (_whole && b->ground && b->ground->width() > 64))
					deck = std::clamp((_here.parking ? _here.parkDeck : 0) + _shown - b->deckOffset, 0, decks - 1);
				break;
			}
			if (!first)
				return;
			std::vector<besideVessel> others;
			for (vessel* b : _bodies)
				if (b != first)
					others.push_back(place.beside(*first, *b));
			group g;
			g.bodies = _bodies;
			g.over = _over;
			g.first = first;
			g.deck = deck;
			g.past = _bodies.size() == 1 && shipView::turns(*first) ? pastOf(*first) : 0.f;
			g.whole = _whole;
			g.roofs = _roofs;
			g.uncut = _uncut || overLand;
			g.shift = rounded(place.shiftOf(*first, deck));
			//(toDraw leaves the colours of the deck it is seen from as they are)
			isometricLevel& level = *first->layout.getIsoLevel(float(deck));
			for (const int i : level.builtTiles())
				level.levelTiles[size_t(i)].forEachObject([](tileObject* _o) { _o->setColor(sf::Color::White); });
			g.decks = exteriorView::toDraw(*first, deck, exteriorView::stackOf(*first, deck, others, _whole, _roofs), _whole, g.uncut);
			for (lighting::deck& d : g.decks)
				d.builtOnly = true;
			s.apart.push_back(std::move(g));
		};
		//over a world: each ship in the air throws its shadow on what is below
		const vessel* site = _world.surfaceOf(_here.region);
		if (site && site->ground && site->ground->width() > 64)
		{
			s.overGround = true;
			s.floorOverGround = float(place.high(_here) + _shown - place.high(*site));
		}
		auto castersOver = [&](vessel& _first, int _deck, sf::Vector2f _shift) {
			std::vector<lighting::shadowCaster> casters;
			for (int i = 0; s.overGround && i < _world.count(); i++)
			{
				vessel& v = _world.at(i);
				if (v.region != _here.region || (v.aloft() && &v != &_here) || !shipView::turns(v) || v.layout.getLayerListSize() == 0)
					continue;
				lighting::shadowCaster c;
				c.of = &v.layout;
				for (int k = 0; k < v.layout.getLayerListSize(); k++)
					c.decks.push_back(v.layout.getIsoLevel(float(k)));
				c.revision = v.layout.getRevision();
				const double floor = place.high(_first) + _deck, ground = _world.groundUnder(v);
				c.height = float(place.high(v) - floor) * exteriorView::deckHeight;
				c.under = float(ground - floor) * exteriorView::deckHeight;
				c.toFloor = place.shiftOf(v, 0) - _shift + sf::Vector2f(0.f, c.height);
				c.turned.by = pastOf(v);
				c.turned.about = middleOf(v, 0);
				//(at rest nothing throws one yet: it goes as the ship comes down)
				c.strength = float(std::clamp((place.high(v) - ground) / 0.6, 0.0, 1.0));
				casters.push_back(c);
			}
			return casters;
		};
		std::vector<vessel*> turned;
		for (int i = 0; i < _world.count(); i++)
		{
			vessel& v = _world.at(i);
			if (&v == &_here || v.region != _here.region || v.aloft() || v.layout.getLayerListSize() == 0)
				continue;
			const bool moves = shipView::turns(v);
			//(at rest beside one at rest: there already)
			if ((!flying && !moves) || !place.boxOf(v).intersects(screen))
				continue;
			turnTo(v, moves ? shipView::headingFor(v.flight.heading, v.layout.getHeading()) : v.onGrid ? v.gridTurn : 0);
			if (v.layout.getHeading() != 0 || (moves && pastOf(v) != 0.f))
				turned.push_back(&v);
			else if (joins && (!flying || place.boxOf(v).intersects(mine)))
				s.together.push_back(place.beside(_here, v));
			else
				square.push_back(&v);
		}
		if (!square.empty())
			addGroup(square, false);
		for (vessel* v : turned)
			addGroup({ v }, !flying || onScreen(place.at(*v) - place.at(_here)).y > 0.f);
		s.casters = castersOver(_here, _shown, sf::Vector2f());
		for (group& g : s.apart)
		{
			g.casters = castersOver(*g.first, g.deck, g.shift);
			g.floorOverGround = s.overGround ? float(place.high(*g.first) + g.deck - place.high(*site)) : 0.f;
		}
		return s;
	}

	bool keepTurning(lighting::renderer& _renderer, vessel& _body, int _shown, bool _whole, bool _roofs, bool _uncut, float _past)
	{
		if (!_body.art || _body.ground)
			return false;
		const sf::Vector2<double> m = _body.flight.centreOnGrid();
		const sf::Vector2f about{ float(m.x), float(m.y) };
		//all that its look hangs on besides the heading. (the colours: what the power's shading has made of them, roughly)
		lighting::renderer::turnPictures what;
		what.of = &_body.layout;
		std::uint64_t look = 1469598103934665603ull;
		auto add = [&](std::uint64_t _v) { look = (look ^ _v) * 1099511628211ull; };
		add(_body.layout.getRevision());
		add(std::uint64_t(_shown) * 8 + (_whole ? 4 : 0) + (_roofs ? 2 : 0) + (_uncut ? 1 : 0));
		add(std::uint64_t(std::lround(about.x * 4096.f)) * 65536 + std::uint64_t(std::lround(about.y * 4096.f)));
		const isometricLevel& shown = *_body.layout.getIsoLevel(float(_shown));
		const int wide = int(shown.getSizeW());
		for (int k = 0; k < _body.layout.getLayerListSize(); k++)
			for (const int i : _body.layout.getIsoLevel(float(k))->builtTiles())
			{
				const float x = float(i % wide + 1) - about.x, y = float(i / wide + 1) - about.y;
				what.radius = std::max(what.radius, (std::sqrt(x * x + y * y) + 0.75f) * 45.255f);
			}
		what.up = float(_body.layout.getLayerListSize()) * exteriorView::deckHeight;
		for (const int i : shown.builtTiles())
			shown.levelTiles[size_t(i)].forEachObject([&](tileObject* _o) { add(std::uint64_t(_o->getColor().r / 32) * 64 + _o->getColor().g / 32 * 8 + _o->getColor().b / 32); });
		what.look = look;
		if (!lighting::renderer::fits(what))
			return false;
		const int now = _body.layout.getHeading();
		const int first = now + int(std::floor(_past / 0.785398163f));
		bool all = true, turned = false;
		auto make = [&](int _heading) {
			if (_renderer.hasPicture(what, _heading))
				return false;
			if (_body.layout.turnTo(_heading))
			{
				turned = true;
				lineArt::update(_body.layout, *_body.art);
			}
			//(its own colours are put aside: those of the decks over and under it toDraw sees to)
			std::vector<lighting::deck> decks = exteriorView::toDraw(_body, _shown, exteriorView::stackOf(_body, _shown, {}, _whole, _roofs), _whole, _uncut);
			for (lighting::deck& d : decks)
				d.builtOnly = true;
			all = _renderer.keepPicture(what, decks, _body.layout.getIsoLevel(float(_shown))->tileCentreWorld(about)) && all;
			return true;
		};
		const bool one = make(first), two = make(first + 1);
		//(the next ones while there is time, the way it turns first)
		if (!one && !two)
		{
			const int way = _body.flight.spin < 0.0 ? -1 : 1;
			make(way < 0 ? first - 1 : first + 2);
		}
		if (turned)
		{
			_body.layout.turnTo(now);
			lineArt::update(_body.layout, *_body.art);
			if (_roofs)
				_body.roofs.update(_body.layout, *_body.art, false);
		}
		_renderer.turnMiddle = _body.layout.getIsoLevel(float(_shown))->tileCentreWorld(about);
		return all && _renderer.hasPicture(what, first) && _renderer.hasPicture(what, first + 1);
	}

	bool anyWithin(world& _world, const vessel& _here, double _metres)
	{
		if (_here.region < 0)
			return false;
		if (!shipView::inSpace(_world, _here))
			return true;
		if (_here.aloft())
			return false;
		for (int i = 0; i < _world.count(); i++)
		{
			const vessel& v = _world.at(i);
			const vec2 d = v.flight.position - _here.flight.position;
			if (&v != &_here && v.region == _here.region && !v.aloft() && d.x * d.x + d.y * d.y < _metres * _metres)
				return true;
		}
		return false;
	}

	void painter::draw(sf::RenderWindow& _window, const scene& _scene, bool _over, const lighting::renderer& _like, float _dt, bool _paused)
	{
		const sf::View view = _window.getView();
		for (size_t i = 0; i < _scene.apart.size(); i++)
		{
			const group& g = _scene.apart[i];
			if (g.over != _over)
				continue;
			sf::View theirs = view;
			theirs.move(-g.shift);
			_window.setView(theirs);
			for (vessel* b : g.bodies)
				if (b->ground)
					b->groundMesh.setFade({}, 0.f);
			bool lit = false;
			if (i < mostLit)
			{
				while (lights.size() <= i)
					lights.push_back(std::make_unique<lighting::renderer>());
				lighting::renderer& own = *lights[i];
				own.options = _like.options;
				own.sun = _like.sun;
				own.air = _like.air;
				own.gameSeconds = _like.gameSeconds;
				own.outside = _like.outside;
				own.outsideShare = _like.outsideShare;
				own.overBackdrop = true;
				own.turn = lighting::swing();
				if (g.past != 0.f)
				{
					const sf::Vector2<double> m = g.first->flight.centreOnGrid();
					const sf::Vector2f about{ float(m.x), float(m.y) };
					if (keepTurning(own, *g.first, g.deck, g.whole, g.roofs, g.uncut, g.past))
						own.turn = { g.past, g.first->layout.getIsoLevel(float(g.deck))->tileCentreWorld(about) };
				}
				own.casters = g.casters;
				own.overGround = _scene.overGround;
				own.floorOverGround = g.floorOverGround;
				lit = own.draw(_window, g.decks, _dt, _paused, false);
			}
			if (!lit)
			{
				std::vector<gridDeck> plain;
				for (const lighting::deck& d : g.decks)
					plain.push_back({ d.level, d.offset, d.moved, d.builtOnly, nullptr, d.ground, d.grid, d.lift });
				drawDecksTogether(_window, plain);
			}
		}
		_window.setView(view);
	}
}
