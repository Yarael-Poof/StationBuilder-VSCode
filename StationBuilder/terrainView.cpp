#include "terrainView.h"
#include "isometricLevel.h"
#include "tileCatalogue.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace
{
	const float H = terrainTuning::stepPx;
	const float grainLevel = 220.f;   //the grain picture's middle grey: the vertices' colours are brightened to make up for it

	double hash2(int _x, int _y, int _k)
	{
		const double v = std::sin(_x * 127.1 + _y * 311.7 + _k * 74.7) * 43758.5453;
		return v - std::floor(v);
	}
	double smooth(double _x, double _y, double _s, int _k)
	{
		const double gx = _x / _s, gy = _y / _s;
		const int ix = int(std::floor(gx)), iy = int(std::floor(gy));
		double fx = gx - ix, fy = gy - iy;
		fx = fx * fx * (3 - 2 * fx);
		fy = fy * fy * (3 - 2 * fy);
		auto at = [&](int _i, int _j) { return hash2(ix + _i, iy + _j, _k); };
		return (at(0, 0) * (1 - fx) + at(1, 0) * fx) * (1 - fy) + (at(0, 1) * (1 - fx) + at(1, 1) * fx) * fy;
	}
	//a colour times _k, kept in range
	sf::Color scaled(sf::Color _c, float _k)
	{
		auto m = [&](sf::Uint8 _v) { return sf::Uint8(std::clamp(int(std::lround(_v * _k)), 0, 255)); };
		return sf::Color(m(_c.r), m(_c.g), m(_c.b), 255);
	}
	//a normal on the grid (x, y along it, z up) as the lighting's normals picture keeps them: turned into the picture's
	//frame (x right, y up the picture, z towards you), and the height (px above the deck's floor) in the alpha
	sf::Color normalColour(float _nx, float _ny, float _nz, float _height)
	{
		const float r = (_nx - _ny) * 0.70710678f, t = (_nx + _ny) * 0.70710678f;
		const float px = r, py = 0.866f * _nz - 0.5f * t, pz = 0.5f * _nz + 0.866f * t;
		auto byte = [](float _v) { return sf::Uint8(std::clamp(int(std::lround((_v * 0.5f + 0.5f) * 255.f)), 0, 255)); };
		return sf::Color(byte(px), byte(py), byte(pz), sf::Uint8(std::clamp(int(std::lround(_height)), 0, 255)));
	}
	//the rock's layers: a half step each, in a few shades and tints, repeating
	const sf::Vector3f strata[6] = { { 1.06f, 0.98f, 0.88f }, { 0.78f, 0.70f, 0.64f }, { 1.14f, 1.06f, 0.94f }, { 0.70f, 0.66f, 0.66f },
		{ 1.00f, 0.86f, 0.72f }, { 0.86f, 0.84f, 0.86f } };
}

namespace
{
	//whether a point is inside a triangle (either winding)
	bool inTriangle(sf::Vector2f _p, sf::Vector2f _a, sf::Vector2f _b, sf::Vector2f _c)
	{
		auto side = [](sf::Vector2f _p1, sf::Vector2f _p2, sf::Vector2f _q) { return (_p2.x - _p1.x) * (_q.y - _p1.y) - (_p2.y - _p1.y) * (_q.x - _p1.x); };
		const float s1 = side(_a, _b, _p), s2 = side(_b, _c, _p), s3 = side(_c, _a, _p);
		const bool neg = s1 < 0 || s2 < 0 || s3 < 0, pos = s1 > 0 || s2 > 0 || s3 > 0;
		return !(neg && pos);
	}
}

std::array<int, 4> shownTopOf(const terrain& _ground, int _x, int _y, int _cutDeck, bool& _has, bool& _cutPlane)
{
	const int cut = (_cutDeck + 1) * terrainTuning::stepsPerDeck;
	_has = _ground.hasGround(_x, _y);
	_cutPlane = false;
	std::array<int, 4> t = _ground.topOf(_x, _y);
	if (!_has)
		return t;
	//a cave's mouth: a cave whose open space reaches above the tile's lowest corner opens out at its foot, so the tile is
	//drawn flat at the cave's floor (where it is walked), and the face behind it shows the opening
	const int base = *std::min_element(t.begin(), t.end());
	for (int f : _ground.caveFloors(_x, _y))
	{
		int roof = f;
		while (roof < _ground.columnTop(_x, _y) && _ground.cell(_x, _y, roof) == 0)
			roof++;
		if (f <= base && base < roof && f <= cut)
			return { f, f, f, f };
	}
	if (*std::max_element(t.begin(), t.end()) <= cut)
		return t;
	//cut through: the highest rock under the cut
	int z = std::min(cut, _ground.columnTop(_x, _y)) - 1;
	while (z >= 0 && _ground.cell(_x, _y, z) == 0)
		z--;
	if (z < 0)
	{
		_has = false;
		return t;
	}
	if (z == cut - 1)
	{
		//rock up to the cut: the cut plane (where the top is above it)
		for (int& v : t)
			v = std::min(v, cut);
		_cutPlane = true;
		return t;
	}
	//a cave the cut goes through: its floor
	return { z + 1, z + 1, z + 1, z + 1 };
}

