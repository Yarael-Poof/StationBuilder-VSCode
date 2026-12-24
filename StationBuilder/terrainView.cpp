#include "terrainView.h"
#include "isometricLevel.h"
#include "tileCatalogue.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <map>
#include <tuple>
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

//a ground's art: its colours, and beside them its normals (_normal.png), which lie as the colours do
namespace terrainArt
{
	const int width = 1088, height = 888;                     //a ground's part of the sheet
	const int stoneTall = 128, shortTall = 64;                //its stones' cells: a file 64 px shorter has short ones
	const int across = 16;                                    //tiles before its top and faces repeat
	const int facesAt = 544, cratersAt = 664, stonesAt = 760; //its top is from 0: a screenful of ground, seen as the game sees it
	const int craters = 5, stones = 16;                       //3 x 3 tiles each; 68 px wide each, small to large
	const sf::Vector2f stoneFoot(34.f, 111.5f);                //where a stone stands in its cell

	struct sheets
	{
		std::map<std::string, int> places;   //by the ground's key
		std::uint64_t generation = 0;
		bool listed = false, loaded = false;
		sf::Texture colours, normals, ripples;
		std::map<int, std::array<sf::FloatRect, size_t(stones)>> drawn;   //by place: what of each stone's cell isn't empty
	};
	sheets& all()
	{
		static sheets s;
		return s;
	}
	std::string fileOf(const std::string& _key) { return "tiles/terrain/" + _key + ".png"; }
	std::string normalsOf(const std::string& _key) { return "tiles/terrain/" + _key + "_normal.png"; }
	//which grounds have art (looked for again when the content is loaded again)
	const std::map<std::string, int>& places()
	{
		sheets& s = all();
		if (s.listed && s.generation == catalogueGeneration())
			return s.places;
		s.listed = true;
		s.loaded = false;
		s.generation = catalogueGeneration();
		s.places.clear();
		for (const groundInfo& g : groundCatalogue())
			if (std::filesystem::exists(fileOf(g.key)) && std::filesystem::exists(normalsOf(g.key)))
			{
				const int place = int(s.places.size());
				s.places[g.key] = place;
			}
		return s.places;
	}
	void load()
	{
		const std::map<std::string, int>& where = places();
		sheets& s = all();
		if (s.loaded)
			return;
		s.loaded = true;
		sf::Image colours, normals;
		const unsigned grainAt = unsigned(where.size()) * height;
		const sf::Image grain = terrainMesh::grain().copyToImage();
		colours.create(width, grainAt + grain.getSize().y, sf::Color(sf::Uint8(grainLevel), sf::Uint8(grainLevel), sf::Uint8(grainLevel)));
		normals.create(width, grainAt + grain.getSize().y, sf::Color(128, 238, 191, 0));
		for (const auto& [key, place] : where)
		{
			sf::Image a, b;
			if (!a.loadFromFile(fileOf(key)) || !b.loadFromFile(normalsOf(key)) || a.getSize().x != unsigned(width) ||
				(a.getSize().y != unsigned(height) && a.getSize().y != unsigned(height - shortTall)) || b.getSize() != a.getSize())
			{
				std::cout << "[TERRAIN] " << fileOf(key) << " and its normals should both be " << width << " x " << height << " px, or " << height - shortTall << " with short stones" << std::endl;
				continue;
			}
			const unsigned at = unsigned(place * height), stonesTall = a.getSize().y - unsigned(stonesAt);
			for (auto& [into, from, bare] : { std::make_tuple(&colours, &a, sf::Color::Transparent), std::make_tuple(&normals, &b, sf::Color(128, 238, 191, 0)) })
			{
				for (unsigned y = unsigned(stonesAt); y < unsigned(height); y++)
					for (unsigned x = 0; x < unsigned(width); x++)
						into->setPixel(x, at + y, bare);
				into->copy(*from, 0, at, sf::IntRect(0, 0, width, stonesAt));
				//(short cells stand at the foot of tall ones)
				into->copy(*from, 0, at + unsigned(height) - stonesTall, sf::IntRect(0, stonesAt, width, int(stonesTall)));
			}
		}
		//what of each stone's cell has anything in it (and 2 px round that): only that is drawn. a cell is mostly empty, and
		//in a wood several lie over each pixel
		s.drawn.clear();
		for (const auto& [key, place] : where)
			for (int k = 0; k < stones; k++)
			{
				int left = 68, top = stoneTall, right = -1, bottom = -1;
				for (int y = 0; y < stoneTall; y++)
					for (int x = 0; x < 68; x++)
						if (colours.getPixel(unsigned(k * 68 + x), unsigned(place * height + stonesAt + y)).a > 0)
						{
							left = std::min(left, x);
							right = std::max(right, x);
							top = std::min(top, y);
							bottom = std::max(bottom, y);
						}
				const float x0 = float(std::max(left - 2, 1)), y0 = float(std::max(top - 2, 1));
				s.drawn[place][size_t(k)] = right < 0 ? sf::FloatRect() : sf::FloatRect(x0, y0, float(std::min(right + 3, 67)) - x0, float(std::min(bottom + 3, stoneTall - 1)) - y0);
			}
		colours.copy(grain, 0, grainAt, sf::IntRect(), true);
		s.colours.loadFromImage(colours);
		s.normals.loadFromImage(normals);
		//(smaller copies for the view from further off: without them small stones break up into specks)
		s.colours.generateMipmap();
		s.normals.generateMipmap();
		//the water's ripples: small ones, a slow swell, and an even noise for its edge
		sf::Image ripples;
		if (!ripples.loadFromFile("tiles/terrain/water.png"))
			ripples.create(1, 1, sf::Color(128, 128, 128));
		s.ripples.loadFromImage(ripples);
		s.ripples.setRepeated(true);
		s.ripples.setSmooth(true);
	}
	//what to draw of a stone's cell
	sf::FloatRect drawnOf(int _place, int _stone)
	{
		load();
		const auto found = all().drawn.find(_place);
		return found == all().drawn.end() ? sf::FloatRect(1.f, 1.f, 66.f, stoneTall - 2.f) : found->second[size_t(_stone)];
	}
	//water's place in the texture coordinates: far below the sheet (which has nothing see-through at its foot, for what
	//draws it with no shader of its own). from there: across the nearest river's middle and down along it, riverTile px
	//a tile (riverNone across: there is none near). its depth is in its colour's alpha, from edge px over the shore down
	const float riverTile = 48.f, riverNone = 4096.f;
	const float waterAt = 65536.f, waterEdge = 12.f, waterDeep = 180.f;

