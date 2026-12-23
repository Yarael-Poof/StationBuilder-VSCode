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
		//how many decks lower than the shown deck's floor a body's deck is
		double below(const vessel& _body, int _deck) const { return double(shown) + all.heightOf(here) - all.heightOf(_body) - double(_deck); }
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
			const double higher = all.heightOf(_body) - all.heightOf(_of);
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
	scene around(world& _world, vessel& _here, int _shown, bool _whole, bool _roofs, bool _uncut, const sf::View& _view, double _lag)
	{
		scene s;
		s.together = _world.beside(_here);
		if (_here.region < 0)
			return s;
		const placing place{ _world, _here, _shown, _lag };
		const bool flying = shipView::turns(_here);
		//(what is drawn on the grid of a ship on the move is made again as it moves, so only what may hide some of it is; and
		//it flies over all of a planet's ground)
		const bool joins = _here.layout.getHeading() == 0 && (!flying || shipView::inSpace(_world, _here));
		const sf::FloatRect mine = place.boxOf(_here), screen(_view.getCenter() - _view.getSize() * 0.5f, _view.getSize());
		std::vector<vessel*> square;     //those at heading 0 that don't go on its grid
		auto addGroup = [&](const std::vector<vessel*>& _bodies, bool _over) {
			//seen from a deck level with the shown one, on a body that has it (the whole stack: from any)
			vessel* first = nullptr;
			int deck = 0;
			for (vessel* b : _bodies)
			{
				const int level = int(std::lround(place.below(*b, 0))), decks = b->layout.getLayerListSize();
				if (!_whole && (level < 0 || level >= decks))
					continue;
				first = b;
				deck = std::clamp(level, 0, decks - 1);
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
			g.shift = rounded(place.shiftOf(*first, deck));
			//(toDraw leaves the colours of the deck it is seen from as they are)
			isometricLevel& level = *first->layout.getIsoLevel(float(deck));
			for (const int i : level.builtTiles())
				level.levelTiles[size_t(i)].forEachObject([](tileObject* _o) { _o->setColor(sf::Color::White); });
			g.decks = exteriorView::toDraw(*first, deck, exteriorView::stackOf(*first, deck, others, _whole, _roofs), _whole, _uncut);
			for (lighting::deck& d : g.decks)
				d.builtOnly = true;
			s.apart.push_back(std::move(g));
		};
		std::vector<vessel*> turned;
		for (int i = 0; i < _world.count(); i++)
		{
			vessel& v = _world.at(i);
			if (&v == &_here || v.region != _here.region || v.layout.getLayerListSize() == 0)
				continue;
			const bool moves = shipView::turns(v);
			//(at rest beside one at rest: there already)
			if ((!flying && !moves) || !place.boxOf(v).intersects(screen))
				continue;
			turnTo(v, moves ? shipView::headingFor(v.flight.heading, v.layout.getHeading()) : 0);
			if (v.layout.getHeading() != 0)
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
		return s;
	}

	bool anyWithin(world& _world, const vessel& _here, double _metres)
	{
		if (_here.region < 0)
			return false;
		if (!shipView::inSpace(_world, _here))
			return true;
		for (int i = 0; i < _world.count(); i++)
		{
			const vessel& v = _world.at(i);
			const vec2 d = v.flight.position - _here.flight.position;
			if (&v != &_here && v.region == _here.region && d.x * d.x + d.y * d.y < _metres * _metres)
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
				own.overBackdrop = true;
				lit = own.draw(_window, g.decks, _dt, _paused, false);
			}
			if (!lit)
			{
				std::vector<gridDeck> plain;
				for (const lighting::deck& d : g.decks)
					plain.push_back({ d.level, d.offset, d.moved, d.builtOnly, nullptr, d.ground });
				drawDecksTogether(_window, plain);
			}
		}
		_window.setView(view);
	}
}
