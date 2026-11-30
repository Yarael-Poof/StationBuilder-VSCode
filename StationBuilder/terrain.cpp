#include "terrain.h"
#include <algorithm>
#include <cmath>
#include <fstream>

void terrain::create(int _width, int _depth, int _height)
{
	w = std::max(_width, 0);
	d = std::max(_depth, 0);
	h = std::clamp(_height, 1, 1024);
	corners.assign(size_t(w + 1) * size_t(d + 1), 0);
	cells.assign(size_t(w) * size_t(d) * size_t(h), 0);
	grounds = { "" };
	rev++;
}

int terrain::corner(int _i, int _j) const
{
	if (corners.empty())
		return 0;
	const int i = std::clamp(_i, 0, w), j = std::clamp(_j, 0, d);
	return corners[size_t(j) * size_t(w + 1) + size_t(i)];
}

void terrain::setCorner(int _i, int _j, int _height)
{
	if (_i < 0 || _j < 0 || _i > w || _j > d)
		return;
	corners[size_t(_j) * size_t(w + 1) + size_t(_i)] = std::int16_t(std::clamp(_height, 0, h));
}

std::array<int, 4> terrain::cornersOf(int _x, int _y) const
{
	if (!inside(_x, _y))
		return { 0, 0, 0, 0 };
	return { corner(_x - 1, _y - 1), corner(_x, _y - 1), corner(_x, _y), corner(_x - 1, _y) };
}

int terrain::baseOf(int _x, int _y) const
{
	const std::array<int, 4> c = cornersOf(_x, _y);
	return *std::min_element(c.begin(), c.end());
}

std::array<int, 4> terrain::topOf(int _x, int _y) const
{
	std::array<int, 4> c = cornersOf(_x, _y);
	const int base = *std::min_element(c.begin(), c.end());
	for (int& v : c)
		v = base + std::min(v - base, terrainTuning::maxRise);
	return c;
}

bool terrain::standable(int _x, int _y) const
{
	if (!inside(_x, _y) || !hasGround(_x, _y))
		return false;
	const std::array<int, 4> c = cornersOf(_x, _y);
	const int base = *std::min_element(c.begin(), c.end());
	for (int v : c)
		if (v - base > terrainTuning::maxRise)
			return false;
	return true;
}

double terrain::surfaceAt(double _x, double _y) const
{
	const int x = int(std::floor(_x + 0.5)), y = int(std::floor(_y + 0.5));
	if (!inside(x, y))
		return 0.0;
	const std::array<int, 4> c = cornersOf(x, y);   //top, right, bottom, left: in order round the tile
	const double u = std::clamp(_x - (x - 0.5), 0.0, 1.0), v = std::clamp(_y - (y - 0.5), 0.0, 1.0);
	return (1 - u) * (1 - v) * c[0] + u * (1 - v) * c[1] + u * v * c[2] + (1 - u) * v * c[3];
}

std::vector<int> terrain::caveFloors(int _x, int _y) const
{
	std::vector<int> floors;
	if (!inside(_x, _y))
		return floors;
	const int top = columnTop(_x, _y);
	int z = 0;
	while (z < top)
	{
		if (cell(_x, _y, z) != 0)
		{
			z++;
			continue;
		}
		//an empty run from z: it has rock over it (it is under the column's top)
		const int from = z;
		while (z < top && cell(_x, _y, z) == 0)
			z++;
		if (z - from >= terrainTuning::headroom)
			floors.push_back(from);
	}
	return floors;
}

bool terrain::floorNear(int _x, int _y, double _px, double _py, double _height, double& _floor) const
{
	if (!inside(_x, _y))
		return false;
	bool found = false;
	auto consider = [&](double _h) {
		if (std::abs(_h - _height) <= terrainTuning::stepUp + 1e-9 && (!found || std::abs(_h - _height) < std::abs(_floor - _height)))
		{
			_floor = _h;
			found = true;
		}
	};
	if (standable(_x, _y))
		consider(surfaceAt(std::clamp(_px, _x - 0.5, _x + 0.5), std::clamp(_py, _y - 0.5, _y + 0.5)));
	for (int f : caveFloors(_x, _y))
		consider(double(f));
	return found;
}

std::uint8_t terrain::cell(int _x, int _y, int _z) const
{
	if (!inside(_x, _y) || _z < 0 || _z >= h)
		return 0;
	return cells[cellIndex(_x, _y, _z)];
}

void terrain::setCell(int _x, int _y, int _z, std::uint8_t _ground)
{
	if (!inside(_x, _y) || _z < 0 || _z >= h)
		return;
	cells[cellIndex(_x, _y, _z)] = _ground < grounds.size() ? _ground : 0;
}

