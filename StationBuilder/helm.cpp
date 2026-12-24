#include "helm.h"
#include "player.h"
#include "shipView.h"
#include "tileCatalogue.h"
#include "controllerGlyphs.h"
#include "padMenu.h"
#include "uiTheme.h"
#include "world.h"
#include <SFML/Window/Keyboard.hpp>
#include <imgui.h>
#include <cmath>

namespace
{
	const double dockWithin = 150.0;   //m: a dock this near is offered at the helm

	bool anyKey(const manualControls& _k) { return _k.thrust != 0.0 || _k.back != 0.0 || _k.turn != 0.0 || _k.slide != 0.0; }
	bool atRest(world& _world, const vessel& _ship)
	{
		const dockLink* link = _world.linkOf(_ship);
		return _ship.onGrid || (link && link->docked);
	}
	//the nearest dock it can go to within reach. false if there is none
	bool nearestDock(world& _world, vessel& _ship, world::dockChoice& _found)
	{
		double least = dockWithin;
		for (const world::dockChoice& c : _world.dockChoices(_ship))
		{
			if (!c.usable)
				continue;
			const vessel& host = *c.dock.owner;
			const vec2 at = host.flight.position + host.flight.directionToArea(host.flight.localOfTile(c.dock.tile));
			const double d = std::hypot(at.x - _ship.flight.position.x, at.y - _ship.flight.position.y);
			if (d < least)
			{
				least = d;
				_found = c;
			}
		}
		return least < dockWithin;
	}
}

const tileObject* helmControl::consoleNear(world& _world, const player& _player)
{
	if (!_player.placed || _player.vessel < 0 || _player.vessel >= _world.count())
		return nullptr;
	vessel& v = _world.at(_player.vessel);
	if (!v.ship || !v.owned || _player.deck < 0 || _player.deck >= v.layout.getLayerListSize())
		return nullptr;
	const isometricLevel& level = *v.layout.getIsoLevel(float(_player.deck));
	const tileObject* found = nullptr;
	for (int y = -1; y <= 1; y++)
		for (int x = -1; x <= 1; x++)
		{
			const sf::Vector2i at = _player.tile() + sf::Vector2i(x, y);
			if (!level.isInLevel(at) || !level.inArea(at))
				continue;
			level.levelTiles[size_t(level.coords2TileIndex(at.x, at.y))].forEachObject([&](tileObject* _o) {
				if (const tileObject& whole = _o->machine(); whole.type && whole.type->helm)
					found = &whole;
			});
		}
	return found;
}

bool helmControl::take(world& _world, const player& _player, std::string* _whyNot)
{
	if (!consoleNear(_world, _player))
	{
		if (_whyNot)
			*_whyNot = "stand next to a ship's flight console";
		return false;
	}
	ship = _player.vessel;
	waitForE = true;
	tapped = manualControls();
	tappedAt = -1.0;
	pressed = 0;
	note.clear();
	return true;
}

void helmControl::letGo(world& _world)
{
	if (ship >= 0 && ship < _world.count() && _world.at(ship).flight.manual)
		_world.at(ship).flight.stopHere();
	forget();
}

manualControls helmControl::keysDown()
{
	auto down = [](sf::Keyboard::Key _key) { return sf::Keyboard::isKeyPressed(_key) ? 1.0 : 0.0; };
	manualControls c;
	c.thrust = down(sf::Keyboard::W);
	c.back = down(sf::Keyboard::S);
	c.turn = down(sf::Keyboard::D) - down(sf::Keyboard::A);
	c.slide = down(sf::Keyboard::E) - down(sf::Keyboard::Q);
	return c;
}

bool helmControl::update(world& _world, const player& _player, const manualControls& _keys)
{
	if (!held())
		return false;
	if (ship >= _world.count() || _player.vessel != ship || !consoleNear(_world, _player))
	{
		letGo(_world);
		return false;
	}
	vessel& v = _world.at(ship);
	flightSystem& f = v.flight;
	manualControls keys = _keys;
	if (waitForE)
	{
		waitForE = keys.slide > 0.0;
		keys.slide = std::min(keys.slide, 0.0);
	}
	if (anyKey(keys) && !f.manual)
	{
		if (v.aloft())
			note = v.orbiting() ? "in orbit: land first, or travel on from the sector map" : "the autopilot has it until it is there";
		else if (v.region < 0)
			note = "nothing to steer by between regions";
		else if (atRest(_world, v))
			note = v.onGrid ? "it is parked: leave first" : "it is docked: undock first";
		else
		{
			//(whatever the autopilot was doing is off: a trip, docking, parking)
			_world.cancelTravel(v);
			f.stopHere();
			f.setManual(true);
			note.clear();
		}
	}
	if (f.manual)
	{
		//(the ship moves ten times a second: a key pressed and let go of between two moves counts in the next)
		if (_world.gameSeconds() != tappedAt)
		{
			tappedAt = _world.gameSeconds();
			tapped = manualControls();
			pressed = anyKey(keys) ? pressed + 1 : 0;
		}
		auto keep = [](double& _kept, double _now) { if (_now != 0.0) _kept = _now; };
		keep(tapped.thrust, keys.thrust);
		keep(tapped.back, keys.back);
		keep(tapped.turn, keys.turn);
		keep(tapped.slide, keys.slide);
		f.controls = tapped;
		f.controls.eighths = true;
		//what doesn't answer, and why
		const flightStatus& st = f.status();
		if (pressed == 0)
			trouble.clear();
		else if (pressed >= 4 && st.helmPowered)
		{
			if (keys.turn != 0.0 && st.gyroTorque <= 0.0)
				trouble = "it can't turn: no working gyroscope";
			else if (keys.turn != 0.0 && !f.turnsUnderPower())
				trouble = "it can't turn: the gyroscope has no power";
			else if ((keys.back != 0.0 || keys.slide != 0.0) && st.thrusterThrust <= 0.0)
				trouble = "no working manoeuvring thrusters";
			else if ((keys.back != 0.0 || keys.slide != 0.0) && st.thrusterUse <= 0.0)
				trouble = "the manoeuvring thrusters get no propellant or no power";
			else if (keys.thrust != 0.0 && st.mainThrust <= 0.0)
				trouble = "no working engine";
			else if (keys.thrust != 0.0 && st.throttle <= 0.0)
				trouble = "the engines get no propellant or no power";
			else
				trouble.clear();
		}
	}
	return true;
}

