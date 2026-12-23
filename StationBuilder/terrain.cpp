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
	bottoms.assign(size_t(w) * size_t(d), 0);
	cells.assign(size_t(w) * size_t(d) * size_t(h), 0);
	grounds = { "" };
	cleared.clear();
	clearedMask.clear();
	water = 0.0;
	riverList.clear();
	seaIs = sea();
	rev++;
}

bool terrain::clearDetail(int _x, int _y)
{
	if (!inside(_x, _y))
		return false;
	if (clearedMask.empty())
		clearedMask.assign(size_t(w) * size_t(d), 0);
	char& there = clearedMask[size_t(_y - 1) * size_t(w) + size_t(_x - 1)];
	if (there)
		return false;
	there = 1;
	cleared.push_back({ _x, _y });
	return true;
}

void terrain::setCorner(int _i, int _j, int _height)
{
	if (_i < 0 || _j < 0 || _i > w || _j > d)
		return;
	corners[size_t(_j) * size_t(w + 1) + size_t(_i)] = std::int16_t(std::clamp(_height, 0, h));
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
	return !underWater(_x, _y);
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
	const std::uint8_t* column = cells.data() + cellIndex(_x, _y, 0);
	int z = bottomOf(_x, _y);   //(under its foot is open space, not a cave)
	while (z < top)
	{
		if (column[z] != 0)
		{
			z++;
			continue;
		}
		//an empty run from z: it has rock over it (it is under the column's top)
		const int from = z;
		while (z < top && column[z] == 0)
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

bool terrain::inCave(int _x, int _y, double _height) const
{
	for (int f : caveFloors(_x, _y))
		if (std::abs(double(f) - _height) <= terrainTuning::stepUp + 1e-9)
			return true;
	return false;
}

std::vector<char> terrain::caveAround(int _x, int _y, double _height) const
{
	std::vector<char> mask;
	if (!inCave(_x, _y, _height))
		return mask;
	mask.assign(size_t(w) * size_t(d), 0);
	auto at = [&](int _tx, int _ty) -> char& { return mask[size_t(_ty - 1) * size_t(w) + size_t(_tx - 1)]; };
	//its floors, tile to tile: each step onto a cave floor of the next tile within stepUp of this one's
	std::vector<char> floorSeen(size_t(w) * size_t(d), 0);
	struct step { int x, y; int floor; };
	std::vector<step> todo;
	int start = 0;
	for (int f : caveFloors(_x, _y))
		if (std::abs(double(f) - _height) <= terrainTuning::stepUp + 1e-9)
			start = f;
	todo.push_back({ _x, _y, start });
	floorSeen[size_t(_y - 1) * size_t(w) + size_t(_x - 1)] = 1;
	std::vector<std::pair<int, int>> floors;
	while (!todo.empty())
	{
		const step s = todo.back();
		todo.pop_back();
		floors.push_back({ s.x, s.y });
		const int ways[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
		for (const auto& way : ways)
		{
			const int nx = s.x + way[0], ny = s.y + way[1];
			if (!inside(nx, ny) || floorSeen[size_t(ny - 1) * size_t(w) + size_t(nx - 1)])
				continue;
			for (int f : caveFloors(nx, ny))
				if (std::abs(f - s.floor) <= int(terrainTuning::stepUp + 1e-9))
				{
					floorSeen[size_t(ny - 1) * size_t(w) + size_t(nx - 1)] = 1;
					todo.push_back({ nx, ny, f });
					break;
				}
		}
	}
	//its floors, and the rock round them (its walls)
	for (const auto& [fx, fy] : floors)
		for (int dy = -1; dy <= 1; dy++)
			for (int dx = -1; dx <= 1; dx++)
				if (inside(fx + dx, fy + dy))
					at(fx + dx, fy + dy) = 1;
	return mask;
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

bool terrain::solidWithin(int _x, int _y, int _from, int _to) const
{
	for (int z = std::max(_from, 0); z < std::min(_to, h); z++)
		if (cell(_x, _y, z) != 0)
			return true;
	return false;
}

void terrain::setBottom(int _x, int _y, int _z)
{
	if (!inside(_x, _y))
		return;
	bottoms[size_t(_y - 1) * size_t(w) + size_t(_x - 1)] = std::int16_t(std::clamp(_z, 0, h));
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
	const char magic[8] = { 'S', 'B', 'T', 'E', 'R', 'R', '2', '\n' };
	const char detailMark[4] = { 'D', 'E', 'T', '1' };
	const char waterMark[4] = { 'W', 'A', 'T', '1' };
	const char riverMark[4] = { 'R', 'I', 'V', '1' };
	const char seaMark[4] = { 'S', 'E', 'A', '1' };
	const char magicBefore[8] = { 'S', 'B', 'T', 'E', 'R', 'R', '1', '\n' };   //(before the columns' feet were kept)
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
	for (std::int16_t b : bottoms)
		putU32(out, std::uint32_t(std::uint16_t(b)));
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
	//(after everything the file had before, so a game from before this reads it too)
	out.write(detailMark, sizeof(detailMark));
	putU32(out, detail);
	putU32(out, std::uint32_t(cleared.size()));
	for (const sf::Vector2i& t : cleared)
	{
		putU32(out, std::uint32_t(t.x));
		putU32(out, std::uint32_t(t.y));
	}
	out.write(waterMark, sizeof(waterMark));
	putU32(out, std::uint32_t(std::lround(water * 100.0)));
	//(in 64ths of a tile, moved up 1024 tiles: a path runs on past the edges)
	out.write(riverMark, sizeof(riverMark));
	putU32(out, std::uint32_t(riverList.size()));
	for (const river& r : riverList)
	{
		putU32(out, std::uint32_t(std::lround(r.half * 64.f)));
		putU32(out, std::uint32_t(r.path.size()));
		for (const sf::Vector2f& p : r.path)
		{
			putU32(out, std::uint32_t(std::lround((p.x + 1024.f) * 64.f)));
			putU32(out, std::uint32_t(std::lround((p.y + 1024.f) * 64.f)));
		}
	}
	out.write(seaMark, sizeof(seaMark));
	putU32(out, seaIs.on ? 1u : 0u);
	putU32(out, std::uint32_t(std::lround((seaIs.way.x + 1.f) * 10000.f)));
	putU32(out, std::uint32_t(std::lround((seaIs.way.y + 1.f) * 10000.f)));
	putU32(out, std::uint32_t(std::lround((seaIs.from + 1024.f) * 64.f)));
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
	const bool read = bool(in.read(head, 8));
	const bool before = read && std::equal(head, head + 8, magicBefore);
	if (!read || (!before && !std::equal(head, head + 8, magic)))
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
	std::vector<std::int16_t> newBottoms(size_t(nw) * size_t(nd), 0);
	if (!before)
		for (std::int16_t& b : newBottoms)
		{
			std::uint32_t v = 0;
			if (!getU32(in, v))
			{
				_error = _file + ": its columns' feet are cut short";
				return false;
			}
			b = std::int16_t(std::uint16_t(v));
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
	bottoms = newBottoms;
	cells = newCells;
	cleared.clear();
	clearedMask.clear();
	//what lies on it. a file with none of that: placed by the lie of its first row, so it is the same each time
	detail = 0;
	for (int i = 0; i <= w; i++)
		detail = (detail * 31u + std::uint32_t(corner(i, 0))) % 9973u;
	char mark[4];
	std::uint32_t number = 0, count = 0;
	if (in.read(mark, 4) && std::equal(mark, mark + 4, detailMark) && getU32(in, number) && getU32(in, count))
	{
		detail = number;
		std::uint32_t x = 0, y = 0;
		for (std::uint32_t k = 0; k < count && getU32(in, x) && getU32(in, y); k++)
			clearDetail(int(x), int(y));
	}
	water = 0.0;
	if (in.read(mark, 4) && std::equal(mark, mark + 4, waterMark) && getU32(in, number))
		water = number / 100.0;
	riverList.clear();
	if (in.read(mark, 4) && std::equal(mark, mark + 4, riverMark) && getU32(in, number))
		for (std::uint32_t k = 0; k < number && k < 64; k++)
		{
			std::uint32_t half = 0, x = 0, y = 0;
			river r;
			if (!getU32(in, half) || !getU32(in, count))
				break;
			r.half = float(half) / 64.f;
			for (std::uint32_t i = 0; i < count && getU32(in, x) && getU32(in, y); i++)
				r.path.push_back(sf::Vector2f(float(x) / 64.f - 1024.f, float(y) / 64.f - 1024.f));
			riverList.push_back(r);
		}
	seaIs = sea();
	std::uint32_t wayX = 0, wayY = 0, from = 0;
	if (in.read(mark, 4) && std::equal(mark, mark + 4, seaMark) && getU32(in, number) && getU32(in, wayX) && getU32(in, wayY) && getU32(in, from) && number != 0)
		seaIs = { true, sf::Vector2f(float(wayX) / 10000.f - 1.f, float(wayY) / 10000.f - 1.f), float(from) / 64.f - 1024.f };
	rev++;
	return true;
}

float terrain::seaAt(double _x, double _y) const
{
	if (!seaIs.on)
		return 0.f;
	const double out = (_x - w * 0.5) * seaIs.way.x + (_y - d * 0.5) * seaIs.way.y - seaIs.from;
	return float(std::clamp((out + 5.0) / 6.0, 0.0, 1.0));
}

void terrain::river::nearest(double _x, double _y, double& _along, double& _off) const
{
	_along = 0.0;
	_off = 1e6;
	double run = 0.0, best = 1e18;
	for (size_t k = 1; k < path.size(); k++)
	{
		const double ax = path[k - 1].x, ay = path[k - 1].y, dx = path[k].x - ax, dy = path[k].y - ay;
		const double length = std::hypot(dx, dy);
		if (length <= 0.0)
			continue;
		const double t = std::clamp(((_x - ax) * dx + (_y - ay) * dy) / (length * length), 0.0, 1.0);
		const double ox = _x - ax - dx * t, oy = _y - ay - dy * t, d = ox * ox + oy * oy;
		if (d < best)
		{
			best = d;
			_along = run + t * length;
			_off = dx * oy - dy * ox < 0.0 ? -std::sqrt(d) : std::sqrt(d);
		}
		run += length;
	}
}

bool terrain::sameAs(const terrain& _other) const
{
	return w == _other.w && d == _other.d && h == _other.h && grounds == _other.grounds && corners == _other.corners && bottoms == _other.bottoms &&
		cells == _other.cells && std::abs(water - _other.water) < 0.01 && seaIs.on == _other.seaIs.on;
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
		_ground.setDetailSeed(_seed);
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

	asteroidShape asteroid(terrain& _ground, std::uint32_t _seed, int _across, const std::vector<std::pair<std::string, double>>& _rocks)
	{
		asteroidShape shape;
		const int across = std::clamp(_across, 3, 60);
		const double radius = across * 0.5;
		const double pi = 3.14159265358979;
		//how rough: from a smooth dome to a knobbly lump, about evenly
		shape.roughness = unit(_seed, 1, 1);
		const double rough = shape.roughness;
		//its top over its rim and its underside under it, at the middle (half steps: a tile is 2 m, a half step about 1.5 m,
		//so a round rock rises and hangs about its radius in half steps)
		const double above = radius * (0.85 + 0.4 * unit(_seed, 2, 1)) * (1.0 - 0.25 * rough);
		const double below = radius * (0.75 + 0.3 * unit(_seed, 3, 1));
		//knobs on the rougher ones: peaks rising out of the dome
		struct knob { double x, y, spread, rise; };
		std::vector<knob> knobs;
		shape.knobs = rough < 0.35 ? 0 : 1 + int(rough * 3.0 * unit(_seed, 4, 1) + rough * 1.5);
		const int n = across + 4;
		const double mid = (n + 1) * 0.5;   //(tiles' middles at whole numbers; corner i, j at i + 0.5, j + 0.5)
		for (int k = 0; k < shape.knobs; k++)
		{
			const double angle = 2.0 * pi * unit(_seed, 5, k), out = radius * 0.6 * std::sqrt(unit(_seed, 6, k));
			knobs.push_back({ mid + std::cos(angle) * out, mid + std::sin(angle) * out, radius * (0.16 + 0.14 * unit(_seed, 7, k)), 2.0 + 3.5 * unit(_seed, 8, k) });
		}
		//its edge wanders round it: a few bumps, more and bigger the rougher it is
		const double p1 = 6.3 * unit(_seed, 9, 1), p2 = 6.3 * unit(_seed, 9, 2), p3 = 6.3 * unit(_seed, 9, 3);
		const double wander = 0.05 + 0.22 * rough;
		auto edgeAt = [&](double _angle) {
			return radius * (1.0 + wander * (0.6 * std::sin(3.0 * _angle + p1) + 0.4 * std::sin(5.0 * _angle + p2)) + 0.1 * rough * std::sin(9.0 * _angle + p3));
		};
		//how far out a point on the grid is: 0 its middle, 1 its edge
		auto out = [&](double _x, double _y) {
			const double dx = _x - mid, dy = _y - mid;
			return std::sqrt(dx * dx + dy * dy) / edgeAt(std::atan2(dy, dx));
		};
		double highestKnob = 0.0;
		for (const knob& k : knobs)
			highestKnob = std::max(highestKnob, k.rise);
		shape.rim = int(std::ceil(below)) + 2;
		const int height = shape.rim + int(std::ceil(above + highestKnob + 2.0)) + 2;
		_ground.create(n, n, height);
		_ground.setDetailSeed(_seed);
		//the top: the corners over the rim (a dome, its knobs, bumps)
		for (int j = 0; j <= n; j++)
			for (int i = 0; i <= n; i++)
			{
				const double x = i + 0.5, y = j + 0.5, r = out(x, y);
				double rise = 0.0;
				if (r < 1.0)
				{
					rise = above * std::sqrt(1.0 - r * r);
					for (const knob& k : knobs)
					{
						const double dx = x - k.x, dy = y - k.y;
						rise += k.rise * std::exp(-(dx * dx + dy * dy) / (k.spread * k.spread)) * std::min(1.0, (1.0 - r) * 4.0);
					}
					rise += rough * (1.6 * (smooth(_seed + 11, x, y, 2.2) - 0.5) + 0.8 * (smooth(_seed + 12, x, y, 1.1) - 0.5));
				}
				_ground.setCorner(i, j, shape.rim + std::max(0, int(std::lround(rise))));
			}
		//what it is made of: its body the largest share
		std::vector<std::pair<std::string, double>> rocks;
		for (const auto& [key, share] : _rocks)
			if (!key.empty() && share > 0.0)
				rocks.push_back({ key, share });
		if (rocks.empty())
			rocks.push_back({ "rock", 1.0 });
		std::stable_sort(rocks.begin(), rocks.end(), [](const auto& _a, const auto& _b) { return _a.second > _b.second; });
		const std::uint8_t body = _ground.groundNumber(rocks[0].first);
		//the columns: tiles whose middle is inside its edge, each from its foot (the underside, hanging under the rim,
		//deepest in the middle) up to its top
		for (int y = 1; y <= n; y++)
			for (int x = 1; x <= n; x++)
			{
				const double r = out(x, y);
				if (r >= 1.0)
					continue;
				double under = below * std::sqrt(1.0 - r * r) + rough * 1.4 * (smooth(_seed + 21, x, y, 2.0) - 0.5);
				under = std::max(under, 1.0);
				const int foot = std::max(shape.rim - int(std::lround(under)), 0);
				_ground.setBottom(x, y, foot);
				_ground.fillColumn(x, y, body, foot);
			}
		//the other grounds: each in clusters through it (seams), about its share of the cells, more or less
		struct place { int x, y, z; };
		std::vector<place> solid;
		for (int y = 1; y <= n; y++)
			for (int x = 1; x <= n; x++)
				for (int z = _ground.bottomOf(x, y); z < _ground.columnTop(x, y); z++)
					if (_ground.cell(x, y, z) != 0)
						solid.push_back({ x, y, z });
		double total = 0.0;
		for (const auto& r : rocks)
			total += r.second;
		std::vector<bool> taken(solid.size(), false);
		for (size_t i = 1; i < rocks.size(); i++)
		{
			const std::uint8_t g = _ground.groundNumber(rocks[i].first);
			const double share = rocks[i].second / total * (0.4 + 1.2 * unit(_seed, 31, int(i)));
			const size_t count = size_t(std::lround(share * double(solid.size())));
			std::vector<std::pair<double, size_t>> order;
			const std::uint32_t s = _seed + 41 * std::uint32_t(i);
			for (size_t c = 0; c < solid.size(); c++)
				if (!taken[c])
					order.push_back({ smooth(s, solid[c].x + solid[c].z * 1.7, solid[c].y - solid[c].z * 1.3, 2.5), c });
			std::sort(order.begin(), order.end(), [](const auto& _a, const auto& _b) { return _a.first > _b.first; });
			for (size_t k = 0; k < count && k < order.size(); k++)
			{
				const place& c = solid[order[k].second];
				_ground.setCell(c.x, c.y, c.z, g);
				taken[order[k].second] = true;
			}
		}
		//now and then a cave: a tunnel a deck high running in from its edge past its middle, at its rim, where there is
		//rock over it and under it
		if (across >= 8 && unit(_seed, 51, 1) < 0.15)
		{
			const int floor = shape.rim - 1, roof = floor + terrainTuning::headroom;
			const double angle = 2.0 * pi * unit(_seed, 52, 1);
			const double sx = mid + std::cos(angle) * radius * 1.1, sy = mid + std::sin(angle) * radius * 1.1;
			const double ex = mid - std::cos(angle) * radius * 0.25, ey = mid - std::sin(angle) * radius * 0.25;
			std::vector<std::pair<double, double>> path;
			for (int k = 0; k <= 30; k++)
			{
				const double t = k / 30.0, bend = 1.2 * std::sin(t * pi * (1.0 + unit(_seed, 53, 1)));
				path.push_back({ sx + (ex - sx) * t - std::sin(angle) * bend, sy + (ey - sy) * t + std::cos(angle) * bend });
			}
			auto onPath = [&](int _x, int _y) {
				double nearest = 1e9;
				for (const auto& [px, py] : path)
					nearest = std::min(nearest, std::hypot(_x - px, _y - py));
				return nearest < 1.0;
			};
			//where it runs in at the edge the rock is thin (its top at the rim, its underside just under it), and would seal
			//its mouth: there it is made thick enough, rock under its floor and a lip over its roof (the corners raised, and
			//the columns round them filled up to their new tops)
			std::vector<std::pair<int, int>> thickened;
			for (int y = 1; y <= n; y++)
				for (int x = 1; x <= n; x++)
				{
					if (!_ground.hasGround(x, y) || !onPath(x, y))
						continue;
					if (_ground.bottomOf(x, y) >= floor)
					{
						for (int z = floor - 1; z < _ground.bottomOf(x, y); z++)
							_ground.setCell(x, y, z, body);
						_ground.setBottom(x, y, floor - 1);
					}
					if (_ground.columnTop(x, y) <= roof)
					{
						for (int j = y - 1; j <= y; j++)
							for (int i = x - 1; i <= x; i++)
								_ground.setCorner(i, j, std::max(_ground.corner(i, j), roof + 1));
						thickened.push_back({ x, y });
					}
				}
			for (const auto& [tx, ty] : thickened)
				for (int y = ty - 1; y <= ty + 1; y++)
					for (int x = tx - 1; x <= tx + 1; x++)
					{
						if (!_ground.hasGround(x, y))
							continue;
						const std::array<int, 4> top = _ground.topOf(x, y);
						const int newTop = std::min(*std::max_element(top.begin(), top.end()), _ground.height());
						for (int z = _ground.columnTop(x, y); z < newTop; z++)
							_ground.setCell(x, y, z, body);
					}
			int carved = 0;
			for (int y = 1; y <= n; y++)
				for (int x = 1; x <= n; x++)
				{
					if (!onPath(x, y) || _ground.bottomOf(x, y) >= floor || _ground.columnTop(x, y) <= roof)
						continue;
					for (int z = floor; z < roof; z++)
					{
						carved += _ground.cell(x, y, z) != 0;
						_ground.setCell(x, y, z, 0);
					}
				}
			shape.cave = carved > 0;
		}
		_ground.changed();
		return shape;
	}

	siteMade site(terrain& _ground, std::uint32_t _seed, const siteShape& _shape)
	{
		siteMade made;
		const int n = std::max(_shape.size, 24);
		const int height = std::max(_shape.height, 8);
		_ground.create(n, n, height);
		_ground.setDetailSeed(_seed);
		const std::uint8_t top = _ground.groundNumber(_shape.top.empty() ? "regolith" : _shape.top);
		const std::uint8_t rock = _ground.groundNumber(_shape.rock.empty() ? "rock" : _shape.rock);
		const std::uint8_t shore = _shape.water > 0.0 && !_shape.shore.empty() ? _ground.groundNumber(_shape.shore) : top;
		const double hills = std::clamp(_shape.hills, 0.0, 1.0), plateaus = std::clamp(_shape.plateaus, 0.0, 1.0);
		const double middle = n * 0.5;
		const int flatR = std::clamp(_shape.flatRadius, 0, n / 3);
		//the lie of the land at a corner: rolling noise over a few scales, scaled by how hilly it is
		auto rolling = [&](double _x, double _y) {
			const double f = 0.5 * smooth(_seed + 1, _x, _y, 26.0) + 0.25 * smooth(_seed + 2, _x, _y, 12.0) + 0.15 * smooth(_seed + 3, _x, _y, 6.0) +
				0.1 * smooth(_seed + 4, _x, _y, 3.0);
			return std::clamp((f - 0.2) / 0.6, 0.0, 1.0);
		};
		//the mesas: where a slow noise runs high, raised with a cliff round it; where it runs higher still, a second tier
		auto mesa = [&](double _x, double _y) {
			const double m = 0.75 * smooth(_seed + 9, _x, _y, 34.0) + 0.25 * smooth(_seed + 10, _x, _y, 9.0);
			const double first = 1.0 - plateaus * 0.55, second = 1.0 - plateaus * 0.25;
			return (m > first ? 7 : 0) + (m > second ? 6 : 0);
		};
		const double rise = 2.0 + hills * height * 0.4;
		//the flat ground's height: the land at the middle, to a whole deck
		//water: its level such that the share asked for is under it, wherever the land is low, and the middle over it
		const bool wet = _shape.water > 0.0;
		const double lift = wet ? 5.0 : 0.0;   //(room under the land for its lakes)
		double level = 0.0;
		if (wet)
		{
			std::vector<double> lie;
			for (int j = 0; j <= n; j += 2)
				for (int i = 0; i <= n; i += 2)
					lie.push_back(2.0 + lift + rolling(i, j) * rise + mesa(i, j));
			const auto at = lie.begin() + std::ptrdiff_t(std::min(_shape.water, 0.9) * double(lie.size() - 1));
			std::nth_element(lie.begin(), at, lie.end());
			level = _shape.sea == 2 ? 8.6 : std::floor(*at) + 0.6;
			_ground.setWaterLevel(level);
		}
		//a lake close by the middle, whatever the land: seen from where ships land
		const double lakeWay = unit(_seed, 71, 0) * 6.2831853, lakeRadius = 11.0 + 5.0 * unit(_seed, 72, 0), lakeOff = flatR + 5.0 + lakeRadius;
		const double lakeX = middle + std::cos(lakeWay) * lakeOff, lakeY = middle + std::sin(lakeWay) * lakeOff;
		//its rivers: winding from edge to edge at right angles to the way to the lake, the first through it, the others past
		//the far side of the middle. straighter near the middle, so none comes into the flat ground there
		for (int k = 0; wet && _shape.sea == 0 && k < _shape.rivers; k++)
		{
			terrain::river r;
			r.half = float(2.0 + 0.8 * unit(_seed, 75, k));
			const double side = k == 0 ? 0.0 : (k % 2 ? -1.0 : 1.0) * (24.0 + 34.0 * ((k + 1) / 2) + 14.0 * unit(_seed, 76, k));
			const double off = k == 0 ? lakeOff : side;
			const double turn = k == 0 ? 0.0 : 0.5 * (unit(_seed, 77, k) - 0.5), flow = unit(_seed, 78, k) < 0.5 ? -1.0 : 1.0;
			const double ox = std::cos(lakeWay), oy = std::sin(lakeWay), ax = -std::sin(lakeWay + turn) * flow, ay = std::cos(lakeWay + turn) * flow;
			for (double s = -n * 0.85; s <= n * 0.85; s += 2.0)
			{
				const double wind = std::clamp(std::abs(s) / 30.0, 0.0, 1.0);
				const double m = wind * (44.0 * (smooth(_seed + 79 + std::uint32_t(k), s + 1000.0, 0.5, 38.0) - 0.5) + 14.0 * (smooth(_seed + 89 + std::uint32_t(k), s + 1000.0, 0.5, 15.0) - 0.5));
				r.path.push_back(sf::Vector2f(float(middle + ox * (off + m) + ax * s), float(middle + oy * (off + m) + ay * s)));
			}
			//(smoothed, so it has no corners)
			for (int pass = 0; pass < 3; pass++)
			{
				const std::vector<sf::Vector2f> was = r.path;
				for (size_t i = 1; i + 1 < was.size(); i++)
					r.path[i] = (was[i - 1] + was[i] * 2.f + was[i + 1]) * 0.25f;
			}
			_ground.addRiver(r);
		}
		//a river's bed, and its valley: the land no higher than its sides, which steepen away from it
		auto valley = [&](double _x, double _y, double _h) {
			for (const terrain::river& r : _ground.rivers())
			{
				double along = 0.0, away = 0.0;
				r.nearest(_x, _y, along, away);
				away = std::abs(away);
				const double half = r.half * (0.85 + 0.5 * smooth(_seed + 99, along, 3.5, 9.0)), out = away - half;
				if (out < 0.0)
					_h = std::min(_h, level - 0.6 - 2.6 * (1.0 - (away / half) * (away / half)));
				else if (out < 24.0)
					_h = std::min(_h, level + 0.55 * out + 0.06 * out * out);
			}
			return _h;
		};
		//the sea: a coast winding across the ground, no nearer the middle than coastOff, with a beach, and a few stacks of
		//rock standing off it; or islands, one of them round the middle
		const double coastOff = flatR + 9.0;
		struct isle { double x, y, radius; };
		std::vector<isle> isles, stacks;
		if (wet && _shape.sea == 1)
		{
			_ground.setSea({ true, sf::Vector2f(float(std::cos(lakeWay)), float(std::sin(lakeWay))), float(coastOff) });
			for (int k = 0; k < 6; k++)
			{
				const double along = (unit(_seed, 111, k) - 0.5) * n * 0.9, out = coastOff + 20.0 + 24.0 * unit(_seed, 112, k);
				stacks.push_back({ middle + std::cos(lakeWay) * out - std::sin(lakeWay) * along, middle + std::sin(lakeWay) * out + std::cos(lakeWay) * along, 1.8 + 2.0 * unit(_seed, 113, k) });
			}
		}
		if (wet && _shape.sea == 2)
		{
			_ground.setSea({ true, sf::Vector2f(), -1000.f });
			isles.push_back({ middle, middle, flatR + 20.0 });
			for (int k = 0; k < 90 && isles.size() < 16; k++)
			{
				const isle i{ n * (0.04 + 0.92 * unit(_seed, 114, k)), n * (0.04 + 0.92 * unit(_seed, 115, k)), 9.0 + 19.0 * std::pow(unit(_seed, 116, k), 1.6) };
				bool clear = true;
				for (const isle& o : isles)
					clear = clear && std::hypot(i.x - o.x, i.y - o.y) > (i.radius + o.radius) * 0.95 + 3.0;
				if (clear)
					isles.push_back(i);
			}
		}
		//(tiles inland of the shore, less than 0 out at sea) into a height: the bed falls away, a beach rises to the land
		auto shored = [&](double _inland, double _h) {
			if (_inland < 0.0)
				return level - 0.4 - 7.0 * (1.0 - std::exp(_inland / 16.0));
			return std::min(std::max(_h, level + std::min(0.35 * _inland, 3.4)), level + 0.28 * _inland + 0.035 * _inland * _inland);
		};
		auto watered = [&](double _x, double _y, double _h) {
			if (!wet)
				return _h;
			if (_shape.sea == 1)
			{
				const double dx = _x - middle, dy = _y - middle, out = dx * std::cos(lakeWay) + dy * std::sin(lakeWay), along = dy * std::cos(lakeWay) - dx * std::sin(lakeWay);
				const double shoreAt = coastOff + 16.0 * smooth(_seed + 101, along + 1000.0, 0.5, 30.0) + 7.0 * smooth(_seed + 102, along + 1000.0, 0.5, 9.0) + 3.0 * smooth(_seed + 103, _x, _y, 4.0);
				for (const isle& s : stacks)
					if (std::hypot(_x - s.x, _y - s.y) < s.radius && out > shoreAt + 5.0)
						return level + 5.0 + 4.0 * smooth(_seed + 104, _x, _y, 3.0);
				if (out > coastOff - 20.0)
					return shored(shoreAt - out, _h);
			}
			if (_shape.sea == 2)
			{
				double inland = -1e9;
				const double rough = 0.62 * smooth(_seed + 105, _x, _y, 12.0) + 0.38 * smooth(_seed + 106, _x, _y, 5.0);
				for (const isle& i : isles)
					inland = std::max(inland, i.radius * (0.72 + 0.56 * rough) - std::hypot(_x - i.x, _y - i.y));
				return shored(inland, _h);
			}
			const double d = (_shape.sea ? 1000.0 : 0.0) + std::hypot(_x - lakeX, _y - lakeY) + 9.0 * (smooth(_seed + 73, _x, _y, 7.0) - 0.5);
			const double t = std::clamp((lakeRadius - d) / 7.0 + 0.5, 0.0, 1.0);
			_h += (level - 5.0 - _h) * t * t * (3.0 - 2.0 * t);
			return valley(_x, _y, _h < level ? level - (level - _h) * 1.5 : _h);   //(deeper than the land is high)
		};
		const int flatAt = [&] {
			if (wet)
				return std::min(int(std::ceil((level + 0.9) / terrainTuning::stepsPerDeck)) * terrainTuning::stepsPerDeck, height - 4);
			const int h = 2 + int(std::lround(rolling(middle, middle) * rise)) + mesa(middle, middle);
			return std::clamp((h / terrainTuning::stepsPerDeck) * terrainTuning::stepsPerDeck, terrainTuning::stepsPerDeck, height - 4);
		}();
		made.flatHeight = flatAt;
		//the large craters: a bowl with a raised rim, a few tiles across to about twenty
		struct crater { double x, y, radius; };
		std::vector<crater> craters;
		for (int k = 0; k < _shape.craters * 4 && int(craters.size()) < _shape.craters; k++)
		{
			const double r = 4.0 + 8.0 * std::pow(unit(_seed, 61, k), 2.0);
			const crater c{ r * 1.5 + unit(_seed, 62, k) * (n - r * 3.0), r * 1.5 + unit(_seed, 63, k) * (n - r * 3.0), r };
			if (std::hypot(c.x - middle, c.y - middle) > flatR + 2.0 + r * 1.5)
				craters.push_back(c);
		}
		auto cratered = [&](double _x, double _y) {
			double lift = 0.0;
			for (const crater& c : craters)
			{
				const double d = std::hypot(_x - c.x, _y - c.y) / c.radius, deep = 1.5 + c.radius * 0.45;
				if (d < 1.0)
					lift += (d * d * 1.25 - 1.0) * deep + (d > 0.9 ? 0.4 : 0.0);
				else if (d < 1.5)
					lift += 1.6 * (1.5 - d) * 2.0 * 0.8;
			}
			return lift;
		};
		for (int j = 0; j <= n; j++)
			for (int i = 0; i <= n; i++)
			{
				double h = watered(i, j, 2.0 + lift + rolling(i, j) * rise + mesa(i, j)) + cratered(i, j);
				//round the middle: flat, then easing back to the land over a few tiles
				const double d = std::hypot(i - middle, j - middle);
				if (d <= flatR)
					h = flatAt;
				else if (d < flatR + 8.0)
				{
					const double t = (d - flatR) / 8.0;
					h = flatAt + (h - flatAt) * t * t * (3.0 - 2.0 * t);
				}
				_ground.setCorner(i, j, std::clamp(int(std::lround(h)), 1, height - 2));
			}
		//every column: rock, its top's skin over it, seams of the other grounds through the rock
		std::vector<std::pair<std::uint8_t, double>> seams;
		for (const auto& [key, share] : _shape.seams)
			if (share > 0.0)
				seams.push_back({ _ground.groundNumber(key), share });
		for (int y = 1; y <= n; y++)
			for (int x = 1; x <= n; x++)
			{
				const int base = _ground.baseOf(x, y);
				_ground.fillColumn(x, y, rock);
				for (int z = 0; z < base - _shape.topDepth; z++)
					for (size_t k = 0; k < seams.size(); k++)
						if (smooth(_seed + 31 + std::uint32_t(k) * 7, x + z * 3.7, y - z * 2.3, 3.5) > 1.0 - seams[k].second * 0.9)
						{
							_ground.setCell(x, y, z, seams[k].first);
							break;
						}
				//(its top's skin; at the water's edge and under it, the shore's)
				const std::array<int, 4> c = _ground.topOf(x, y);
				const bool atWater = wet && double(base) < level + (_ground.seaAt(x - 0.5, y - 0.5) > 0.0 ? 1.0 : 0.0) && double(*std::max_element(c.begin(), c.end())) < level + 2.5;
				const std::uint8_t skin = atWater ? shore : top;
				for (int z = std::max(base - _shape.topDepth, 0); z < height; z++)
					if (_ground.cell(x, y, z) != 0)
						_ground.setCell(x, y, z, skin);
			}
		//caves: in from the foot of a cliff, under the higher ground, a deck high, ending in a chamber. a cliff tile: one
		//whose corners are more than maxRise apart, beside lower ground it can be walked in from
		std::vector<std::pair<int, int>> cliffs;
		for (int y = 3; y <= n - 2; y++)
			for (int x = 3; x <= n - 2; x++)
			{
				if (std::hypot(x - middle, y - middle) < flatR + 10.0)
					continue;
				const std::array<int, 4> c = _ground.cornersOf(x, y);
				if (*std::max_element(c.begin(), c.end()) - *std::min_element(c.begin(), c.end()) > terrainTuning::maxRise + 2)
					cliffs.push_back({ x, y });
			}
		for (int k = 0; k < _shape.caves && !cliffs.empty(); k++)
		{
			const auto [cx, cy] = cliffs[size_t(unit(_seed, 41, k) * double(cliffs.size())) % cliffs.size()];
			//the way in: towards the higher side; the floor: the lower side's top there
			const int ways[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
			int best = -1, bestRise = 0;
			for (int w = 0; w < 4; w++)
			{
				const int r = _ground.baseOf(cx + ways[w][0], cy + ways[w][1]) - _ground.baseOf(cx - ways[w][0], cy - ways[w][1]);
				if (r > bestRise)
				{
					bestRise = r;
					best = w;
				}
			}
			if (best < 0)
				continue;
			const int dx = ways[best][0], dy = ways[best][1];
			const std::array<int, 4> front = _ground.topOf(cx - dx, cy - dy);
			const int floor = *std::max_element(front.begin(), front.end());
			if (double(floor) < level)
				continue;   //(it would be flooded)
			const int roof = floor + terrainTuning::headroom;
			const int length = 8 + int(unit(_seed, 43, k) * 9.0);
			bool carved = false;
			double px = cx, py = cy;
			for (int s = 0; s <= length; s++)
			{
				const double wiggle = 0.6 * std::sin(s * 0.7 + k);
				px = cx + dx * s + (dy != 0 ? wiggle : 0.0);
				py = cy + dy * s + (dx != 0 ? wiggle : 0.0);
				const double radius = s == length ? 2.3 : 1.0;
				for (int y = int(py - radius) - 1; y <= int(py + radius) + 1; y++)
					for (int x = int(px - radius) - 1; x <= int(px + radius) + 1; x++)
					{
						if (!_ground.inside(x, y) || std::hypot(x - px, y - py) > radius || _ground.baseOf(x, y) <= roof)
							continue;
						for (int z = floor; z < roof; z++)
							_ground.setCell(x, y, z, 0);
						carved = true;
					}
			}
			made.caves += carved;
		}
		_ground.changed();
		return made;
	}

}