std::uint8_t terrain::groundNumber(const std::string& _key)
{
	for (size_t i = 1; i < grounds.size(); i++)
		if (grounds[i] == _key)
			return std::uint8_t(i);
	if (_key.empty() || grounds.size() >= 256)
		return 0;
	grounds.push_back(_key);
	return std::uint8_t(grounds.size() - 1);
}

const std::string& terrain::groundKey(std::uint8_t _number) const
{
	static const std::string none;
	return _number < grounds.size() ? grounds[_number] : none;
}

int terrain::columnTop(int _x, int _y) const
{
	if (!inside(_x, _y))
		return 0;
	const size_t start = cellIndex(_x, _y, 0);
	for (int z = h - 1; z >= 0; z--)
		if (cells[start + size_t(z)] != 0)
			return z + 1;
	return 0;
}

bool terrain::solidWithin(int _x, int _y, int _from, int _to) const
{
	for (int z = std::max(_from, 0); z < std::min(_to, h); z++)
		if (cell(_x, _y, z) != 0)
			return true;
	return false;
}

void terrain::fillColumn(int _x, int _y, std::uint8_t _ground, int _from)
{
	const std::array<int, 4> c = topOf(_x, _y);
	const int top = *std::max_element(c.begin(), c.end());
	for (int z = std::max(_from, 0); z < std::min(top, h); z++)
		setCell(_x, _y, z, _ground);
}

namespace
{
	const char magic[8] = { 'S', 'B', 'T', 'E', 'R', 'R', '1', '\n' };
	void putU32(std::ofstream& _out, std::uint32_t _v)
	{
		const char b[4] = { char(_v & 0xff), char((_v >> 8) & 0xff), char((_v >> 16) & 0xff), char((_v >> 24) & 0xff) };
		_out.write(b, 4);
	}
	bool getU32(std::ifstream& _in, std::uint32_t& _v)
	{
		unsigned char b[4];
		if (!_in.read(reinterpret_cast<char*>(b), 4))
			return false;
		_v = std::uint32_t(b[0]) | (std::uint32_t(b[1]) << 8) | (std::uint32_t(b[2]) << 16) | (std::uint32_t(b[3]) << 24);
		return true;
	}
}

bool terrain::save(const std::string& _file, std::string& _error) const
{
	std::ofstream out(_file, std::ios::binary | std::ios::trunc);
	if (!out)
	{
		_error = "can't write " + _file;
		return false;
	}
	out.write(magic, sizeof(magic));
	putU32(out, std::uint32_t(w));
	putU32(out, std::uint32_t(d));
	putU32(out, std::uint32_t(h));
	putU32(out, std::uint32_t(grounds.size()));
	for (const std::string& g : grounds)
	{
		putU32(out, std::uint32_t(g.size()));
		out.write(g.data(), std::streamsize(g.size()));
	}
	for (std::int16_t c : corners)
		putU32(out, std::uint32_t(std::uint16_t(c)));
	//the cells as runs: a ground number and how many in a row
	std::vector<std::pair<std::uint8_t, std::uint32_t>> runs;
	for (std::uint8_t c : cells)
	{
		if (!runs.empty() && runs.back().first == c)
			runs.back().second++;
		else
			runs.push_back({ c, 1u });
	}
	putU32(out, std::uint32_t(runs.size()));
	for (const auto& [ground, count] : runs)
	{
		out.put(char(ground));
		putU32(out, count);
	}
	if (!out)
	{
		_error = "couldn't finish writing " + _file;
		return false;
	}
	return true;
}

