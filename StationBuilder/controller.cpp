#include "controller.h"
#include <SFML/Window/Joystick.hpp>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <xinput.h>
#endif

namespace
{
#ifdef _WIN32
	//XInput, found as the game starts (any Windows since 8 has it, and Proton), so there is nothing to link with or ship
	class xinputSource : public padSource
	{
	public:
		xinputSource()
		{
			for (const char* name : { "xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll" })
			{
				library = LoadLibraryA(name);
				if (library)
					getState = reinterpret_cast<getStateCall>(reinterpret_cast<void*>(GetProcAddress(library, "XInputGetState")));
				if (getState)
					break;
				if (library)
					FreeLibrary(library);
				library = nullptr;
			}
		}
		~xinputSource() override
		{
			if (library)
				FreeLibrary(library);
		}
		int slots() const override { return getState ? int(XUSER_MAX_COUNT) : 0; }
		bool read(int _slot, padState& _state) override
		{
			XINPUT_STATE is{};
			if (!getState || getState(DWORD(_slot), &is) != ERROR_SUCCESS)
				return false;
			const XINPUT_GAMEPAD& g = is.Gamepad;
			_state = padState();
			auto put = [&](padButton _button, WORD _bit) { _state.down[size_t(_button)] = (g.wButtons & _bit) != 0; };
			put(padButton::a, XINPUT_GAMEPAD_A);
			put(padButton::b, XINPUT_GAMEPAD_B);
			put(padButton::x, XINPUT_GAMEPAD_X);
			put(padButton::y, XINPUT_GAMEPAD_Y);
			put(padButton::lb, XINPUT_GAMEPAD_LEFT_SHOULDER);
			put(padButton::rb, XINPUT_GAMEPAD_RIGHT_SHOULDER);
			put(padButton::view, XINPUT_GAMEPAD_BACK);
			put(padButton::menu, XINPUT_GAMEPAD_START);
			put(padButton::leftStick, XINPUT_GAMEPAD_LEFT_THUMB);
			put(padButton::rightStick, XINPUT_GAMEPAD_RIGHT_THUMB);
			put(padButton::up, XINPUT_GAMEPAD_DPAD_UP);
			put(padButton::down, XINPUT_GAMEPAD_DPAD_DOWN);
			put(padButton::left, XINPUT_GAMEPAD_DPAD_LEFT);
			put(padButton::right, XINPUT_GAMEPAD_DPAD_RIGHT);
			//(up is + there)
			_state.leftX = float(g.sThumbLX) / 32767.f;
			_state.leftY = -float(g.sThumbLY) / 32767.f;
			_state.rightX = float(g.sThumbRX) / 32767.f;
			_state.rightY = -float(g.sThumbRY) / 32767.f;
			_state.leftTrigger = float(g.bLeftTrigger) / 255.f;
			_state.rightTrigger = float(g.bRightTrigger) / 255.f;
			return true;
		}

	private:
		using getStateCall = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
		HMODULE library = nullptr;
		getStateCall getState = nullptr;
	};
#else
	//SFML's (kept up to date by the window's events), as Linux numbers an Xbox controller's buttons and axes
	class sfmlSource : public padSource
	{
	public:
		int slots() const override { return int(sf::Joystick::Count); }
		bool read(int _slot, padState& _state) override
		{
			const unsigned id = unsigned(_slot);
			if (!sf::Joystick::isConnected(id))
				return false;
			_state = padState();
			const padButton order[] = { padButton::a, padButton::b, padButton::x, padButton::y, padButton::lb, padButton::rb,
				padButton::view, padButton::menu, padButton::count, padButton::leftStick, padButton::rightStick };
			for (unsigned i = 0; i < std::size(order); i++)
				if (order[i] != padButton::count)
					_state.down[size_t(order[i])] = sf::Joystick::isButtonPressed(id, i);
			auto axis = [&](sf::Joystick::Axis _axis) { return sf::Joystick::getAxisPosition(id, _axis) / 100.f; };
			_state.leftX = axis(sf::Joystick::X);
			_state.leftY = axis(sf::Joystick::Y);
			_state.rightX = axis(sf::Joystick::U);
			_state.rightY = axis(sf::Joystick::V);
			//(-1 at rest)
			_state.leftTrigger = (axis(sf::Joystick::Z) + 1.f) * 0.5f;
			_state.rightTrigger = (axis(sf::Joystick::R) + 1.f) * 0.5f;
			const float x = axis(sf::Joystick::PovX), y = axis(sf::Joystick::PovY);
			_state.down[size_t(padButton::left)] = x < -0.5f;
			_state.down[size_t(padButton::right)] = x > 0.5f;
			_state.down[size_t(padButton::up)] = y < -0.5f;
			_state.down[size_t(padButton::down)] = y > 0.5f;
			return true;
		}
	};
#endif

