#include "shipView.h"
#include "world.h"
#include "planetView.h"
#include "turning.h"
#include "padMenu.h"
#include "uiTheme.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>

namespace
{
	const float trailSeconds = 0.16f;      //a trail is as long as its star goes in this time
	const float longestTrail = 90.f, longestStreak = 300.f;   //screen px
	const float dragShare = 0.3f;          //of a layer's depth it moves by as the view is dragged

	float wrapped(float _value, float _size)
	{
		const float m = std::fmod(_value, _size);
		return m < 0.f ? m + _size : m;
	}
	std::string minutes(double _seconds)
	{
		const int s = int(std::ceil(std::max(_seconds, 0.0)));
		char text[32];
		std::snprintf(text, sizeof(text), "%d:%02d left", s / 60, s % 60);
		return text;
	}
}

namespace shipView
{
	int headingFor(double _heading, int _now)
	{
		const double eighth = 3.14159265358979 / 4.0, past = 0.07;   //rad: 4 degrees
		const double off = std::remainder(_heading - double(_now) * eighth, 8.0 * eighth);
		if (std::abs(off) <= eighth * 0.5 + past)
			return turning::wrap(_now);
		return turning::wrap(int(std::lround(_heading / eighth)));
	}

	bool turns(const vessel& _body)
	{
		//(between regions the world holds it as a docked ship is held, but it is under way)
		return _body.ship && !_body.ground && (_body.region < 0 || _body.aloft() || (!_body.onGrid && !_body.flight.docked));
	}

	namespace
	{
		bool nearlySquare(const vessel& _body, double _past) { return std::abs(_body.flight.spin) < 0.01 && std::abs(_past) < 0.035; }
		double truly(const vessel& _body, int _heading, double _lag)
		{
			const double eighth = 3.14159265358979 / 4.0;
			return turns(_body) ? std::remainder(_body.flight.heading - _body.flight.spin * _lag - double(_heading) * eighth, 8.0 * eighth) : 0.0;
		}
	}

	double pastHeading(const vessel& _body, int _heading, double _lag)
	{
		const double by = truly(_body, _heading, _lag);
		return nearlySquare(_body, by) ? 0.0 : by;
	}

	double attitude::past(const vessel& _body, double _lag) const
	{
		const double by = truly(_body, heading, _lag) * (1.0 - settled * settled * (3.0 - 2.0 * settled));
		return std::abs(by) < 0.0005 ? 0.0 : by;
	}

	void attitude::update(const vessel& _body, bool _hold, float _seconds, bool _first, bool _near)
	{
		const double eighth = 3.14159265358979 / 4.0;
		if (!turns(_body))
			heading = _body.onGrid ? _body.gridTurn : 0;   //(parked as it came in; docked, square)
		else if (_first || !_hold)
			heading = headingFor(_body.flight.heading, _first ? int(std::lround(_body.flight.heading / eighth)) : heading);
		if (_first)
			settled = 1.0;
		settled = std::clamp(settled + (nearlySquare(_body, truly(_body, heading, 0.0)) ? 1.0 : -1.0) * double(_seconds) / 0.4, 0.0, 1.0);
		if (!turns(_body))
		{
			lean = 0.0;
			return;
		}
		const double wanted = _near ? 0.0 : std::remainder(double(heading) * eighth - _body.flight.heading, 8.0 * eighth);
		lean = _first ? wanted : lean + std::remainder(wanted - lean, 8.0 * eighth) * (1.0 - std::exp(-double(_seconds) / (_near ? 1.2 : 2.5)));
	}

	motion motionOf(const vessel& _body, double _lean)
	{
		motion m;
		const flightSystem& f = _body.flight;
		const vec2 space = f.velocity;   //m/s in the region's frame (between regions: as if in one)
		m.transit = _body.region < 0;
		m.rush = float(std::clamp((std::sqrt(space.x * space.x + space.y * space.y) - shipTuning::defaultMaxSpeed) /
			(travelTuning::cruise - shipTuning::defaultMaxSpeed), 0.0, 1.0));
		const double c = std::cos(_lean), s = std::sin(_lean);
		vec2 local(space.x * c - space.y * s, space.x * s + space.y * c);
		local /= shipTuning::tileMetres;
		m.way = sf::Vector2f(float((local.x - local.y) * 32.0), float((local.x + local.y) * 16.0));
		return m;
	}

	bool inSpace(const world& _world, const vessel& _body)
	{
		if (_body.region < 0)
			return true;
		//(from orbit, until the ground itself shows)
		if (_body.aloft())
			return !planetView::groundShows(_body, 0.0);
		//(a small test patch of terrain isn't a planet)
		const vessel* site = _world.surfaceOf(_body.region);
		return !site || site->ground->width() <= 64;
	}