bool terrain::load(const std::string& _file, std::string& _error)
{
	std::ifstream in(_file, std::ios::binary);
	if (!in)
	{
		_error = "can't read " + _file;
		return false;
	}
	char head[8];
	if (!in.read(head, 8) || !std::equal(head, head + 8, magic))
	{
		_error = _file + " isn't a terrain file";
		return false;
	}
	std::uint32_t nw = 0, nd = 0, nh = 0, paletteSize = 0;
	if (!getU32(in, nw) || !getU32(in, nd) || !getU32(in, nh) || !getU32(in, paletteSize) || nw > 4096 || nd > 4096 || nh < 1 || nh > 1024 ||
		paletteSize < 1 || paletteSize > 256)
	{
		_error = _file + ": its size or palette doesn't make sense";
		return false;
	}
	std::vector<std::string> newGrounds;
	for (std::uint32_t i = 0; i < paletteSize; i++)
	{
		std::uint32_t length = 0;
		if (!getU32(in, length) || length > 256)
		{
			_error = _file + ": its palette is cut short";
			return false;
		}
		std::string key(length, '\0');
		if (length > 0 && !in.read(&key[0], std::streamsize(length)))
		{
			_error = _file + ": its palette is cut short";
			return false;
		}
		newGrounds.push_back(key);
	}
	std::vector<std::int16_t> newCorners(size_t(nw + 1) * size_t(nd + 1));
	for (std::int16_t& c : newCorners)
	{
		std::uint32_t v = 0;
		if (!getU32(in, v))
		{
			_error = _file + ": its heights are cut short";
			return false;
		}
		c = std::int16_t(std::uint16_t(v));
	}
	std::vector<std::uint8_t> newCells;
	newCells.reserve(size_t(nw) * size_t(nd) * size_t(nh));
	std::uint32_t runCount = 0;
	if (!getU32(in, runCount))
	{
		_error = _file + ": its cells are missing";
		return false;
	}
	const size_t cellCount = size_t(nw) * size_t(nd) * size_t(nh);
	for (std::uint32_t r = 0; r < runCount; r++)
	{
		char ground = 0;
		std::uint32_t count = 0;
		if (!in.get(ground) || !getU32(in, count) || newCells.size() + count > cellCount || std::uint8_t(ground) >= paletteSize)
		{
			_error = _file + ": its cells don't make sense";
			return false;
		}
		newCells.insert(newCells.end(), count, std::uint8_t(ground));
	}
	if (newCells.size() != cellCount)
	{
		_error = _file + ": it has the wrong number of cells";
		return false;
	}
	w = int(nw);
	d = int(nd);
	h = int(nh);
	grounds = newGrounds;
	corners = newCorners;
	cells = newCells;
	rev++;
	return true;
}

bool terrain::sameAs(const terrain& _other) const
{
	return w == _other.w && d == _other.d && h == _other.h && grounds == _other.grounds && corners == _other.corners && cells == _other.cells;
}

namespace
{
	std::uint32_t mixed(std::uint32_t _seed, int _a, int _b)
	{
		std::uint32_t v = _seed * 0x9E3779B9u ^ (std::uint32_t(_a) + 0x7F4A7C15u) * 0x85EBCA6Bu ^ (std::uint32_t(_b) + 0x165667B1u) * 0xC2B2AE35u;
		v ^= v >> 16;
		v *= 0x7FEB352Du;
		v ^= v >> 15;
		v *= 0x846CA68Bu;
		v ^= v >> 16;
		return v;
	}
	double unit(std::uint32_t _seed, int _a, int _b) { return (mixed(_seed, _a, _b) >> 8) * (1.0 / 16777216.0); }
	//smooth noise 0..1, changing over about _scale tiles
	double smooth(std::uint32_t _seed, double _x, double _y, double _scale)
	{
		const double gx = _x / _scale, gy = _y / _scale;
		const int ix = int(std::floor(gx)), iy = int(std::floor(gy));
		double fx = gx - ix, fy = gy - iy;
		fx = fx * fx * (3.0 - 2.0 * fx);
		fy = fy * fy * (3.0 - 2.0 * fy);
		auto at = [&](int _i, int _j) { return unit(_seed, ix + _i, iy + _j); };
		return (at(0, 0) * (1.0 - fx) + at(1, 0) * fx) * (1.0 - fy) + (at(0, 1) * (1.0 - fx) + at(1, 1) * fx) * fy;
	}
}