	//(where a pixel lies on the ground as drawn, for the water's ripples: the same on whichever deck is shown)
	const char* colourVertexShader = R"(
uniform float lift;
varying vec2 lies;
void main()
{
    gl_Position = gl_ModelViewProjectionMatrix * gl_Vertex;
    gl_TexCoord[0] = gl_TextureMatrix[0] * gl_MultiTexCoord0;
    gl_FrontColor = gl_Color;
    lies = gl_Vertex.xy - vec2(0.0, lift);
})";
	//the ground's colours, and its water: more of its own colour the deeper it is, ripples that move, a pale broken edge
	const char* colourShader = R"(
uniform sampler2D colours;
uniform sampler2D ripples;
uniform float sheetHeight;
uniform float time;
varying vec2 lies;
uniform vec3 sky;
uniform float rain;
float chance(vec2 cell) { return fract(sin(dot(cell, vec2(12.9898, 78.233))) * 43758.5453); }
void main()
{
    vec2 at = gl_TexCoord[0].xy;
    float down = at.y * sheetHeight;
    if (down < 60000.0)
    {
        gl_FragColor = texture2D(colours, at) * gl_Color;
        return;
    }
    vec2 p = lies / 512.0;
    vec2 river = vec2(at.x * 1088.0, down - 65536.0);
    float edge = texture2D(ripples, p * 1.7).b;
    float d = gl_Color.a * 192.0 - 12.0 + (edge - 0.5) * 11.0;
    // (its blue is less than its red the more it is the sea) the sea runs up the beach and back
    float sea = clamp((1.0 - gl_Color.b / max(gl_Color.r, 0.004)) * 2.0, 0.0, 1.0);
    d += sea * 4.0 * sin(time * 0.75 + edge * 5.0);
    if (d < 0.0)
        discard;
    float small = texture2D(ripples, p + time * vec2(0.012, 0.005)).r;
    float small2 = texture2D(ripples, p * 1.31 + time * vec2(-0.009, 0.007)).r;
    float swell = texture2D(ripples, p * 0.6 + time * vec2(0.005, -0.004)).g;
    // 1: in a river; 0: still water. a deep lake it runs into swallows its current
    float current = (1.0 - sea) * (1.0 - smoothstep(110.0, 230.0, abs(river.x))) * (1.0 - smoothstep(62.0, 105.0, d));
    if (current > 0.0)
    {
        // a river's ripples run down it, drawn out along it
        vec2 r = river / 512.0;
        small = mix(small, texture2D(ripples, vec2(r.y * 0.55 - time * 0.055, r.x * 1.9)).r, current);
        small2 = mix(small2, texture2D(ripples, vec2(r.y * 0.8 - time * 0.080, r.x * 2.6 + 0.3)).r, current);
        swell = mix(swell, texture2D(ripples, vec2(r.y * 0.5 - time * 0.040, r.x * 1.6)).g, current);
    }
    float clear = exp(-d / 30.0);
    vec3 c = mix(mix(vec3(0.05, 0.17, 0.21), vec3(0.05, 0.13, 0.19), sea), mix(vec3(0.20, 0.40, 0.38), vec3(0.18, 0.35, 0.36), sea), exp(-d / 48.0));
    float lean = clamp(0.5 + (small - 0.5) * 1.1 + (swell - 0.5) * 1.3, 0.0, 1.0);
    lean = clamp(lean + sea * (small2 - 0.5) * 0.9, 0.0, 1.0);
    c = c * (1.0 - 0.28 * lean) + sky * 0.30 * lean;
    float fine = mix(texture2D(ripples, p * 2.3 + time * vec2(0.014, -0.010)).r, small, current);
    float glint = 0.55 * smoothstep(1.42 + 0.06 * sea, 1.80 + 0.02 * sea, fine + small2 + (swell - 0.5) * 0.9) * clamp(d / 24.0, 0.0, 1.0);
    glint *= (1.0 - 0.8 * rain) * (1.0 - 0.75 * sea * clamp(2.0 - sky.r, 0.0, 1.0));
    c += glint * (sky * 0.9 + vec3(0.38, 0.24, 0.07) + vec3(0.7, 0.1, -0.35) * max(sky.r - 1.0, 0.0));
    float cover = 1.0 - (0.30 + 0.62 * clear) * clear;
    float foam = exp(-(d - 2.0) * (d - 2.0) / 5.0) * (0.25 + 0.5 * small);
    if (sea > 0.0)
    {
        // waves come in towards the shore and break: a front, and foam thinning out behind it, in patches
        float torn = texture2D(ripples, p * 3.1 + time * vec2(0.006, 0.004)).r * 0.6 + texture2D(ripples, p * 7.3).r * 0.4;
        float wave = fract(d / 34.0 + time * 0.11 + (swell - 0.5) * 1.6 + (edge - 0.5) * 0.7);
        float front = smoothstep(0.0, 0.07, wave) * (1.0 - smoothstep(0.07, 0.62, wave));
        float near = exp(-max(d, 0.0) / 46.0);
        float surf = front * near * smoothstep(0.34, 0.62, torn + 0.12 * near) * 1.15;
        // and further out a crest turns white here and there
        surf += 0.40 * smoothstep(0.74, 0.90, small * 0.5 + torn * 0.5) * (1.0 - near);
        foam = max(foam, sea * clamp(surf, 0.0, 0.9));
    }
    if (rain > 0.0)
    {
        // rings where drops fall
        vec2 q = lies / vec2(15.0, 9.0);
        vec2 cell = floor(q);
        float beat = time * 1.3 + chance(cell) * 9.0;
        float age = fract(beat);
        vec2 off = q - cell - 0.5 - 0.3 * vec2(chance(cell + floor(beat)) - 0.5, chance(cell - floor(beat)) - 0.5);
        float ring = 1.0 - smoothstep(0.0, 0.11, abs(length(off) - age * 0.42));
        c += sky * ring * (1.0 - age) * 0.55 * rain * step(chance(cell * 1.7 + floor(beat)), 0.55);
    }
    gl_FragColor = vec4(mix(c, vec3(0.80, 0.85, 0.83), foam) * gl_Color.r, max(cover, max(foam, glint)));
})";

	//the ground's shape (the vertices' normal and height) and its art's normals together. faces and stones have their own
	//normals; a top's or a crater's lean the ground's
	const char* normalShader = R"(