	//what is left of a push past the dead zone, growing from 0 there to 1 at the rim
	void takeDeadZone(float& _x, float& _y, float _dead)
	{
		const float length = std::sqrt(_x * _x + _y * _y);
		if (length <= _dead)
		{
			_x = _y = 0.f;
			return;
		}
		const float to = std::min((length - _dead) / (1.f - _dead), 1.f) / length;
		_x *= to;
		_y *= to;
	}
	float pastDead(float _value, float _dead) { return std::clamp((std::abs(_value) - _dead) / (1.f - _dead), 0.f, 1.f) * (_value < 0.f ? -1.f : 1.f); }
	void takeDeadZones(padState& _s)
	{
		takeDeadZone(_s.leftX, _s.leftY, padTuning::leftDead);
		takeDeadZone(_s.rightX, _s.rightY, padTuning::rightDead);
		_s.leftTrigger = pastDead(_s.leftTrigger, padTuning::triggerDead);
		_s.rightTrigger = pastDead(_s.rightTrigger, padTuning::triggerDead);
	}
}

std::unique_ptr<padSource> padSource::system()
{
#ifdef _WIN32
	return std::make_unique<xinputSource>();
#else
	return std::make_unique<sfmlSource>();
#endif
}

bool padState::any() const
{
	return std::any_of(down.begin(), down.end(), [](bool _b) { return _b; }) || leftX != 0.f || leftY != 0.f || rightX != 0.f || rightY != 0.f ||
		leftTrigger != 0.f || rightTrigger != 0.f;
}

gamepad::gamepad(std::unique_ptr<padSource> _source, padKind _kind) : source(std::move(_source)), which(_kind) {}

padKind gamepad::kindHere()
{
	const char* deck = std::getenv("SteamDeck");
	return deck && std::string(deck) == "1" ? padKind::deck : padKind::xbox;
}

void gamepad::look()
{
	for (int i = 0; i < source->slots(); i++)
	{
		padState there;
		if (i == slot || !source->read(i, there))
			continue;
		takeDeadZones(there);
		if (slot >= 0 && !there.any())
			continue;
		if (slot < 0)
			news = "controller connected";
		slot = i;
		shown = true;
		//(what was held down as it came doesn't count as pressed)
		state = before = there;
		return;
	}
}

void gamepad::update(double _seconds, bool _listen)
{
	before = state;
	if (slot >= 0)
	{
		padState is;
		if (source->read(slot, is))
		{
			takeDeadZones(is);
			state = is;
		}
		else
		{
			slot = -1;
			state = before = padState();
			news = "controller disconnected";
			untilLook = 0.0;
		}
	}
	untilLook -= _seconds;
	if (untilLook <= 0.0)
	{
		untilLook = padTuning::lookEvery;
		look();
	}
	if (!_listen)
		state = before = padState();
	else if (state.any())
		shown = true;
}

std::string gamepad::takeNews()
{
	std::string said;
	said.swap(news);
	return said;
}

manualControls gamepad::flying() const
{
	manualControls c;
	c.thrust = state.rightTrigger;
	c.back = state.leftTrigger;
	c.turn = pastDead(state.leftX, padTuning::turnDead);
	c.slide = (held(padButton::rb) ? 1.0 : 0.0) - (held(padButton::lb) ? 1.0 : 0.0);
	return c;
}

manualControls together(const manualControls& _a, const manualControls& _b)
{
	auto stronger = [](double _x, double _y) { return std::abs(_y) > std::abs(_x) ? _y : _x; };
	manualControls c = _a;
	c.thrust = stronger(_a.thrust, _b.thrust);
	c.back = stronger(_a.back, _b.back);
	c.turn = stronger(_a.turn, _b.turn);
	c.slide = stronger(_a.slide, _b.slide);
	return c;
}