	starfield::starfield()
	{
		std::mt19937 random(2207);
		auto uniform = [&](float _a, float _b) { return std::uniform_real_distribution<float>(_a, _b)(random); };
		struct kind { float depth; int count; float size0, size1, bright0, bright1; };
		for (const kind& k : { kind{ 0.05f, 520, 1.f, 1.3f, 60.f, 130.f }, kind{ 0.14f, 220, 1.f, 1.7f, 85.f, 165.f }, kind{ 0.34f, 80, 1.3f, 2.1f, 110.f, 200.f } })
		{
			layer l;
			l.depth = k.depth;
			for (int i = 0; i < k.count; i++)
			{
				star s;
				s.at = sf::Vector2f(uniform(0.f, cell), uniform(0.f, cell));
				s.size = uniform(k.size0, k.size1);
				//mostly white, a few cool, a few warm
				const float tint = uniform(0.f, 1.f);
				const sf::Color c = tint < 0.2f ? sf::Color(170, 200, 255) : tint > 0.86f ? sf::Color(255, 205, 150) : sf::Color(235, 238, 245);
				s.colour = sf::Color(c.r, c.g, c.b, sf::Uint8(uniform(k.bright0, k.bright1)));
				l.stars.push_back(s);
			}
			list.push_back(l);
		}
	}

	void starfield::update(const motion& _motion, float _dt, const sf::View& _view, sf::Vector2u _window)
	{
		//as big as the ship is drawn, within reason
		const float scale = std::clamp(float(_window.x) / std::max(_view.getSize().x, 1.f), 0.35f, 1.5f);
		speed = _motion.way * scale;
		rush = _motion.rush;
		//dragging the view moves the near ones a little (a jump to somewhere else doesn't)
		sf::Vector2f dragged;
		if (centreKnown)
			dragged = (_view.getCenter() - lastCentre) * scale;
		if (std::abs(dragged.x) + std::abs(dragged.y) > 400.f)
			dragged = sf::Vector2f();
		lastCentre = _view.getCenter();
		centreKnown = true;
		for (layer& l : list)
		{
			const sf::Vector2f by = (speed * _dt + dragged * dragShare) * l.depth;
			l.moved = sf::Vector2f(wrapped(l.moved.x - by.x, cell), wrapped(l.moved.y - by.y, cell));
		}
	}

	sf::Vector2f starfield::trail(const layer& _layer) const
	{
		sf::Vector2f t = speed * (_layer.depth * trailSeconds * (1.f + 1.5f * rush));
		const float length = std::sqrt(t.x * t.x + t.y * t.y), most = longestTrail + (longestStreak - longestTrail) * rush;
		return length > most ? t * (most / length) : t;
	}

	void starfield::draw(sf::RenderWindow& _window) const
	{
		const sf::View before = _window.getView();
		const sf::Vector2f size(_window.getSize());
		_window.setView(sf::View(sf::FloatRect(0.f, 0.f, size.x, size.y)));
		sf::VertexArray shapes(sf::Triangles);
		auto quad = [&](sf::Vector2f _a, sf::Vector2f _b, sf::Vector2f _c, sf::Vector2f _d, sf::Color _near, sf::Color _far) {
			//_a and _b at the star, _c and _d at the trail's end
			for (const sf::Vertex& v : { sf::Vertex(_a, _near), sf::Vertex(_b, _near), sf::Vertex(_c, _far), sf::Vertex(_a, _near), sf::Vertex(_c, _far), sf::Vertex(_d, _far) })
				shapes.append(v);
		};
		for (const layer& l : list)
		{
			const sf::Vector2f t = trail(l);
			const float length = std::sqrt(t.x * t.x + t.y * t.y);
			const sf::Vector2f side = length > 0.f ? sf::Vector2f(-t.y, t.x) / length : sf::Vector2f();
			const float margin = length + 4.f;
			for (const star& s : l.stars)
			{
				const float x0 = wrapped(s.at.x + l.moved.x + margin, cell) - margin, y0 = wrapped(s.at.y + l.moved.y + margin, cell) - margin;
				for (float y = y0; y < size.y + margin; y += cell)
					for (float x = x0; x < size.x + margin; x += cell)
					{
						const float h = s.size * 0.5f;
						quad({ x - h, y - h }, { x + h, y - h }, { x + h, y + h }, { x - h, y + h }, s.colour, s.colour);
						if (length > s.size)
						{
							const sf::Color gone(s.colour.r, s.colour.g, s.colour.b, 0);
							const sf::Vector2f at(x, y), w = side * h;
							quad(at + w, at - w, at + t - w, at + t + w, s.colour, gone);
						}
					}
			}
		}
		_window.draw(shapes);
		_window.setView(before);
	}