sf::Vector2i pickOnTerrain(const isometricLevel& _level, const terrain& _ground, sf::Vector2f _world, int _shownDeck, bool _uncut)
{
	//the drawn top of a tile: its corners on the screen, each at its height, as the mesh draws it (shownTopOf)
	const float ref = float(_shownDeck * terrainTuning::stepsPerDeck);
	const sf::Vector2i near = _level.tileAtWorld(_world);
	//a tile lifted by its height can be up to maxRise half steps up the screen (and a few tiles off the floor's diamond)
	const int reach = 4;
	sf::Vector2i best = near;
	int bestDepth = std::numeric_limits<int>::min();
	for (int dy = -reach; dy <= reach; dy++)
		for (int dx = -reach; dx <= reach; dx++)
		{
			const sf::Vector2i t(near.x + dx, near.y + dy);
			bool has = false, cutPlane = false;
			const std::array<int, 4> top = shownTopOf(_ground, t.x, t.y, _uncut ? terrainCut::none : _shownDeck, has, cutPlane);
			if (!has)
				continue;
			sf::Vector2f p[4];
			for (int c = 0; c < 4; c++)
			{
				const int ci = t.x - 1 + (c == 1 || c == 2), cj = t.y - 1 + (c >= 2);
				p[c] = _level.tileCentreWorld(sf::Vector2f(float(ci) + 0.5f, float(cj) + 0.5f)) - sf::Vector2f(0.f, (float(top[size_t(c)]) - ref) * H);
			}
			if (!inTriangle(_world, p[0], p[1], p[2]) && !inTriangle(_world, p[0], p[2], p[3]))
				continue;
			//where tops overlap on the screen, the one in front (further down the grid) is what is drawn
			const int depth = (t.x + t.y) * 1000 + int(std::lround(top[0] + top[1] + top[2] + top[3]));
			if (depth > bestDepth)
			{
				bestDepth = depth;
				best = t;
			}
		}
	return best;
}

const sf::Texture& terrainMesh::grain()
{
	static sf::Texture texture;
	static bool made = false;
	if (!made)
	{
		const unsigned w = 64, h = unsigned(32 + H);
		sf::Image img;
		img.create(w, h, sf::Color::Transparent);
		for (unsigned y = 0; y < h; y++)
			for (unsigned x = 0; x < w; x++)
			{
				const float px = x + 0.5f, py = y + 0.5f, dx = std::abs(px - 32.f) / 32.f;
				const float inTop = dx + std::abs(py - 16.f) / 16.f;
				const bool top = py < 32.f && inTop <= 1.f;
				float k = 1.f + 0.16f * float(hash2(int(x), int(y), top ? 11 : 13) - 0.5) + 0.12f * float(smooth(px, py, 6.f, top ? 14 : 16) - 0.5);
				if (top && 1.f - inTop < 0.05f)
					k *= 0.9f;   //(the tile's edge, faintly)
				const sf::Uint8 v = sf::Uint8(std::clamp(int(grainLevel * k), 0, 255));
				img.setPixel(x, y, sf::Color(v, v, v));
			}
		texture.loadFromImage(img);
		made = true;
	}
	return texture;
}

void terrainMesh::update(const terrain& _ground, const isometricLevel& _level, int _shownDeck, bool _uncut)
{
	const sf::Vector2f origin = _level.tileCentreWorld(sf::Vector2f(1.f, 1.f));
	if (builtFrom == &_ground && builtRevision == _ground.revision() && builtGeneration == catalogueGeneration() && builtDeck == _shownDeck && builtUncut == _uncut &&
		builtOrigin == origin && !rows.empty())
		return;
	builtFrom = &_ground;
	builtRevision = _ground.revision();
	builtGeneration = catalogueGeneration();
	builtDeck = _shownDeck;
	builtUncut = _uncut;
	builtOrigin = origin;
	build(_ground, _level, _shownDeck);
	for (row& r : rows)
	{
		r.plain.resize(r.colours.size());
		for (size_t i = 0; i < r.colours.size(); i++)
			r.plain[i] = r.colours[i].color;
	}
	applyFade();
	made++;
}