namespace terrainMaker
{
	void testPatch(terrain& _ground, int _size, std::uint32_t _seed)
	{
		const int n = std::max(_size, 12);
		const int height = 20;   //half steps: 10 decks
		_ground.create(n, n, height);
		const std::uint8_t regolith = _ground.groundNumber("regolith"), rock = _ground.groundNumber("rock"), iron = _ground.groundNumber("ironRock");
		const double s = n / 28.0;   //(the look test's features were for 28 tiles)
		//the lie of the land, per tile: rolling noise, a knoll at the right, a hollow in front
		auto field = [&](double _x, double _y) {
			double f = 0.55 * smooth(_seed + 1, _x, _y, 6.0 * s) + 0.25 * smooth(_seed + 2, _x, _y, 3.0 * s) + 0.12 * smooth(_seed + 4, _x, _y, 1.7) - 0.3;
			const double kx = _x - 0.75 * n, ky = _y - 0.22 * n, hx = _x - 0.57 * n, hy = _y - 0.6 * n;
			f += 0.45 * std::exp(-(kx * kx + ky * ky) / (10.0 * s * s));
			f -= 0.35 * std::exp(-(hx * hx + hy * hy) / (16.0 * s * s));
			return f;
		};
		std::vector<double> tiles(size_t(n + 4) * size_t(n + 4));
		auto tileField = [&](int _x, int _y) -> double& { return tiles[size_t(_y + 2) * size_t(n + 4) + size_t(_x + 2)]; };
		for (int y = -2; y < n + 2; y++)
			for (int x = -2; x < n + 2; x++)
				tileField(x, y) = field(x, y);
		//the plateau at the back right (low y), its edge a cliff along the grid that wanders a little
		const double edge = 0.36 * n;
		auto edgeAt = [&](double _i) { return edge + 1.6 * std::sin(_i * 0.32 + 1.3) + 0.8 * std::sin(_i * 0.9); };
		auto onPlateau = [&](double _i, double _j) { return _j < edgeAt(_i); };
		const int rampFrom = int(std::lround(0.15 * n)), rampWidth = 5;   //corners: 4 tiles wide between its side cliffs
		const double rampLength = 7.0;                                     //tiles: a half step a tile, about
		for (int j = 0; j <= n; j++)
			for (int i = 0; i <= n; i++)
			{
				double f = 0.0;
				int count = 0;
				for (int y = j - 2; y <= j + 1; y++)
					for (int x = i - 2; x <= i + 1; x++)
					{
						f += tileField(std::clamp(x, -2, n + 1), std::clamp(y, -2, n + 1));
						count++;
					}
				int c = 2 + int(std::lround(std::clamp(f / count, 0.0, 1.0) * 7.0));
				//the plateau, and a ramp up to it at the left: a strip of corners where the plateau's edge is graded down
				//over rampLength tiles in front of it (its sides stay cliffs)
				const bool onRamp = i >= rampFrom && i <= rampFrom + rampWidth;
				const double rise = onRamp ? std::clamp((edgeAt(i) + rampLength - j) / rampLength, 0.0, 1.0) : (onPlateau(i, j) ? 1.0 : 0.0);
				c += int(std::lround(7.0 * rise));
				_ground.setCorner(i, j, std::min(c, height - 1));
			}
		//every column: rock, a skin of regolith on top, seams of iron rock through the rock
		for (int y = 1; y <= n; y++)
			for (int x = 1; x <= n; x++)
			{
				const int base = _ground.baseOf(x, y);
				_ground.fillColumn(x, y, rock);
				for (int z = std::max(base - 1, 0); z < height; z++)
					if (_ground.cell(x, y, z) != 0)
						_ground.setCell(x, y, z, regolith);
				for (int z = 0; z < base - 1; z++)
					if (smooth(_seed + 7, x + z * 3.7, y - z * 2.3, 3.0) > 0.68)
						_ground.setCell(x, y, z, iron);
			}
		//the cave: in from the cliff's foot, under the plateau, ending in a chamber; a deck high, its floor where the ground
		//in front of the cliff meets the cliff's face (so its mouth opens in the face)
		const double mx = 0.45 * n;
		std::vector<std::pair<double, double>> path;
		for (int k = 0; k <= 40; k++)
		{
			const double t = k / 40.0;
			const double px = mx - t * 0.12 * n + 1.3 * std::sin(t * 5.0);
			const double py = edgeAt(mx) + 1.5 - t * 0.3 * n;
			path.push_back({ px, py });
		}
		int floor = 0;
		{
			//the first tile along it on the plateau, and the top of the ground in front of it: the first tile in front that
			//can be stood on (the ones between are the cliff's foot), so the cave opens at the level of the ground there
			const int mouthX = std::clamp(int(std::lround(mx)), 1, n);
			int mouthY = std::clamp(int(std::lround(edgeAt(mx) + 1.5)), 1, n);
			while (mouthY > 1 && !onPlateau(mouthX, mouthY))
				mouthY--;
			int frontY = std::min(mouthY + 1, n);
			while (frontY < n && !_ground.standable(mouthX, frontY))
				frontY++;
			const std::array<int, 4> front = _ground.topOf(mouthX, frontY);
			floor = *std::max_element(front.begin(), front.end());
		}
		const int roof = floor + terrainTuning::stepsPerDeck;
		for (int y = 1; y <= n; y++)
			for (int x = 1; x <= n; x++)
			{
				double nearest = 1e9, nearMouth = 1e9;
				for (size_t k = 0; k < path.size(); k++)
				{
					const double d = std::hypot(x - path[k].first, y - path[k].second);
					nearest = std::min(nearest, d);
					if (k < 8)
						nearMouth = std::min(nearMouth, d);
				}
				const double toEnd = std::hypot(x - path.back().first, y - path.back().second);
				//(the mouth wider than the tunnel, so the scree at the cliff's foot beside it is cut back and it can be seen)
				if (nearest >= 1.25 && toEnd >= 2.6 && nearMouth >= 2.3)
					continue;
				//under rock only (a roof over it): where the column reaches above the roof. so it runs out through the cliff's
				//face (its mouth), and where the ground is no higher than its roof it is open already
				if (_ground.columnTop(x, y) <= roof)
					continue;
				for (int z = floor; z < roof; z++)
					_ground.setCell(x, y, z, 0);
			}
		_ground.changed();
	}
}