	flightNote noteOf(world& _world, vessel& _ship)
	{
		flightNote n;
		if (!_ship.ship)
			return n;
		const flightSystem& f = _ship.flight;
		const travelPlan& t = _ship.travel;
		if (_ship.region < 0)
		{
			n.show = true;
			n.order = "in transit to " + _world.regionAt(std::max(t.to, 0)).name;
			n.doing = minutes(t.secondsLeft);
			return n;
		}
		if (_ship.aloft())
		{
			const orbitPlan& o = _ship.orbit;
			const std::string planet = _world.regionAt(_ship.region).name;
			n.show = true;
			if (t.phase == 1)
				n.order = "up to orbit, for " + _world.regionAt(t.to).name;
			else if (o.phase == orbitPhase::orbit)
				n.order = "in orbit round " + planet;
			else
				n.order = o.phase == orbitPhase::up ? "going up to orbit" : "coming down to " + planet;
			n.doing = planetView::altitude(o.phase == orbitPhase::orbit ? 0.0 : o.down) + " up";
			return n;
		}
		if (_ship.onGrid || f.docked)
			return n;
		n.show = true;
		n.canStop = true;
		n.doing = f.status().state;
		auto left = [&](vec2 _to) { return std::sqrt((_to.x - f.position.x) * (_to.x - f.position.x) + (_to.y - f.position.y) * (_to.y - f.position.y)); };
		if (f.manual)
		{
			n.order = "flown by hand";
			return n;
		}
		switch (f.order)
		{
		case flightOrder::goTo:
			n.order = t.phase == 1 ? "to the edge, for " + _world.regionAt(t.to).name : "on its way";
			n.metresLeft = left(f.target);
			break;
		case flightOrder::dock:
		{
			const dockLink* link = _world.linkOf(_ship);
			n.order = link ? "docking at " + link->host->name : _world.surfaceOf(_ship.region) ? "landing" : "parking";
			n.metresLeft = left(f.berth);
			break;
		}
		case flightOrder::stop:
			n.order = "stopping";
			break;
		case flightOrder::hold:
			n.order = _ship.orbit.phase == orbitPhase::lift ? t.phase == 1 ? "lifting off, for " + _world.regionAt(t.to).name : "lifting off, to orbit" : "holding here";
			if (!_ship.orbit.note.empty())
				n.doing = "can't land: " + _ship.orbit.note;
			break;
		case flightOrder::none:
			n.order = "drifting";
			break;
		}
		return n;
	}

	void stop(world& _world, vessel& _ship)
	{
		if (_ship.region < 0 || _ship.onGrid || _ship.flight.docked)
			return;
		_world.cancelTravel(_ship);
		_ship.flight.stopHere();   //(another order: docking or parking is dropped by the next tick)
	}

	bool drawStrip(world& _world, vessel& _ship, float _scale, ImFont* _font, ImVec2 _clearOf)
	{
		const flightNote n = noteOf(_world, _ship);
		if (!n.show)
			return false;
		const float s = _scale;
		bool map = false;
		if (_font)
			ImGui::PushFont(_font);
		static float wide = 0.f;   //(as it was last drawn)
		const float middle = ImGui::GetIO().DisplaySize.x * 0.5f;
		const bool under = middle - wide * 0.5f < _clearOf.x + 8.f * s;
		ImGui::SetNextWindowPos(ImVec2(middle, under ? _clearOf.y + 4.f * s : 8.f * s), ImGuiCond_Always, ImVec2(0.5f, 0.f));
		ImGui::PushStyleColor(ImGuiCol_WindowBg, uiTheme::panel());
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.f * s, 6.f * s));
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(12.f * s, 4.f * s));
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.f * s, 2.f * s));
		ImGui::Begin("flightStrip", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
			ImGuiWindowFlags_NoFocusOnAppearing | padMenu::windowFlags() | ImGuiWindowFlags_AlwaysAutoResize);
		ImGui::AlignTextToFramePadding();
		ImGui::TextColored(uiTheme::bright(), "%s", n.order.c_str());
		if (n.metresLeft >= 0.0)
		{
			ImGui::SameLine();
			if (n.metresLeft >= 1000.0)
				ImGui::Text("%.2f km left", n.metresLeft / 1000.0);
			else
				ImGui::Text("%.0f m left", n.metresLeft);
		}
		if (_ship.region >= 0 && !_ship.aloft())
		{
			const vec2 v = _ship.flight.velocity;
			ImGui::SameLine();
			ImGui::Text("%.1f m/s", std::sqrt(v.x * v.x + v.y * v.y));
		}
		if (!n.doing.empty())
		{
			ImGui::SameLine();
			ImGui::TextDisabled("%s", n.doing.c_str());
		}
		if (n.canStop)
		{
			ImGui::SameLine();
			if (ImGui::Button("Stop"))
				stop(_world, _ship);
		}
		ImGui::SameLine();
		map = ImGui::Button("Nav map");
		wide = ImGui::GetWindowSize().x;
		ImGui::End();
		ImGui::PopStyleVar(3);
		ImGui::PopStyleColor();
		if (_font)
			ImGui::PopFont();
		return map;
	}
}