void terrainMesh::setFade(const std::vector<char>& _keep, float _amount)
{
	_amount = std::clamp(_amount, 0.f, 1.f);
	if (_amount == fadeAmount && _keep == fadeKeep)
		return;
	fadeKeep = _keep;
	fadeAmount = _amount;
	applyFade();
}

void terrainMesh::applyFade()
{
	const bool masked = fadeAmount > 0.f && fadeKeep.size() == size_t(w) * rows.size();
	for (size_t y = 0; y < rows.size(); y++)
	{
		row& r = rows[y];
		if (r.plain.size() != r.colours.size())
			continue;
		for (int x = 1; x <= w; x++)
		{
			const float k = masked && !fadeKeep[y * size_t(w) + size_t(x - 1)] ? 1.f - fadeAmount : 1.f;
			for (size_t i = r.start[size_t(x - 1)]; i < r.start[size_t(x)]; i++)
			{
				const sf::Color c = r.plain[i];
				r.colours[i].color = sf::Color(sf::Uint8(c.r * k), sf::Uint8(c.g * k), sf::Uint8(c.b * k), c.a);
			}
		}
	}
}

void terrainMesh::build(const terrain& _ground, const isometricLevel& _level, int _shownDeck)
{
	const int W = _ground.width(), D = _ground.depth();
	w = W;
	rows.assign(size_t(D), row());
	if (_ground.empty())
		return;
	const int ref = _shownDeck * terrainTuning::stepsPerDeck;   //the shown deck's floor
	//the deck whose top the cutaway is at: the shown deck, or none (the view uncut: Ins)
	const int cutDeck = builtUncut ? terrainCut::none : _shownDeck;
	//the cutaway: everything above the shown deck's top is cut away (shownTopOf). ground above it shows as a cut plane,
	//shaded darker, or as the floor of a cave the cut goes through; the decks above can't hide the ones seen
	auto shownHas = [&](int _x, int _y) {
		bool has = false, cutPlane = false;
		shownTopOf(_ground, _x, _y, cutDeck, has, cutPlane);
		return has;
	};
	auto shownTop = [&](int _x, int _y) {
		bool has = false, cutPlane = false;
		return shownTopOf(_ground, _x, _y, cutDeck, has, cutPlane);
	};
	//the grounds' colours, by palette number
	const std::vector<std::string>& palette = _ground.palette();
	std::vector<sf::Color> tops(palette.size(), sf::Color(140, 124, 104)), faces(palette.size(), sf::Color(112, 98, 84));
	for (size_t i = 0; i < palette.size(); i++)
		if (const groundInfo* g = findGround(palette[i]))
		{
			tops[i] = g->top;
			faces[i] = g->face;
		}
	const float brighten = 255.f / grainLevel;
	//the highest any corner reaches: the ground is darker the further below it
	int highest = 0;
	for (int j = 0; j <= D; j++)
		for (int i = 0; i <= W; i++)
			highest = std::max(highest, _ground.corner(i, j));
	auto depthShade = [&](float _z) { return std::pow(0.97f, std::max(float(highest) - _z, 0.f)); };
	//a corner's place on the screen at a height (half steps)
	auto at = [&](int _i, int _j, float _z) {
		sf::Vector2f p = _level.tileCentreWorld(sf::Vector2f(float(_i) + 0.5f, float(_j) + 0.5f));
		p.y -= (_z - float(ref)) * H;
		return p;
	};
	auto heightPx = [&](float _z) { return (_z - float(ref)) * H; };
	//the slope at a corner, from the corners round it (each step limited, as the drawn tops are): a normal on the grid
	auto slopeAt = [&](int _i, int _j, float& _nx, float& _ny, float& _nz) {
		float gx = 0.f, gy = 0.f;
		for (int k = -1; k <= 1; k++)
		{
			gx += float(std::clamp(_ground.corner(_i + 1, _j + k) - _ground.corner(_i - 1, _j + k), -terrainTuning::maxRise, terrainTuning::maxRise));
			gy += float(std::clamp(_ground.corner(_i + k, _j + 1) - _ground.corner(_i + k, _j - 1), -terrainTuning::maxRise, terrainTuning::maxRise));
		}
		_nx = -gx / 3.f * 0.5f * 0.75f;
		_ny = -gy / 3.f * 0.5f * 0.75f;
		const float l = std::sqrt(_nx * _nx + _ny * _ny + 1.f);
		_nx /= l;
		_ny /= l;
		_nz = 1.f / l;
	};
	const int di[4] = { 0, 1, 1, 0 }, dj[4] = { 0, 0, 1, 1 };   //a tile's corners from its top-left corner (x - 1, y - 1)
	const sf::Vector2f texTop[4] = { { 32.f, 0.f }, { 64.f, 16.f }, { 32.f, 32.f }, { 0.f, 16.f } };
	for (int y = 1; y <= D; y++)
	{
		row& r = rows[size_t(y - 1)];
		r.start.assign(size_t(W + 1), 0);
		for (int x = 1; x <= W; x++)
		{
			r.start[size_t(x - 1)] = r.colours.size();
			if (!shownHas(x, y))
				continue;
			const std::array<int, 4> mine = shownTop(x, y);
			const float variation = 0.94f + 0.12f * float(smooth(x * 1.7, y * 1.7, 2.2, 21));
			//its faces in front, in bands a half step high: down to the neighbour's ground there (or its own foot, where
			//nothing is there); and where the neighbour's foot is higher than its own (a floating body's underside, hanging
			//deeper here), the part of it under the neighbour's foot too
			const float foot = float(_ground.bottomOf(x, y));
			auto face = [&](int _a, int _b, int _nx, int _ny, int _na, int _nb, bool _left) {
				const bool there = shownHas(_nx, _ny);
				const std::array<int, 4> n = there ? shownTop(_nx, _ny) : std::array<int, 4>{ int(foot), int(foot), int(foot), int(foot) };
				const int ia = x - 1 + di[_a], ja = y - 1 + dj[_a], ib = x - 1 + di[_b], jb = y - 1 + dj[_b];
				//one stretch of face, between heights along its two ends
				auto bands = [&](float topA, float topB, float lowA, float lowB) {
				if (topA <= lowA + 1e-3f && topB <= lowB + 1e-3f)
					return;
				const int from = int(std::floor(std::min(lowA, lowB))), to = int(std::ceil(std::max(topA, topB)));
				for (int z = from; z < to; z++)
				{
					const float a0 = std::clamp(float(z), lowA, std::max(topA, lowA)), a1 = std::clamp(float(z + 1), lowA, std::max(topA, lowA));
					const float b0 = std::clamp(float(z), lowB, std::max(topB, lowB)), b1 = std::clamp(float(z + 1), lowB, std::max(topB, lowB));
					if (a1 - a0 < 1e-3f && b1 - b0 < 1e-3f)
						continue;
					const std::uint8_t g = _ground.cell(x, y, z);
					sf::Color c0, c1;
					if (g != 0)
					{
						const sf::Vector3f s = strata[((z % 6) + 6) % 6];
						const float shade = depthShade(float(z)) * (_left ? 0.95f : 0.78f) * brighten;
						const sf::Color f = faces[g];
						auto tint = [&](float _k) {
							return sf::Color(sf::Uint8(std::clamp(int(f.r * s.x * shade * _k), 0, 255)), sf::Uint8(std::clamp(int(f.g * s.y * shade * _k), 0, 255)),
								sf::Uint8(std::clamp(int(f.b * s.z * shade * _k), 0, 255)));
						};
						c0 = tint(0.62f);   //(each band's foot darker: layered)
						c1 = tint(1.08f);
					}
					else
						c0 = c1 = sf::Color(14, 12, 11);   //a cave cut through
					const sf::Vector2f ta = _left ? sf::Vector2f(0.f, 32.f + H) : sf::Vector2f(32.f, 32.f + H);
					const sf::Vector2f tb = _left ? sf::Vector2f(32.f, 32.f + H) : sf::Vector2f(64.f, 32.f + H);
					const sf::Vector2f up(0.f, H);
					const sf::Vertex p0(at(ia, ja, a0), c0, ta), p1(at(ib, jb, b0), c0, tb), p2(at(ib, jb, b1), c1, tb - up), p3(at(ia, ja, a1), c1, ta - up);
					for (const sf::Vertex& v : { p0, p1, p2, p0, p2, p3 })
						r.colours.push_back(v);
					const float fx = _left ? 0.f : 1.f, fy = _left ? 1.f : 0.f;
					const sf::Color n0 = normalColour(fx, fy, 0.f, heightPx(float(z))), n1 = normalColour(fx, fy, 0.f, heightPx(float(z + 1)));
					const sf::Vertex q0(p0.position, n0), q1(p1.position, n0), q2(p2.position, n1), q3(p3.position, n1);
					for (const sf::Vertex& v : { q0, q1, q2, q0, q2, q3 })
						r.normals.push_back(v);
				}
				};
				bands(float(mine[size_t(_a)]), float(mine[size_t(_b)]), float(n[size_t(_na)]), float(n[size_t(_nb)]));
				const float theirFoot = there ? float(_ground.bottomOf(_nx, _ny)) : foot;
				if (theirFoot > foot)
					bands(std::min(theirFoot, float(mine[size_t(_a)])), std::min(theirFoot, float(mine[size_t(_b)])), foot, foot);
			};
			face(3, 2, x, y + 1, 0, 1, true);
			face(2, 1, x + 1, y, 3, 0, false);
			//its top: two triangles, split along the diagonal that keeps it flattest
			const int low = *std::min_element(mine.begin(), mine.end());
			const bool alongTB = std::abs(mine[0] - mine[2]) <= std::abs(mine[1] - mine[3]);
			const int tris[2][2][3] = { { { 0, 1, 2 }, { 0, 2, 3 } }, { { 3, 0, 1 }, { 3, 1, 2 } } };
			//its ground: the cell under its highest corner (as shown). a top cut off by the cutaway: rock cut through,
			//shaded darker
			bool has = false, cutPlane = false;
			shownTopOf(_ground, x, y, cutDeck, has, cutPlane);
			const int shownHigh = *std::max_element(mine.begin(), mine.end());
			const std::uint8_t topGround = _ground.cell(x, y, std::max(shownHigh - 1, 0));
			const float cutShade = cutPlane ? 0.62f : 1.f;
			for (const auto& t : tris[alongTB ? 0 : 1])
				for (int k = 0; k < 3; k++)
				{
					const int c = t[k];
					const int ci = x - 1 + di[c], cj = y - 1 + dj[c];
					float nx = 0.f, ny = 0.f, nz = 1.f;
					slopeAt(ci, cj, nx, ny, nz);
					//(a little of the slope baked into the colour, so the shape reads in the dark between lights)
					const float shade = depthShade(float(low)) * variation * cutShade * (0.85f + 0.15f * std::clamp(0.6f + ny * 0.8f - nx * 0.2f, 0.f, 1.f)) * brighten;
					const sf::Vector2f p = at(ci, cj, float(mine[size_t(c)]));
					r.colours.push_back(sf::Vertex(p, scaled(tops[topGround], shade), texTop[c]));
					r.normals.push_back(sf::Vertex(p, normalColour(nx, ny, nz, heightPx(float(mine[size_t(c)])))));
				}
		}
		r.start[size_t(W)] = r.colours.size();
		//the row's area
		if (!r.colours.empty())
		{
			float left = r.colours.front().position.x, right = left, top = r.colours.front().position.y, bottom = top;
			for (const sf::Vertex& v : r.colours)
			{
				left = std::min(left, v.position.x);
				right = std::max(right, v.position.x);
				top = std::min(top, v.position.y);
				bottom = std::max(bottom, v.position.y);
			}
			r.bounds = sf::FloatRect(left, top, right - left, bottom - top);
		}
	}
}

