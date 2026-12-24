#include "turning.h"
#include <cmath>

namespace
{
	//(whole for the quarter turns, so nothing on the usual diamonds moves by a rounding)
	const float k = 0.70710678f;
	const float cosines[8] = { 1.f, k, 0.f, -k, -1.f, -k, 0.f, k };
	const float sines[8] = { 0.f, k, 1.f, k, 0.f, -k, -1.f, -k };
}

namespace turning
{
	int wrap(int _eighths) { return ((_eighths % count) + count) % count; }
	int nearest(double _radians) { return wrap(int(std::lround(std::remainder(_radians, count * eighth) / eighth))); }

	sf::Vector2<double> turnedPlace(sf::Vector2<double> _at, int _heading)
	{
		static const double half = std::sqrt(0.5);
		static const double cosine[8] = { 1.0, half, 0.0, -half, -1.0, -half, 0.0, half };
		const double c = cosine[wrap(_heading)], s = cosine[wrap(_heading - 2)];
		return sf::Vector2<double>(_at.x * c - _at.y * s, _at.x * s + _at.y * c);
	}

	sf::Vector2f turned(sf::Vector2f _way, int _heading)
	{
		const float c = cosines[wrap(_heading)], s = sines[wrap(_heading)];
		return sf::Vector2f(_way.x * c - _way.y * s, _way.x * s + _way.y * c);
	}
	sf::Vector2f unturned(sf::Vector2f _way, int _heading) { return turned(_way, -_heading); }

	int faces(int _side, int _heading)
	{
		static const int own[4] = { 0, 2, 6, 4 };   //UL, UR, LL, LR
		return wrap(own[_side & 3] + _heading);
	}

	const int* sidesInOrder(int _heading)
	{
		//(unturned: UL, UR, LL, LR, as they always were)
		static const int orders[8][4] = {
			{ 0, 1, 2, 3 }, { 0, 2, 1, 3 }, { 2, 0, 3, 1 }, { 2, 3, 0, 1 }, { 3, 2, 1, 0 }, { 3, 1, 2, 0 }, { 1, 3, 0, 2 }, { 1, 0, 3, 2 } };
		return orders[wrap(_heading)];
	}

	int screenSide(int _side, int _heading)
	{
		static const int round[4] = { 0, 1, 3, 2 };   //clockwise: UL, UR, LR, LL
		return round[faces(_side, wrap(_heading) & ~1) / 2];
	}

	const char* sideName(int _side, int _heading)
	{
		static const char* const names[8] = { "upper left", "upper", "upper right", "right", "lower right", "lower", "lower left", "left" };
		return names[faces(_side, _heading)];
	}

	sf::Vector2i order::at(int _row, int _column) const
	{
		switch (way())
		{
		case 0: return sf::Vector2i(left + _column, top + _row);
		case 1: return sf::Vector2i(left + _row, bottom - _column);
		case 2: return sf::Vector2i(right - _column, bottom - _row);
		default: return sf::Vector2i(right - _row, top + _column);
		}
	}

	sf::Vector2i lastOf(sf::Vector2i _first, sf::Vector2i _last, int _heading)
	{
		const order o{ _heading, _first.x, _first.y, _last.x, _last.y };
		return o.at(o.rows() - 1, o.columns() - 1);
	}

	bool before(sf::Vector2i _a, sf::Vector2i _b, int _heading)
	{
		if (_a == _b)
			return false;
		const sf::Vector2i lo(_a.x < _b.x ? _a.x : _b.x, _a.y < _b.y ? _a.y : _b.y), hi(_a.x + _b.x - lo.x, _a.y + _b.y - lo.y);
		const order o{ _heading, lo.x, lo.y, hi.x, hi.y };
		for (int r = 0; r < o.rows(); r += o.rows() > 1 ? o.rows() - 1 : 1)
			for (int c = 0; c < o.columns(); c += o.columns() > 1 ? o.columns() - 1 : 1)
			{
				if (o.at(r, c) == _a)
					return true;
				if (o.at(r, c) == _b)
					return false;
			}
		return false;
	}
}