void helmControl::leaveDock(world& _world)
{
	if (!held() || ship >= _world.count())
		return;
	vessel& v = _world.at(ship);
	note.clear();
	if (v.onGrid)
		_world.leaveGrid(v);
	else
		_world.undock(v);
}

void helmControl::dockAtNearest(world& _world)
{
	if (!held() || ship >= _world.count())
		return;
	vessel& v = _world.at(ship);
	world::dockChoice c;
	note.clear();
	if (!nearestDock(_world, v, c))
		note = "no dock near enough that it fits";
	else
	{
		_world.cancelTravel(v);
		_world.startDocking(v, c.dock, &note);
	}
}

void helmControl::goToOrbit(world& _world)
{
	if (!held() || ship >= _world.count())
		return;
	vessel& v = _world.at(ship);
	note.clear();
	_world.goToOrbit(v, &note);
}

void helmControl::parkHere(world& _world)
{
	if (!held() || ship >= _world.count())
		return;
	vessel& v = _world.at(ship);
	note.clear();
	_world.cancelTravel(v);
	_world.parkHere(v, &note);
}

bool helmControl::drawPanel(world& _world, const player& _player, bool _free, float _scale, ImFont* _font)
{
	const bool offer = !held() && _free && consoleNear(_world, _player) != nullptr;
	if (!held() && !offer)
		return false;
	const float s = _scale;
	bool taken = false;
	if (_font)
		ImGui::PushFont(_font);
	const ImVec2 display = ImGui::GetIO().DisplaySize;
	ImGui::SetNextWindowPos(ImVec2(display.x * 0.5f, display.y - 8.f * s), ImGuiCond_Always, ImVec2(0.5f, 1.f));
	ImGui::PushStyleColor(ImGuiCol_WindowBg, uiTheme::panel());
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.f * s, 6.f * s));
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(12.f * s, 4.f * s));
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.f * s, 2.f * s));
	ImGui::Begin("helm", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
		ImGuiWindowFlags_NoFocusOnAppearing | padMenu::windowFlags() | ImGuiWindowFlags_AlwaysAutoResize);
	if (offer)
		taken = padGlyphs::shown() ? padGlyphs::button("take", "Take the helm [a]") : ImGui::Button("Take the helm (E)");
	else
	{
		vessel& v = _world.at(ship);
		const flightStatus& st = v.flight.status();
		const bool resting = atRest(_world, v);
		ImGui::AlignTextToFramePadding();
		ImGui::TextColored(uiTheme::bright(), "AT THE HELM");
		if (resting)
		{
			ImGui::SameLine();
			const dockLink* link = _world.linkOf(v);
			ImGui::Text("%s", v.onGrid ? _world.surfaceOf(v.region) ? "landed" : "parked" : ("docked at " + link->host->name).c_str());
			ImGui::SameLine();
			if (ImGui::Button(v.onGrid ? _world.surfaceOf(v.region) ? "Lift off" : "Leave" : "Undock"))
				leaveDock(_world);
			if (v.onGrid && _world.planetIn(v.region))
			{
				ImGui::SameLine();
				if (ImGui::Button("Go to orbit"))
					goToOrbit(_world);
			}
		}
		else if (v.aloft())
		{
			if (v.orbiting())
			{
				ImGui::SameLine();
				if (ImGui::Button("Land"))
					parkHere(_world);
			}
		}
		else if (v.region >= 0)
		{
			world::dockChoice c;
			if (nearestDock(_world, v, c))
			{
				ImGui::SameLine();
				if (ImGui::Button(("Dock at " + c.dock.owner->name).c_str()))
					dockAtNearest(_world);
			}
			ImGui::SameLine();
			if (ImGui::Button(_world.surfaceOf(v.region) ? "Land here" : "Park here"))
				parkHere(_world);
			if (_world.planetIn(v.region) && v.orbit.phase == orbitPhase::none)
			{
				ImGui::SameLine();
				if (ImGui::Button("Go to orbit"))
					goToOrbit(_world);
			}
		}
		ImGui::SameLine();
		const bool go = ImGui::Button("Let go");
		if (!st.helmPowered)
			ImGui::TextColored(uiTheme::warning, "the flight console has no power");
		else if (!note.empty() || (v.flight.manual && !trouble.empty()))
			ImGui::TextColored(uiTheme::warning, "%s", (note.empty() ? trouble : note).c_str());
		if (go)
			letGo(_world);
	}
	ImGui::End();
	ImGui::PopStyleVar(3);
	ImGui::PopStyleColor();
	if (_font)
		ImGui::PopFont();
	return taken;
}