void terrainMesh::draw(sf::RenderTarget& _target, sf::RenderStates _states, set _set, int _y, int _x0, int _x1) const
{
	if (_y < 1 || _y > int(rows.size()))
		return;
	const row& r = rows[size_t(_y - 1)];
	const int x0 = std::clamp(_x0, 1, w), x1 = std::clamp(_x1, 1, w);
	if (x1 < x0)
		return;
	const size_t from = r.start[size_t(x0 - 1)], to = r.start[size_t(x1)];
	if (to <= from)
		return;
	if (_set == set::colours)
	{
		if (!_states.texture)
			_states.texture = &grain();
		_target.draw(&r.colours[from], to - from, sf::Triangles, _states);
	}
	else
		_target.draw(&r.normals[from], to - from, sf::Triangles, _states);
}

sf::FloatRect terrainMesh::rowBounds(int _y) const
{
	if (_y < 1 || _y > int(rows.size()))
		return sf::FloatRect();
	return rows[size_t(_y - 1)].bounds;
}

size_t terrainMesh::vertices(int _y, int _x0, int _x1) const
{
	if (_y < 1 || _y > int(rows.size()) || w == 0)
		return 0;
	const row& r = rows[size_t(_y - 1)];
	const int x0 = std::clamp(_x0, 1, w), x1 = std::clamp(_x1, 1, w);
	return x1 >= x0 ? r.start[size_t(x1)] - r.start[size_t(x0 - 1)] : 0;
}