uniform sampler2D colours;
uniform sampler2D normals;
uniform float sheetHeight;
uniform float grainAt;
void main()
{
    vec2 at = gl_TexCoord[0].xy;
    if (at.y * sheetHeight > 60000.0)
    {
        gl_FragColor = gl_Color;   // (water lies level; its ripples are in its colours, which move)
        return;
    }
    if (texture2D(colours, at).a < 0.5)
        discard;
    vec4 art = texture2D(normals, at);
    vec3 fine = art.rgb * 2.0 - 1.0;
    vec3 shape = gl_Color.rgb * 2.0 - 1.0;
    float down = at.y * sheetHeight;
    float part = down < grainAt ? mod(down, 888.0) : 0.0;
    bool own = part >= 760.0 || (part >= 544.0 && part < 664.0);
    vec3 n = own ? fine : normalize(shape + fine - vec3(0.004, 0.867, 0.498));
    gl_FragColor = vec4(n * 0.5 + 0.5, gl_Color.a + art.a);
})";
}

float terrainMesh::waterClock = 0.f;
sf::Vector3f terrainMesh::waterSky(0.52f, 0.64f, 0.70f);
float terrainMesh::rain = 0.f;

const sf::Texture& terrainMesh::sheet()
{
	terrainArt::load();
	return terrainArt::all().colours;
}

const sf::Texture& terrainMesh::ripples()
{
	terrainArt::load();
	return terrainArt::all().ripples;
}

const sf::Texture& terrainMesh::sheetNormals()
{
	terrainArt::load();
	return terrainArt::all().normals;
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
	//(only a column with a gap in it can have one: most have none, and asking makes a list)
	if (_ground.hasGap(_x, _y))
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

bool terrainTileOnScreen(const isometricLevel& _level, const terrain& _ground, sf::Vector2i _tile, int _shownDeck, bool _uncut, sf::Vector2f _corners[4])
{
	bool has = false, cutPlane = false;
	const std::array<int, 4> top = shownTopOf(_ground, _tile.x, _tile.y, _uncut ? terrainCut::none : _shownDeck, has, cutPlane);
	if (!has)
		return false;
	const float ref = float(_shownDeck * terrainTuning::stepsPerDeck);
	for (int c = 0; c < 4; c++)
	{
		const int ci = _tile.x - 1 + (c == 1 || c == 2), cj = _tile.y - 1 + (c >= 2);
		_corners[c] = _level.tileCentreWorld(sf::Vector2f(float(ci) + 0.5f, float(cj) + 0.5f)) - sf::Vector2f(0.f, (float(top[size_t(c)]) - ref) * H);
	}
	return true;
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
	//tiles cleared of what lay on them since: only the chunks round them are made again (a small crater goes whole: up to
	//two tiles away), here and in the rows put by
	if (builtFrom == &_ground && !rows.empty() && w == _ground.width() && depthRows == _ground.depth() && clearedSeen < _ground.clearedTiles().size())
	{
		auto again = [&](std::vector<row>& _rows, sf::Vector2i _t) {
			for (int y = std::max(1, _t.y - 2); y <= std::min(depthRows, _t.y + 2); y++)
				for (int c = std::max(0, (_t.x - 3) / chunkTiles); c <= std::min(chunks - 1, (_t.x + 1) / chunkTiles); c++)
					if (const size_t i = size_t(y - 1) * size_t(chunks) + size_t(c); i < _rows.size())
						_rows[i] = row();
		};
		for (size_t k = clearedSeen; k < _ground.clearedTiles().size(); k++)
		{
			again(rows, _ground.clearedTiles()[k]);
			for (kept& p : keptRows)
				again(p.rows, _ground.clearedTiles()[k]);
		}
		made++;
	}
	clearedSeen = _ground.clearedTiles().size();
	if (builtFrom == &_ground && builtRevision == _ground.revision() && builtGeneration == catalogueGeneration() && builtDeck == _shownDeck && builtUncut == _uncut &&
		builtOrigin == origin && !rows.empty())
		return;
	//only the deck or the cut changed (the same ground, as it was): the rows built for this view put by, to come back to;
	//rows kept for the view wanted, taken out again. anything else: none kept
	const bool sameGround = builtFrom == &_ground && builtRevision == _ground.revision() && builtGeneration == catalogueGeneration() &&
		builtOrigin == origin && !rows.empty();
	std::vector<row> reuse;
	if (sameGround)
	{
		keptRows.push_back({ builtDeck, builtUncut, std::move(rows) });
		for (size_t i = 0; i < keptRows.size(); i++)
			if (keptRows[i].deck == _shownDeck && keptRows[i].uncut == _uncut)
			{
				reuse = std::move(keptRows[i].rows);
				keptRows.erase(keptRows.begin() + std::ptrdiff_t(i));
				break;
			}
		while (keptRows.size() > 3)
			keptRows.erase(keptRows.begin());
	}
	else
		keptRows.clear();
	builtFrom = &_ground;
	builtRevision = _ground.revision();
	builtGeneration = catalogueGeneration();
	builtDeck = _shownDeck;
	builtUncut = _uncut;
	builtOrigin = origin;
	builtLevel = &_level;
	//the rows are made again as they are asked for; what every row needs, now
	w = _ground.width();
	depthRows = _ground.depth();
	chunks = std::max(1, (w + chunkTiles - 1) / chunkTiles);
	if (reuse.size() == size_t(depthRows) * size_t(chunks))
		rows = std::move(reuse);
	else
		rows.assign(size_t(depthRows) * size_t(chunks), row());
	//(a corner's place is linear in i, j: three places give every one)
	cornerBase = _level.tileCentreWorld(sf::Vector2f(0.5f, 0.5f));
	cornerX = _level.tileCentreWorld(sf::Vector2f(1.5f, 0.5f)) - cornerBase;
	cornerY = _level.tileCentreWorld(sf::Vector2f(0.5f, 1.5f)) - cornerBase;
	const std::vector<std::string>& palette = _ground.palette();
	tops.assign(palette.size(), sf::Color(140, 124, 104));
	faces.assign(palette.size(), sf::Color(112, 98, 84));
	for (size_t i = 0; i < palette.size(); i++)
		if (const groundInfo* g = findGround(palette[i]))
		{
			tops[i] = g->top;
			faces[i] = g->face;
		}
	art.assign(palette.size(), -1);
	for (size_t i = 0; i < palette.size(); i++)
		if (const auto a = terrainArt::places().find(palette[i]); a != terrainArt::places().end())
			art[i] = a->second;
	strewn.assign(palette.size(), 0.05f);
	wooded.assign(palette.size(), 0.f);
	for (size_t i = 0; i < palette.size(); i++)
		if (const groundInfo* g = findGround(palette[i]))
		{
			strewn[i] = float(g->strewn);
			wooded[i] = float(g->woods);
		}
	siteSeed = int(_ground.detailSeed() % 9973u);
	rivers = _ground.rivers();
	sea = _ground.openSea().on;
	highest = 0;
	for (int j = 0; j <= _ground.depth(); j++)
		for (int i = 0; i <= _ground.width(); i++)
			highest = std::max(highest, _ground.corner(i, j));
	int lowest = _ground.height();
	for (int y = 1; y <= _ground.depth(); y++)
		for (int x = 1; x <= _ground.width(); x++)
			if (_ground.hasGround(x, y))
				lowest = std::min(lowest, _ground.bottomOf(x, y));
	const int ref = _shownDeck * terrainTuning::stepsPerDeck;
	reach = float(std::max({ highest - ref, ref - lowest, 0 })) * H;
	shades.resize(size_t(_ground.height() + 2));
	for (size_t z = 0; z < shades.size(); z++)
		shades[z] = std::pow(0.97f, std::max(float(highest) - float(z), 0.f));
	//(rows taken out of keeping: faded as the view is now)
	for (int y = 1; y <= depthRows; y++)
		for (int c = 0; c < chunks; c++)
			applyFade(y, c);
	made++;
}

void terrainMesh::setFade(const std::vector<char>& _keep, float _amount)
{
	_amount = std::clamp(_amount, 0.f, 1.f);
	if (_amount == fadeAmount && _keep == fadeKeep)
		return;
	fadeKeep = _keep;
	fadeAmount = _amount;
	for (int y = 1; y <= depthRows; y++)
		for (int c = 0; c < chunks; c++)
			applyFade(y, c);
}

void terrainMesh::applyFade(int _y, int _c)
{
	const bool masked = fadeAmount > 0.f && fadeKeep.size() == size_t(w) * size_t(depthRows);
	const size_t y = size_t(_y - 1);
	{
		row& r = chunkAt(_y, _c);
		if (!r.built || r.plain.size() != r.colours.size())
			return;
		const int xFrom = _c * chunkTiles + 1, xTo = std::min(w, xFrom + chunkTiles - 1);
		for (int x = xFrom; x <= xTo; x++)
		{
			const float k = masked && !fadeKeep[y * size_t(w) + size_t(x - 1)] ? 1.f - fadeAmount : 1.f;
			for (size_t i = r.start[size_t(x - xFrom)]; i < r.start[size_t(x - xFrom + 1)]; i++)
			{
				const sf::Color c = r.plain[i];
				r.colours[i].color = sf::Color(sf::Uint8(c.r * k), sf::Uint8(c.g * k), sf::Uint8(c.b * k), c.a);
			}
		}
	}
}

bool terrainMesh::craterAt(int _x, int _y) const
{
	const double chance = hash2(_x, _y, siteSeed + 51);
	if (chance > 0.012 || builtFrom->waterLevel() > 0.0)
		return false;   //(none where there is air and water to wear them away)
	//(never two over one another: the likelier one stays)
	for (int y = _y - 2; y <= _y + 2; y++)
		for (int x = _x - 2; x <= _x + 2; x++)
			if ((x != _x || y != _y) && hash2(x, y, siteSeed + 51) <= chance)
				return false;
	//on open, fairly even ground of one kind, away from the flat middle where ships land
	const terrain& g = *builtFrom;
	const int kind = g.hasGround(_x, _y) ? g.cell(_x, _y, std::max(g.columnTop(_x, _y) - 1, 0)) : 0;
	int lowest = g.height(), highestHere = 0;
	for (int y = _y; y < _y + 3; y++)
		for (int x = _x; x < _x + 3; x++)
		{
			if (!g.inside(x, y) || !g.hasGround(x, y) || g.hasGap(x, y) || g.detailCleared(x, y) || std::hypot(x - w * 0.5, y - depthRows * 0.5) < 14.0)
				return false;
			const std::array<int, 4> t = g.cornersOf(x, y);
			lowest = std::min(lowest, *std::min_element(t.begin(), t.end()));
			highestHere = std::max(highestHere, *std::max_element(t.begin(), t.end()));
			if (highestHere - lowest > 1 || g.cell(x, y, std::max(g.columnTop(x, y) - 1, 0)) != kind)
				return false;
		}
	return true;
}

void terrainMesh::buildChunk(int _row, int _chunk)
{
	row& built = chunkAt(_row, _chunk);
	built.built = true;
	if (!builtFrom || !builtLevel || builtFrom->empty())
		return;
	const terrain& _ground = *builtFrom;
	const isometricLevel& _level = *builtLevel;
	const int _shownDeck = builtDeck;
	const int W = _ground.width();
	const int ref = _shownDeck * terrainTuning::stepsPerDeck;   //the shown deck's floor
	//the deck whose top the cutaway is at: the shown deck, or none (the view uncut: Ins)
	const int cutDeck = builtUncut ? terrainCut::none : _shownDeck;
	(void)_level;
	//the cutaway: everything above the shown deck's top is cut away (shownTopOf). ground above it shows as a cut plane,
	//shaded darker, or as the floor of a cave the cut goes through; the decks above can't hide the ones seen. worked out
	//once for each tile of this row and the next (the faces look at the tiles in front)
	struct shownTile { bool has = false, cutPlane = false; std::array<int, 4> top{}; std::uint8_t ground = 0, under = 0; };
	const int xFrom = _chunk * chunkTiles + 1, xTo = std::min(W, xFrom + chunkTiles - 1);
	//(this chunk's tiles and the ones past its ends, of this row and those behind and in front, by x - xFrom + 1; on the
	//stack: no heap per chunk)
	std::array<std::array<shownTile, size_t(chunkTiles) + 2>, 3> near{};
	for (int j = 0; j < 3; j++)
		for (int x = std::max(1, xFrom - 1); x <= std::min(W, xTo + 1); x++)
		{
			const int y = _row - 1 + j;
			if (y < 1 || y > _ground.depth())
				continue;
			shownTile& t = near[size_t(j)][size_t(x - xFrom + 1)];
			t.top = shownTopOf(_ground, x, y, cutDeck, t.has, t.cutPlane);
			if (!t.has)
				continue;
			//its ground: the cell under its highest corner (as shown); and the ground under that, a little way down
			const int high = *std::max_element(t.top.begin(), t.top.end());
			t.ground = t.under = _ground.cell(x, y, std::max(high - 1, 0));
			for (int z = high - 2; z >= std::max(high - 7, 0) && t.under == t.ground; z--)
				if (const std::uint8_t g = _ground.cell(x, y, z); g != 0)
					t.under = g;
		}
	//the stretch of each river that comes near this chunk (past riverReach tiles off it there is no current)
	std::vector<terrain::river> riversNear;
	for (const terrain::river& v : rivers)
	{
		const float riverReach = 9.f;
		size_t first = v.path.size(), last = 0;
		double run = 0.0, from = 0.0;
		for (size_t k = 0; k < v.path.size(); k++)
		{
			if (k > 0)
				run += std::hypot(double(v.path[k].x - v.path[k - 1].x), double(v.path[k].y - v.path[k - 1].y));
			const sf::Vector2f p = v.path[k];
			if (p.x < float(xFrom) - riverReach || p.x > float(xTo) + riverReach || p.y < float(_row) - riverReach || p.y > float(_row) + riverReach)
				continue;
			if (first == v.path.size())
			{
				first = k;
				from = run;
			}
			last = k;
		}
		if (first >= last)
			continue;
		terrain::river part;
		part.half = v.half;
		part.from = from;
		part.path.assign(v.path.begin() + std::ptrdiff_t(first), v.path.begin() + std::ptrdiff_t(last) + 1);
		riversNear.push_back(part);
	}
	auto shownAt = [&](int _x, int _y) -> const shownTile& {
		static const shownTile none;
		if (_x < xFrom - 1 || _x > xTo + 1 || _y < _row - 1 || _y > _row + 1)
			return none;
		return near[size_t(_y - _row + 1)][size_t(_x - xFrom + 1)];
	};
	auto shownHas = [&](int _x, int _y) { return shownAt(_x, _y).has; };
	auto shownTop = [&](int _x, int _y) { return shownAt(_x, _y).top; };
	const float brighten = 255.f / grainLevel;
	//(the ground is darker the further below the highest corner)
	auto depthShade = [&](float _z) {
		const int z = int(_z);
		return float(z) == _z && z >= 0 && z < int(shades.size()) ? shades[size_t(z)] : std::pow(0.97f, std::max(float(highest) - _z, 0.f));
	};
	//a corner's place on the screen at a height (half steps)
	auto at = [&](int _i, int _j, float _z) {
		sf::Vector2f p = cornerBase + cornerX * float(_i) + cornerY * float(_j);
		p.y -= (_z - float(ref)) * H;
		return p;
	};
	auto heightPx = [&](float _z) { return (_z - float(ref)) * H; };
	//how far under the shown deck's floor a height is (the depths set; the heights stop at the floor)
	auto depthColour = [&](float _z) { return sf::Color(sf::Uint8(std::clamp(int(std::lround(-heightPx(_z) / depthStep)), 0, 255)), 0, 0); };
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
	const sf::Vector2f grainAt(0.f, float(terrainArt::places().size()) * terrainArt::height);   //the grain's place on the sheet
	const int di[4] = { 0, 1, 1, 0 }, dj[4] = { 0, 0, 1, 1 };   //a tile's corners from its top-left corner (x - 1, y - 1)
	const sf::Vector2f texTop[4] = { { 32.f, 0.f }, { 64.f, 16.f }, { 32.f, 32.f }, { 0.f, 16.f } };
	for (int y = _row; y <= _row; y++)
	{
		row& r = built;
		r.start.assign(size_t(xTo - xFrom + 2), 0);
		r.colours.reserve(size_t(xTo - xFrom + 1) * 12);
		r.normals.reserve(size_t(xTo - xFrom + 1) * 12);
		r.depths.reserve(size_t(xTo - xFrom + 1) * 12);
		//the slope at each corner of the chunk's tiles, worked out once (each is shared by the tiles round it)
		const int cornersAcross = xTo - xFrom + 2;
		std::vector<sf::Vector3f> slopes(size_t(cornersAcross) * 2);
		for (int j = 0; j < 2; j++)
			for (int i = 0; i < cornersAcross; i++)
			{
				sf::Vector3f& n = slopes[size_t(j) * size_t(cornersAcross) + size_t(i)];
				slopeAt(xFrom - 1 + i, _row - 1 + j, n.x, n.y, n.z);
			}
		for (int x = xFrom; x <= xTo; x++)
		{
			r.start[size_t(x - xFrom)] = r.colours.size();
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
					int faceArt = -1;
					if (g != 0)
					{
						const sf::Vector3f s = strata[((z % 6) + 6) % 6];
						const float shade = depthShade(float(z)) * (_left ? 0.95f : 0.78f) * brighten;
						const sf::Color f = faces[g];
						faceArt = art[g];
						auto tint = [&](float _k) {
							return sf::Color(sf::Uint8(std::clamp(int(f.r * s.x * shade * _k), 0, 255)), sf::Uint8(std::clamp(int(f.g * s.y * shade * _k), 0, 255)),
								sf::Uint8(std::clamp(int(f.b * s.z * shade * _k), 0, 255)));
						};
						c0 = tint(0.62f);   //(each band's foot darker: layered)
						c1 = tint(1.08f);
					}
					else
						c0 = c1 = sf::Color(14, 12, 11);   //a cave cut through
					sf::Vector2f ta = grainAt + (_left ? sf::Vector2f(0.f, 32.f + H) : sf::Vector2f(32.f, 32.f + H));
					sf::Vector2f tb = ta + sf::Vector2f(32.f, 0.f);
					const sf::Vector2f up(0.f, H);
					if (faceArt >= 0)
					{
						//its layers run on along a cliff and down it: 16 tiles, then six half steps, before they repeat
						const int along = _left ? (x - 1) % terrainArt::across : terrainArt::across + 1 + ((-y % terrainArt::across) + terrainArt::across) % terrainArt::across;
						ta = sf::Vector2f(along * 32.f, float(faceArt * terrainArt::height + terrainArt::facesAt) + float(6 - ((z % 6) + 6) % 6) * H);
						tb = ta + sf::Vector2f(32.f, 0.f);
						const float shade = depthShade(float(z)) * (_left ? 0.98f : 0.86f);
						c0 = c1 = scaled(sf::Color::White, shade);
					}
					const float tall = faceArt >= 0 ? H : 0.f;   //(the grain is stretched over a sloping band, the art cut by it)
					const sf::Vertex p0(at(ia, ja, a0), c0, ta - sf::Vector2f(0.f, (a0 - float(z)) * tall)), p1(at(ib, jb, b0), c0, tb - sf::Vector2f(0.f, (b0 - float(z)) * tall)),
						p2(at(ib, jb, b1), c1, faceArt >= 0 ? tb - sf::Vector2f(0.f, (b1 - float(z)) * tall) : tb - up),
						p3(at(ia, ja, a1), c1, faceArt >= 0 ? ta - sf::Vector2f(0.f, (a1 - float(z)) * tall) : ta - up);
					for (const sf::Vertex& v : { p0, p1, p2, p0, p2, p3 })
						r.colours.push_back(v);
					const float fx = _left ? 0.f : 1.f, fy = _left ? 1.f : 0.f;
					const sf::Color n0 = normalColour(fx, fy, 0.f, heightPx(float(z))), n1 = normalColour(fx, fy, 0.f, heightPx(float(z + 1)));
					const sf::Vertex q0(p0.position, n0, p0.texCoords), q1(p1.position, n0, p1.texCoords), q2(p2.position, n1, p2.texCoords), q3(p3.position, n1, p3.texCoords);
					for (const sf::Vertex& v : { q0, q1, q2, q0, q2, q3 })
						r.normals.push_back(v);
					const sf::Color d0 = depthColour(float(z)), d1 = depthColour(float(z + 1));
					const sf::Vertex u0(p0.position, d0, p0.texCoords), u1(p1.position, d0, p1.texCoords), u2(p2.position, d1, p2.texCoords), u3(p3.position, d1, p3.texCoords);
					for (const sf::Vertex& v : { u0, u1, u2, u0, u2, u3 })
						r.depths.push_back(v);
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
			//a top cut off by the cutaway: rock cut through, shaded darker
			const bool cutPlane = shownAt(x, y).cutPlane;
			const std::uint8_t topGround = shownAt(x, y).ground;
			const float cutShade = cutPlane ? 0.62f : 1.f;
			//its corners and, for ground that is a blend, its middle (on the fold, so it lies in both triangles)
			struct topPoint { sf::Vector2f at, tex; sf::Color normal; float shade; sf::Color depth; };
			std::array<topPoint, 5> points;
			for (int c = 0; c < 4; c++)
			{
				const int ci = x - 1 + di[c], cj = y - 1 + dj[c];
				const sf::Vector3f& n = slopes[size_t(cj - (_row - 1)) * size_t(cornersAcross) + size_t(ci - (xFrom - 1))];
				//(a little of the slope baked into the colour, so the shape reads in the dark between lights)
				points[size_t(c)] = { at(ci, cj, float(mine[size_t(c)])), texTop[c] - texTop[0], normalColour(n.x, n.y, n.z, heightPx(float(mine[size_t(c)]))),
					depthShade(float(low)) * variation * cutShade * (0.85f + 0.15f * std::clamp(0.6f + n.y * 0.8f - n.x * 0.2f, 0.f, 1.f)), depthColour(float(mine[size_t(c)])) };
			}
			{
				const topPoint& a = points[alongTB ? 0 : 1];
				const topPoint& b = points[alongTB ? 2 : 3];
				auto mid = [](sf::Uint8 _a, sf::Uint8 _b) { return sf::Uint8((int(_a) + int(_b)) / 2); };
				points[4] = { (a.at + b.at) * 0.5f, (a.tex + b.tex) * 0.5f,
					sf::Color(mid(a.normal.r, b.normal.r), mid(a.normal.g, b.normal.g), mid(a.normal.b, b.normal.b), mid(a.normal.a, b.normal.a)), (a.shade + b.shade) * 0.5f, sf::Color(mid(a.depth.r, b.depth.r), 0, 0) };
			}
			//the top drawn once with a picture: _tex is where its top corner is on the sheet. _colour: the grain's (white for
			//art, which has its own); _over: see-through by corner and middle, over what is there; _own: with its normals too
			//(only one layer of a blend has them)
			auto layTop = [&](sf::Vector2f _tex, bool _art, sf::Color _colour, const float* _over, bool _own) {
				auto put = [&](int _c) {
					const topPoint& p = points[size_t(_c)];
					sf::Color colour = _art ? scaled(sf::Color::White, std::min(p.shade * 1.06f, 1.f)) : scaled(_colour, p.shade * brighten);
					if (_over)
						colour.a = sf::Uint8(std::lround(255.f * _over[_c]));
					r.colours.push_back(sf::Vertex(p.at, colour, _tex + p.tex));
					//(as many normals as colours, always: a layer without its own is drawn as nothing)
					r.normals.push_back(sf::Vertex(_own ? p.at : points[0].at, p.normal, _tex + p.tex));
					r.depths.push_back(sf::Vertex(p.at, p.depth, _tex + p.tex));
				};
				if (_over)
					for (int c = 0; c < 4; c++)
						for (int k : { c, (c + 1) % 4, 4 })
							put(k);
				else
					for (const auto& t : tris[alongTB ? 0 : 1])
						for (int c : t)
							put(c);
			};
			//its place in a ground's 16 x 16 tiles, as they lie on the screen
			const int a = (x - y) * 32, b = (x + y - 2) * 16;
			const sf::Vector2f inTop(float(((a % 1024) + 1024) % 1024) + 32.f, float(b % 512));
			auto artAt = [&](int _art, float _down) { return float(_art * terrainArt::height) + _down; };
			auto layGround = [&](std::uint8_t _g, const float* _over, bool _own) {
				layTop(art[_g] < 0 ? grainAt + texTop[0] : sf::Vector2f(inTop.x, artAt(art[_g], inTop.y)), art[_g] >= 0, tops[_g], _over, _own);
			};
			//what it is made of at each corner and in its middle: a corner is shared by the grounds of the tiles that meet
			//there (at the same height: not over a cliff), and where it is steep the dust is thin and the ground under it shows
			struct share { std::uint8_t ground; std::array<float, 5> part; };
			std::array<share, 9> shares;
			int kinds = 0;
			auto add = [&](std::uint8_t _g, int _c, float _part) {
				int k = 0;
				while (k < kinds && shares[size_t(k)].ground != _g)
					k++;
				if (k == int(shares.size()))
					return;
				if (k == kinds)
					shares[size_t(kinds++)] = { _g, {} };
				shares[size_t(k)].part[size_t(_c)] += _part;
			};
			float bareMiddle = 0.f;
			for (int c = 0; c < 4; c++)
			{
				const int ci = x - 1 + di[c], cj = y - 1 + dj[c];
				const float nz = slopes[size_t(dj[c]) * size_t(cornersAcross) + size_t(x - xFrom + di[c])].z;
				const float bare = cutPlane ? 0.f : std::clamp((0.86f - nz) * 5.f, 0.f, 0.9f);
				bareMiddle += bare * 0.25f;
				for (int k = 0; k < 4; k++)
				{
					//(the tile that has this corner as its k'th)
					const shownTile& t = shownAt(ci + 1 - di[k], cj + 1 - dj[k]);
					if (!t.has || t.cutPlane != cutPlane || t.top[size_t(k)] != mine[size_t(c)])
						continue;
					add(t.ground, c, 1.f - bare);
					if (bare > 0.f)
						add(t.under, c, bare);
				}
			}
			add(topGround, 4, 1.f - bareMiddle);
			if (bareMiddle > 0.f)
				add(shownAt(x, y).under, 4, bareMiddle);
			if (kinds <= 1)
				layGround(topGround, nullptr, true);
			else
			{
				//one over another, always in the same order, each with its share of what is there by then: so the tiles beside
				//it, which share its corners, come out the same along the edge between them
				std::sort(shares.begin(), shares.begin() + kinds, [](const share& _a, const share& _b) { return _a.ground < _b.ground; });
				std::array<float, 5> sum{};
				for (int k = 0; k < kinds; k++)
				{
					std::array<float, 5> over{};
					for (size_t c = 0; c < 5; c++)
					{
						const float part = shares[size_t(k)].part[c];
						sum[c] += part;
						over[c] = k == 0 ? 1.f : part > 0.f ? part / sum[c] : 0.f;
					}
					layGround(shares[size_t(k)].ground, over.data(), shares[size_t(k)].ground == topGround);
				}
			}
			//water over it, where it is lower than that: each triangle of the top as far up the shore as the edge may wander,
			//at the water's height, or on the ground where that is over it. (cut under the water: no water)
			const float water = float(_ground.waterLevel());
			const bool wet = water > float(low);
			if (water > 0.f && float(low) * H < water * H + terrainArt::waterEdge && (builtUncut || float((cutDeck + 1) * terrainTuning::stepsPerDeck) > water))
				for (const auto& t : tris[alongTB ? 0 : 1])
				{
					struct point { float i, j, z; };
					std::array<point, 4> shape;
					int count = 0;
					const float highest = water + (terrainArt::waterEdge - 1.f) / H;
					for (int k = 0; k < 3; k++)
					{
						auto corner = [&](int _c) { return point{ float(x - 1 + di[_c]), float(y - 1 + dj[_c]), float(mine[size_t(_c)]) }; };
						const point p = corner(t[k]), q = corner(t[(k + 1) % 3]);
						if (p.z <= highest)
							shape[size_t(count++)] = p;
						if ((p.z <= highest) != (q.z <= highest))
						{
							const float f = (highest - p.z) / (q.z - p.z);
							shape[size_t(count++)] = { p.i + (q.i - p.i) * f, p.j + (q.j - p.j) * f, highest };
						}
					}
					auto put = [&](const point& _p) {
						const float z = std::max(_p.z, water);
						const sf::Vector2f flat = cornerX * _p.i + cornerY * _p.j;
						const sf::Vector2f on = cornerBase + flat - sf::Vector2f(0.f, (z - float(ref)) * H);
						const float depth = (water - _p.z) * H;
						double along = 0.0, off = 1e6;
						for (const terrain::river& v : riversNear)
						{
							double a = 0.0, o = 0.0;
							v.nearest(_p.i, _p.j, a, o);
							a += v.from;
							if (std::abs(o) < std::abs(off))
							{
								along = a;
								off = o;
							}
						}
						const float across = std::clamp(float(off) * terrainArt::riverTile, -terrainArt::riverNone, terrainArt::riverNone);
						const sf::Vector2f tex(across, float(along) * terrainArt::riverTile + terrainArt::waterAt);
						const sf::Uint8 blue = sf::Uint8(sea ? 255 - std::lround(127.f * _ground.seaAt(_p.i, _p.j)) : 255);
						r.colours.push_back(sf::Vertex(on, sf::Color(255, 255, blue, sf::Uint8(std::lround(255.f * std::clamp((depth + terrainArt::waterEdge) / (terrainArt::waterEdge + terrainArt::waterDeep), 0.f, 1.f)))), tex));
						r.normals.push_back(sf::Vertex(on, normalColour(0.f, 0.f, 1.f, heightPx(z)), tex));
						r.depths.push_back(sf::Vertex(on, depthColour(z), tex));
					};
					for (int k = 2; k < count; k++)
					{
						put(shape[0]);
						put(shape[size_t(k - 1)]);
						put(shape[size_t(k)]);
					}
				}
			const int topArt = art[topGround];
			if (topArt < 0 || cutPlane)
				continue;
			//a small crater's part on this tile
			bool cratered = false;
			for (int cy = 0; cy < 3 && !cratered; cy++)
				for (int cx = 0; cx < 3 && !cratered; cx++)
					if (craterAt(x - cx, y - cy))
					{
						cratered = true;
						const int which = int(hash2(x - cx, y - cy, siteSeed + 53) * terrainArt::craters);
						layTop(sf::Vector2f(float(which * 192 + 96 + (cx - cy) * 32), artAt(topArt, float(terrainArt::cratersAt + (cx + cy) * 16))), true, sf::Color::White, nullptr, true);
					}
			//its stones: in drifts, few large. none in the flat middle (ships land there), nor on a cliff's edge
			const int high = *std::max_element(mine.begin(), mine.end());
			const double drift = smooth(x, y, 7.0, siteSeed + 55);
			//what grows: woods where a slow noise runs high (its share of the ground), low plants and a lone tree elsewhere
			const bool grown = wooded[topGround] > 0.f;
			const double thicket = grown ? 0.7 * smooth(x, y, 8.0, siteSeed + 61) + 0.3 * smooth(x, y, 3.0, siteSeed + 62) : 0.0;
			const bool inWoods = grown && thicket > 0.68 - 0.40 * wooded[topGround];
			const double chance = inWoods ? 0.80 : grown ? double(strewn[topGround]) : strewn[topGround] + 0.5 * std::max(drift - 0.45, 0.0) * (strewn[topGround] > 0.f && !(water > 0.f) ? 1.0 : 0.0);
			if (!cratered && !wet && !_ground.detailCleared(x, y) && high - low <= 2 && std::hypot(x - W * 0.5, y - _ground.depth() * 0.5) > 13.5 && hash2(x, y, siteSeed + 57) < chance)
			{
				const double pick = hash2(x, y, siteSeed + 59);
				const int lowPlants = 9;
				int which = std::min(int(std::pow(pick, 1.4) * terrainArt::stones), terrainArt::stones - 1);
				if (inWoods)
					which = pick < 0.82 ? lowPlants + int(std::pow(pick / 0.82, 1.25) * 6.99) : 4 + int((pick - 0.82) / 0.18 * 4.99);
				else if (grown)
					which = pick < 0.95 ? int(pick / 0.95 * (lowPlants - 0.01)) : 13 + int((pick - 0.95) / 0.05 * 2.99);
				const int e0 = alongTB ? 0 : 1, e1 = alongTB ? 2 : 3;
				const float z = float(mine[size_t(e0)] + mine[size_t(e1)]) * 0.5f;   //(the top's middle, on its fold)
				sf::Vector2f corner = (at(x - 1, y - 1, z) + at(x, y, z)) * 0.5f - terrainArt::stoneFoot;
				corner = sf::Vector2f(std::floor(corner.x), std::floor(corner.y));   //(whole px: half way between two, which one shows is chance)
				const sf::Vector2f tex(float(which * 68), artAt(topArt, float(terrainArt::stonesAt)));
				const sf::Color colour = scaled(sf::Color::White, std::min(depthShade(float(low)) * 1.05f, 1.f)), height = normalColour(0.f, 0.f, 1.f, heightPx(z));
				const sf::FloatRect b = terrainArt::drawnOf(topArt, which);
				const sf::Vector2f box[4] = { { b.left, b.top }, { b.left + b.width, b.top }, { b.left + b.width, b.top + b.height }, { b.left, b.top + b.height } };
				for (int k : { 0, 1, 2, 0, 2, 3 })
				{
					r.colours.push_back(sf::Vertex(corner + box[k], colour, tex + box[k]));
					r.normals.push_back(sf::Vertex(corner + box[k], height, tex + box[k]));
					r.depths.push_back(sf::Vertex(corner + box[k], depthColour(z), tex + box[k]));
				}
			}
		}
		r.start[size_t(xTo - xFrom + 1)] = r.colours.size();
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
		r.plain.resize(r.colours.size());
		for (size_t i = 0; i < r.colours.size(); i++)
			r.plain[i] = r.colours[i].color;
	}
	applyFade(_row, _chunk);
}

void terrainMesh::draw(sf::RenderTarget& _target, sf::RenderStates _states, set _set, int _y, int _x0, int _x1) const
{
	if (_y < 1 || _y > depthRows)
		return;
	const int x0 = std::clamp(_x0, 1, w), x1 = std::clamp(_x1, 1, w);
	if (x1 < x0)
		return;
	if (!_states.texture)
		_states.texture = &sheet();
	if (_set == set::normals && !_states.shader && sf::Shader::isAvailable())
	{
		static sf::Shader shader;
		static const bool made = shader.loadFromMemory(terrainArt::normalShader, sf::Shader::Fragment);
		if (made)
		{
			shader.setUniform("colours", sheet());
			shader.setUniform("normals", sheetNormals());
			shader.setUniform("sheetHeight", float(sheet().getSize().y));
			shader.setUniform("grainAt", float(terrainArt::places().size()) * terrainArt::height);
			_states.shader = &shader;
		}
	}
	if (_set == set::colours && !_states.shader && sf::Shader::isAvailable())
	{
		static sf::Shader shader;
		static const bool made = shader.loadFromMemory(terrainArt::colourVertexShader, terrainArt::colourShader);
		if (made)
		{
			//(set only as they change: this is called for every row, and setting one is slow)
			static float tall = -1.f, clockSet = -1.f, liftSet = 0.f;
			static bool any = false;
			const float tallNow = float(sheet().getSize().y), lift = float(builtDeck * terrainTuning::stepsPerDeck) * H;
			if (!any || tall != tallNow)
			{
				shader.setUniform("colours", sf::Shader::CurrentTexture);
				shader.setUniform("ripples", terrainArt::all().ripples);
				shader.setUniform("sheetHeight", tall = tallNow);
			}
			if (!any || clockSet != waterClock)
				shader.setUniform("time", clockSet = waterClock);
			if (!any || liftSet != lift)
				shader.setUniform("lift", liftSet = lift);
			static sf::Vector3f skySet;
			static float rainSet = -1.f;
			if (!any || skySet != waterSky)
			{
				skySet = waterSky;
				shader.setUniform("sky", sf::Glsl::Vec3(waterSky));
			}
			if (!any || rainSet != rain)
				shader.setUniform("rain", rainSet = rain);
			any = true;
			_states.shader = &shader;
		}
	}
	for (int c = (x0 - 1) / chunkTiles; c <= (x1 - 1) / chunkTiles; c++)
	{
		ensureChunk(_y, c);
		const row& r = chunkAt(_y, c);
		const int xFrom = c * chunkTiles + 1, xTo = std::min(w, xFrom + chunkTiles - 1);
		const size_t from = r.start[size_t(std::max(x0, xFrom) - xFrom)], to = r.start[size_t(std::min(x1, xTo) - xFrom + 1)];
		if (to <= from)
			continue;
		if (_set == set::colours)
			_target.draw(&r.colours[from], to - from, sf::Triangles, _states);
		else
			_target.draw(_set == set::normals ? &r.normals[from] : &r.depths[from], to - from, sf::Triangles, _states);
	}
}

sf::FloatRect terrainMesh::rowBounds(int _y) const
{
	return rowBounds(_y, 1, w);
}

sf::FloatRect terrainMesh::rowBounds(int _y, int _x0, int _x1) const
{
	if (_y < 1 || _y > depthRows || w == 0)
		return sf::FloatRect();
	const int x0 = std::clamp(_x0, 1, w), x1 = std::clamp(_x1, 1, w);
	bool any = false;
	float left = 0.f, top = 0.f, right = 0.f, bottom = 0.f;
	for (int c = (x0 - 1) / chunkTiles; c <= (x1 - 1) / chunkTiles; c++)
	{
		ensureChunk(_y, c);
		const row& r = chunkAt(_y, c);
		if (r.colours.empty())
			continue;
		const sf::FloatRect b = r.bounds;
		left = any ? std::min(left, b.left) : b.left;
		top = any ? std::min(top, b.top) : b.top;
		right = any ? std::max(right, b.left + b.width) : b.left + b.width;
		bottom = any ? std::max(bottom, b.top + b.height) : b.top + b.height;
		any = true;
	}
	return any ? sf::FloatRect(left, top, right - left, bottom - top) : sf::FloatRect();
}

size_t terrainMesh::vertices(int _y, int _x0, int _x1) const
{
	if (_y < 1 || _y > depthRows || w == 0)
		return 0;
	const int x0 = std::clamp(_x0, 1, w), x1 = std::clamp(_x1, 1, w);
	size_t n = 0;
	for (int c = (x0 - 1) / chunkTiles; x1 >= x0 && c <= (x1 - 1) / chunkTiles; c++)
	{
		ensureChunk(_y, c);
		const row& r = chunkAt(_y, c);
		const int xFrom = c * chunkTiles + 1, xTo = std::min(w, xFrom + chunkTiles - 1);
		n += r.start[size_t(std::min(x1, xTo) - xFrom + 1)] - r.start[size_t(std::max(x0, xFrom) - xFrom)];
	}
	return n;
}
