#include "lighting.h"
#include "isometricLevel.h"
#include "tileCatalogue.h"
#include "electricalNetwork.h"
#include "tileNetwork.h"
#include "processing.h"
#include "uiTheme.h"
#include "damageLook.h"
#include "terrainView.h"
#include "frameTiming.h"
#include "turning.h"
#include "station.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <set>

namespace
{
	//the floor's own units: screen x, and screen y doubled (the 2:1 diamonds undone). a 2 m tile's diagonal is 64 of
	//them, so a metre is about 22.6. a 3 m deck is 40 px high on screen, so a pixel of height is about 1.7 of them
	const float perMetre = 22.6f;
	const float heightScale = 1.7f;
	const float tallest = 160.f;         //px: how far above its floor point a lit pixel can be (a light's quad reaches this high)
	const int highlightRow = 255;        //the glow row for tool highlights (shown bright, not blurred)
	const int figureRow = 254;           //the glow row for the player (its status light, and its lens while its torch is on)
	const unsigned keptMargin = 320;     //px: the kept normals, rooms and glow reach this far past each edge of the screen, so
	                                     //the view can move (following the player, dragged) without drawing them again
	std::uint64_t mapsWritten = 0;       //normal maps written (by the editor): the made maps are read again

	//a normal in the picture's own frame (x right, y up the picture, z out of it towards you), as a colour
	sf::Color normalColour(float _x, float _y, float _z, sf::Uint8 _alpha)
	{
		auto c = [](float _v) { return sf::Uint8(std::lround(std::clamp((_v * 0.5f + 0.5f) * 255.f, 0.f, 255.f))); };
		return sf::Color(c(_x), c(_y), c(_z), _alpha);
	}

	//every item is a box seen from the game's angle (30 degrees down, turned 45), so a pixel's face and its height
	//follow from the picture's outline: the box's height is the opaque run up its leftmost (or rightmost) column, its
	//front corner is its lowest pixel, and the top face's lower edges rise from the front corner's top at half a pixel
	//a pixel. below them the left or right side. flat art (floors, cables, a lamp's pool of light) has no height, so it
	//is all top. _normals gets each pixel's face as a colour, _heights its height above the floor (px)
	void readOutline(const sf::Image& _art, sf::Image& _normals, std::vector<float>& _heights)
	{
		const int w = int(_art.getSize().x), h = int(_art.getSize().y);
		auto solid = [&](int _x, int _y) { return _art.getPixel(unsigned(_x), unsigned(_y)).a >= 128; };
		_normals.create(unsigned(w), unsigned(h), sf::Color(128, 128, 255, 0));
		_heights.assign(size_t(w) * size_t(h), 0.f);
		int bottom = -1, left = w, right = -1;
		for (int y = 0; y < h; y++)
			for (int x = 0; x < w; x++)
				if (solid(x, y))
				{
					bottom = std::max(bottom, y);
					left = std::min(left, x);
					right = std::max(right, x);
				}
		if (bottom < 0)
			return;
		float front = 0.f;
		int fronts = 0;
		for (int x = 0; x < w; x++)
			if (solid(x, bottom))
			{
				front += float(x);
				fronts++;
			}
		front /= float(std::max(fronts, 1));
		auto run = [&](int _x) {
			int n = 0;
			for (int y = 0; y < h; y++)
				n += solid(_x, y) ? 1 : 0;
			return n;
		};
		const float boxHeight = float(std::max(0, std::max(run(left), run(right)) - 2));
		const float frontTop = float(bottom) - boxHeight;
		//the faces, as seen: the top (up, tipped towards you by the view's 30 degrees), the left and right sides
		//(level, turned 45 degrees to either side)
		const float c30 = 0.8660f, s30 = 0.5f, side = 0.7071f;
		for (int y = 0; y < h; y++)
			for (int x = 0; x < w; x++)
			{
				const sf::Uint8 alpha = _art.getPixel(unsigned(x), unsigned(y)).a;
				if (alpha < 128)
					continue;
				const float dx = std::abs(float(x) - front);
				float height = boxHeight;
				sf::Color n = normalColour(0.f, c30, s30, alpha);
				if (float(y) > frontTop - dx * 0.5f + 0.5f)
				{
					n = normalColour(x < front ? -side : side, -side * s30, side * c30, alpha);
					height = std::clamp(float(bottom) - dx * 0.5f - float(y), 0.f, boxHeight);
				}
				_normals.setPixel(unsigned(x), unsigned(y), n);
				_heights[size_t(y) * size_t(w) + size_t(x)] = height;
			}
	}

	std::string besideArt(const std::string& _artFile, const char* _suffix)
	{
		const std::filesystem::path p(_artFile);
		return (p.parent_path() / (p.stem().string() + _suffix + p.extension().string())).generic_string();
	}

	//the art file a sprite's picture comes from, at its turn and its deck's heading ("" for a floor slanted by the game). a
	//line piece's, or a device's drawn over pipe arms, is the one it was cut from
	std::string artFileOf(const tileObject& _object)
	{
		if (_object.cut && _object.type && _object.type->cutArt.size() == size_t(turning::count))
			return _object.type->cutArt[size_t(turning::picture(_object.turns(), _object.heading))];
		return _object.type ? footprint::pictureFile(*_object.type, turning::picture(_object.turns(), _object.heading)) : "";
	}

	//---- shaders (SFML: GLSL with the fixed-function vertex stage) ----
	//who is on a ship drawn between two headings is drawn over it: hidden where what shows there stands nearer (its floor
	//point further down the screen)
	const char* hiddenFunction = R"(
uniform sampler2D spots;
uniform vec4 behind;         // above 0.5: so drawn; the floor point it stands on (y, from the place turned about); its floor's height
uniform vec4 screen;         // the place turned about to the screen's top left (world px, y in .y); world px a pixel (.z); its height in pixels (.w)
uniform float lowestDeck;
bool hidden()
{
    if (behind.x < 0.5) return false;
    vec4 s = floor(texture2D(spots, gl_FragCoord.xy / vec2(screen.x, screen.w)) * 255.0 + 0.5);
    float z = max(s.r * 256.0 + s.g, s.b * 256.0 + s.a) / 64.0 - 1.0 + lowestDeck;
    return z > behind.z + 3.0 && (screen.w - gl_FragCoord.y) * screen.z + screen.y + z > behind.y + 4.0;
}
)";
	const char* figureShader = R"(
uniform sampler2D texture;
void main()
{
    if (hidden()) discard;
    gl_FragColor = texture2D(texture, gl_TexCoord[0].xy) * gl_Color;
})";
	//a ship between two headings: each pixel looks down its line of sight, from high to low, for the first height at which a
	//picture shows something. first which height that is in each of the two, then what is there
	const char* turnFunctions = R"(
uniform vec2 resolution;
uniform vec3 corner;         // from the place turned about to the screen's top left (world px); world px a pixel
uniform vec2 pictureSize;
uniform vec4 abouts;         // the place turned about in each picture
uniform vec4 turns;          // cosine and sine of how far past each picture's heading
uniform vec3 span;           // the lowest and highest height; how far it is from the first picture to the second, 0..1
vec2 pixel(vec2 off) { return (vec2(gl_FragCoord.x, resolution.y - gl_FragCoord.y) + off) * corner.z + corner.xy; }
vec2 source(vec2 p, float z, vec2 turn, vec2 about)
{
    vec2 f = vec2(p.x, (p.y + z) * 2.0);
    vec2 at = about + vec2(turn.x * f.x + turn.y * f.y, (turn.x * f.y - turn.y * f.x) * 0.5 - z);
    return vec2(at.x, pictureSize.y - at.y) / pictureSize;
}
)";
	const char* spotShader = R"(
uniform sampler2D first;     // (the pictures' normals: their heights)
uniform sampler2D second;
vec2 coded(float z) { float v = floor((z - span.x + 1.0) * 64.0); float high = floor(v / 256.0); return vec2(high, v - high * 256.0) / 255.0; }
void main()
{
    vec2 p = pixel(vec2(0.0));
    float a = -999.0, b = -999.0, za = 0.0, zb = 0.0;
    for (int i = 0; i < 256; i++)
    {
        float z = span.y - float(i);
        if (z < span.x - 0.5 || (a > -900.0 && b > -900.0)) break;
        if (a < -900.0)
        {
            float h = texture2D(first, source(p, z, turns.xy, abouts.xy)).a * 255.0 - 1.0 + span.x;
            if (h > span.x - 0.5 && z <= h + 0.5 && h - z < 2.2) { a = z; za = h; }
        }
        if (b < -900.0)
        {
            float h = texture2D(second, source(p, z, turns.zw, abouts.zw)).a * 255.0 - 1.0 + span.x;
            if (h > span.x - 0.5 && z <= h + 0.5 && h - z < 2.2) { b = z; zb = h; }
        }
    }
    if (a < -900.0 && b < -900.0) discard;
    if (a > -900.0 && b > -900.0 && abs(za - zb) > 3.0) { if (za > zb) b = -999.0; else a = -999.0; }
    gl_FragColor = vec4(a > -900.0 ? coded(max(a, span.x)) : vec2(0.0), b > -900.0 ? coded(max(b, span.x)) : vec2(0.0));
})";
	const char* turnShader = R"(
uniform sampler2D spots;
uniform sampler2D first;
uniform sampler2D second;
uniform float what;          // 0 colours, 1 normals, 2 rooms or glow (from one of them, never mixed)
vec4 smoothly(sampler2D from, float z, vec2 turn, vec2 about)
{
    return (texture2D(from, source(pixel(vec2(-0.25, -0.25)), z, turn, about)) + texture2D(from, source(pixel(vec2(0.25, -0.25)), z, turn, about)) +
        texture2D(from, source(pixel(vec2(-0.25, 0.25)), z, turn, about)) + texture2D(from, source(pixel(vec2(0.25, 0.25)), z, turn, about))) * 0.25;
}
vec4 normalAt(sampler2D from, float z, vec2 turn, vec2 about)
{
    // (turned as the ship is, so the light stays where it is)
    vec4 c = texture2D(from, source(pixel(vec2(0.0)), z, turn, about));
    vec3 s = c.rgb * 2.0 - 1.0;
    float g = -0.5 * s.y + 0.8660254 * s.z, up = 0.8660254 * s.y + 0.5 * s.z;
    float r = turn.x * s.x - turn.y * g, g2 = turn.y * s.x + turn.x * g;
    return vec4(r, -0.5 * g2 + 0.8660254 * up, 0.8660254 * g2 + 0.5 * up, c.a * 255.0 - 1.0);
}
void main()
{
    vec4 s = floor(texture2D(spots, gl_FragCoord.xy / resolution) * 255.0 + 0.5);
    float a = s.r * 256.0 + s.g, b = s.b * 256.0 + s.a;
    if (a + b < 0.5) discard;
    float mixed = a < 0.5 ? 1.0 : b < 0.5 ? 0.0 : clamp((span.z - 0.35) / 0.3, 0.0, 1.0);
    a = a / 64.0 - 1.0 + span.x;
    b = b / 64.0 - 1.0 + span.x;
    if (what < 0.5)
    {
        gl_FragColor = vec4(0.0);
        if (mixed < 1.0) gl_FragColor += smoothly(first, a, turns.xy, abouts.xy) * (1.0 - mixed);
        if (mixed > 0.0) gl_FragColor += smoothly(second, b, turns.zw, abouts.zw) * mixed;
    }
    else if (what < 1.5)
    {
        vec4 n = vec4(0.0);
        if (mixed < 1.0) n += normalAt(first, a, turns.xy, abouts.xy) * (1.0 - mixed);
        if (mixed > 0.0) n += normalAt(second, b, turns.zw, abouts.zw) * mixed;
        gl_FragColor = vec4(normalize(n.xyz + vec3(0.0, 0.0, 0.0001)) * 0.5 + 0.5, max(n.w, 0.0) / 255.0);
    }
    else if (mixed < 0.5) gl_FragColor = texture2D(first, source(pixel(vec2(0.0)), a, turns.xy, abouts.xy));
    else gl_FragColor = texture2D(second, source(pixel(vec2(0.0)), b, turns.zw, abouts.zw));
})";
	//rooms: each sprite's solid pixels in its room's colour
	//(the passes that draw sprites take damageLook's functions in front: its holes are holes in every picture, and its
	//dents bend the normals)
	const char* roomShader = R"(
uniform sampler2D texture;
uniform vec4 id;
void main()
{
    if (texture2D(texture, gl_TexCoord[0].xy).a < 0.5 || damageHole() || hidden()) discard;
    gl_FragColor = id;
})";
	//normals: each sprite's normals and heights from its map (a sprite drawn mirrored: x turned round)
	const char* normalShader = R"(
uniform sampler2D texture;
uniform sampler2D normals;
uniform float mirrored;
uniform float lift;          // px added to its heights
void main()
{
    vec2 uv = gl_TexCoord[0].xy;
    if (texture2D(texture, uv).a < 0.5 || damageHole() || hidden()) discard;
    vec4 n = texture2D(normals, uv);
    if (mirrored > 0.5) n.r = 1.0 - n.r;
    gl_FragColor = vec4(dentNormal(n.rgb * 2.0 - 1.0) * 0.5 + 0.5, n.a + lift / 255.0);
})";
	//glow: a sprite's glowing pixels with its row of glow levels in alpha (a tool highlight: all of it, tinted); else black
	const char* glowShader = R"(
uniform sampler2D texture;
uniform sampler2D glowMap;
uniform float row;           // its row / 255; 0: nothing on it glows
uniform float highlight;
void main()
{
    vec2 uv = gl_TexCoord[0].xy;
    vec4 c = texture2D(texture, uv);
    if (c.a < 0.5 || damageHole() || hidden()) discard;
    if (highlight > 0.5) { gl_FragColor = vec4(c.rgb * gl_Color.rgb, 1.0); return; }
    vec4 g = texture2D(glowMap, uv);
    if (row > 0.0 && g.a >= 0.5) gl_FragColor = vec4(g.rgb, row);
    else gl_FragColor = vec4(0.0);
})";
	//the glow of a sprite with nothing glowing on it: black, to hide what is behind it
	const char* blackShader = R"(
uniform sampler2D texture;
void main()
{
    if (texture2D(texture, gl_TexCoord[0].xy).a < 0.5 || damageHole() || hidden()) discard;
    gl_FragColor = vec4(0.0);
})";
	//a light: its quad lights the pixels of its room by their normals and heights. a pixel is put back to the floor
	//point under it (its height down the screen), into the floor's own units (y doubled), with its height up. its normal
	//turns from the picture's frame into that one (the view looks 30 degrees down)
	const char* lightShader = R"(
uniform sampler2D normals;
uniform sampler2D rooms;
uniform vec2 resolution;
uniform vec3 lightPos;       // the floor point under it (screen px, y down) and its height (floor units)
uniform vec3 colour;         // halved: the light picture holds up to 2
uniform float radius;        // floor units on screen
uniform vec2 room;           // its room, as two bytes
uniform float useRooms;
uniform float useNormals;
uniform float scale;         // screen px per world px
uniform float heightScale;
uniform vec3 spot;           // a torch: the way it shines along the floor (x, y doubled; unit) and the cosine of its half
                             // angle; z below -1.5: a lamp, all round
uniform float directional;   // the sun: lightPos is the way to it (unit, the same frame), no falloff
uniform float shadow;        // above 0: not the sun's light but what a ship in the air keeps off, this much of it
uniform sampler2D outline;   // the ship from above, a colour a deck
uniform vec4 outlineArea;    // where that is on the floor straight under it: left, top, size (screen px)
uniform vec4 decks;          // its lowest deck over the shown floor; a deck's height (screen px); how many; how soft its edge is
uniform vec2 ground;         // this deck's floor, and the ground under the ship, over the shown floor (screen px)
float shaded(vec2 p, float h, float known)
{
    // (ground below the shown floor has no height in the picture: as low as it is under the ship)
    float z = known > 0.5 ? h + ground.x : ground.x + min(ground.y - ground.x, 0.0);
    vec2 f = vec2(p.x, p.y + z);
    vec2 way = vec2(lightPos.x, lightPos.y * 0.5) / max(lightPos.z, 0.02) * heightScale;
    float sum = 0.0;
    for (int i = 0; i < 12; i++)
    {
        float turn = float(i) * 2.399963;
        vec2 tap = vec2(cos(turn), sin(turn) * 0.5) * sqrt((float(i) + 0.5) / 12.0);
        float most = 0.0;
        for (int j = 0; j < 9; j++)
        {
            // (from the floor of its lowest deck to the top of its highest, two steps a deck)
            float k = float(j) * 0.5;
            if (k > decks.z) break;
            float up = decks.x + k * decks.y - z;
            if (up <= 0.0) continue;
            vec2 at = (f + way * up + tap * (0.8 * scale + decks.w * up) - outlineArea.xy) / outlineArea.zw;
            if (at.x < 0.0 || at.y < 0.0 || at.x > 1.0 || at.y > 1.0) continue;
            vec4 seen = texture2D(outline, vec2(at.x, 1.0 - at.y));
            float deck = min(floor(k), decks.z - 1.0);
            most = max(most, deck < 0.5 ? seen.r : deck < 1.5 ? seen.g : deck < 2.5 ? seen.b : seen.a);
        }
        sum += most;
    }
    return sum / 12.0;
}
void main()
{
    vec2 uv = gl_FragCoord.xy / resolution;
    vec4 at = texture2D(rooms, uv);
    vec2 got = floor(at.rg * 255.0 + 0.5);
    if (useRooms > 0.5 && (abs(got.x - room.x) > 0.5 || abs(got.y - room.y) > 0.5)) discard;
    if (got.x + got.y < 0.5) discard;
    if (directional > 0.5 && at.b < 0.002) discard;   // (a deck's blank grid: the sun isn't on it)
    vec4 nh = texture2D(normals, uv);
    float h = nh.a * 255.0 * scale;
    vec2 p = vec2(gl_FragCoord.x, resolution.y - gl_FragCoord.y);
    vec3 P = vec3(p.x, (p.y + h) * 2.0, h * heightScale);
    vec3 L = vec3(lightPos.x, lightPos.y * 2.0, lightPos.z) - P;
    float d = length(L);
    float fall = 1.0;
    if (directional > 0.5)
    {
        L = lightPos;
        d = 1.0;
        if (shadow > 0.0)
        {
            fall = shadow * shaded(p, h, nh.a * 255.0);
            if (fall <= 0.0) discard;
        }
    }
    else
    {
        if (d >= radius) discard;
        fall = 1.0 - d / radius;
        fall *= fall;
    }
    if (directional < 0.5 && spot.z > -1.5)
    {
        // only ahead of it, within its cone, the edge softened (measured along the floor, under the pixel)
        vec2 along = P.xy - vec2(lightPos.x, lightPos.y * 2.0);
        float far = length(along);
        float c = far > 0.5 ? dot(along / far, spot.xy) : 1.0;
        fall *= smoothstep(spot.z, spot.z + 0.12, c);
        if (fall <= 0.0) discard;
    }
    float ndl = 1.0;
    if (useNormals > 0.5)
    {
        vec3 s = nh.rgb * 2.0 - 1.0;
        vec3 n = normalize(vec3(s.x, -0.5 * s.y + 0.8660 * s.z, 0.8660 * s.y + 0.5 * s.z));
        ndl = max(dot(n, L / max(d, 0.001)), 0.0);
    }
    gl_FragColor = vec4(colour * fall * ndl, 1.0);
})";
	//the colours times the light, the glow added (its levels a row each in a 256 x 1 texture, halved)
	const char* compositeShader = R"(
uniform sampler2D texture;
uniform sampler2D light;
uniform sampler2D glow;
uniform sampler2D levels;
uniform vec3 ambient;
uniform float solid;
uniform sampler2D normals;
uniform sampler2D rooms;     // (blue: how high its floor is; alpha 1: out in the open)
uniform sampler2D ripples;
uniform vec4 haze;           // its colour, lit; how thick at any height
uniform vec3 hazeLow;        // how thick at its level; how far the shown floor is over that, px; seconds
uniform vec2 floors;         // px a step of that blue, and the step level with the shown floor (0 and 0: not kept there)
uniform vec4 seen;           // the view: its left and top (from the site's own corner, so the haze stays by the ground), its size
uniform vec3 skyLight;       // light from the sky on what is outdoors, besides
uniform vec3 rain;           // how hard it rains; seconds; screen px per world px
float chance(vec2 cell) { return fract(sin(dot(cell, vec2(12.9898, 78.233))) * 43758.5453); }
void main()
{
    vec2 uv = gl_TexCoord[0].xy;
    vec4 a = texture2D(texture, uv);
    vec3 l = texture2D(light, uv).rgb * 2.0;
    vec4 e = texture2D(glow, uv);
    float row = floor(e.a * 255.0 + 0.5);
    vec3 g = row > 0.5 ? e.rgb * texture2D(levels, vec2((row + 0.5) / 256.0, 0.5)).rgb * 2.0 : vec3(0.0);
    vec3 c = a.rgb * (ambient + l) + g;
    if (haze.a + hazeLow.x + rain.x > 0.001)
    {
        vec4 room = texture2D(rooms, uv);
        if (room.a > 0.8)
        {
            c = a.rgb * (1.0 - 0.16 * rain.x) * (ambient + l + skyLight) + g;
            vec2 at = seen.xy + vec2(uv.x, 1.0 - uv.y) * seen.zw;
            float bank = texture2D(ripples, at / vec2(3400.0, 2500.0) + hazeLow.z * vec2(0.0016, 0.0005)).g * 0.65 +
                texture2D(ripples, at / vec2(1500.0, 1150.0) + hazeLow.z * vec2(0.0030, -0.0008)).g * 0.35;
            float over = max(texture2D(normals, uv).a * 255.0 + (floor(room.b * 255.0 + 0.5) - floors.y) * floors.x + hazeLow.y, 0.0);
            float thick = haze.a + hazeLow.x * exp(-over / 70.0) * smoothstep(0.30, 0.75, bank);
            c = mix(c, haze.rgb, clamp(thick, 0.0, 0.92));
            // rain: streaks falling a little aslant, in three sheets, the nearer longer and faster
            for (int k = 0; k < 3 && rain.x > 0.001; k++)
            {
                float near = 1.0 + 0.5 * float(k);
                vec2 q = at * rain.z;
                q.x += q.y * 0.24 + float(k) * 37.0;
                float column = floor(q.x / (13.0 * near));
                float fall = q.y / (170.0 * near) - rain.y * (3.4 + 1.2 * chance(vec2(column, float(k)))) + 10.0 * chance(vec2(column, float(k) + 7.0));
                float drop = floor(fall);
                float along = fract(fall);
                float across = fract(q.x / (13.0 * near)) - 0.15 - 0.7 * chance(vec2(column, drop));
                float streak = (1.0 - smoothstep(0.4, 1.0, abs(across) * 13.0 * near)) * smoothstep(0.62, 0.80, along) * (1.0 - smoothstep(0.80, 0.84, along));
                c += (haze.rgb * 0.55 + 0.06) * streak * step(chance(vec2(drop, column)), 0.85 * rain.x);
            }
        }
    }
    gl_FragColor = vec4(c, max(a.a, solid));
})";
	//the glow alone at its levels, for the blur (not the tool highlights)
	const char* glowSourceShader = R"(
uniform sampler2D texture;
uniform sampler2D levels;
void main()
{
    vec4 e = texture2D(texture, gl_TexCoord[0].xy);
    float row = floor(e.a * 255.0 + 0.5);
    vec3 g = row > 0.5 && row < 254.5 ? e.rgb * texture2D(levels, vec2((row + 0.5) / 256.0, 0.5)).rgb * 2.0 : vec3(0.0);
    gl_FragColor = vec4(g, 1.0);
})";
	const char* blurShader = R"(
uniform sampler2D texture;
uniform vec2 way;
void main()
{
    vec2 uv = gl_TexCoord[0].xy;
    vec3 c = texture2D(texture, uv).rgb * 0.227027;
    c += (texture2D(texture, uv + way).rgb + texture2D(texture, uv - way).rgb) * 0.1945946;
    c += (texture2D(texture, uv + way * 2.0).rgb + texture2D(texture, uv - way * 2.0).rgb) * 0.1216216;
    c += (texture2D(texture, uv + way * 3.0).rgb + texture2D(texture, uv - way * 3.0).rgb) * 0.054054;
    c += (texture2D(texture, uv + way * 4.0).rgb + texture2D(texture, uv - way * 4.0).rgb) * 0.016216;
    gl_FragColor = vec4(c, 1.0);
})";
	const char* addShader = R"(
uniform sampler2D texture;
uniform float strength;
void main()
{
    gl_FragColor = vec4(texture2D(texture, gl_TexCoord[0].xy).rgb * strength, 1.0);
})";
	//one colour wherever it draws (the terrain's room, its black in the glow)
	const char* flatShader = R"(
uniform vec4 id;
uniform float under;         // 1: the ground's depths are drawn, taken off the height in blue; 0: just the colour
uniform sampler2D texture;
void main()
{
    //(the ground's stones: nothing round them)
    if (texture2D(texture, gl_TexCoord[0].xy).a < 0.5)
        discard;
    gl_FragColor = vec4(id.rg, under > 0.5 ? max(id.b - gl_Color.r, 1.0 / 255.0) : id.b, id.a);
})";

	//how things look over time (the same as the 3D prototype's)
	float pulse(float _t) { return 0.25f + 0.75f * (0.5f + 0.5f * std::sin(_t * 3.5f)); }
	bool blinkOn(float _t) { return std::fmod(_t, 1.f) < 0.5f; }
	float beacon(float _t) { return std::fmod(_t * 0.8f, 1.f) < 0.18f ? 1.f : 0.06f; }
	float fire(float _t) { return 1.f + 0.22f * std::sin(_t * 13.f) + 0.12f * std::sin(_t * 31.f + 1.7f) + 0.08f * std::sin(_t * 57.f + 0.4f); }

	sf::Color mixColour(sf::Color _a, sf::Color _b, float _t)
	{
		auto m = [&](sf::Uint8 _x, sf::Uint8 _y) { return sf::Uint8(std::clamp(int(_x + (int(_y) - int(_x)) * _t), 0, 255)); };
		return sf::Color(m(_a.r, _b.r), m(_a.g, _b.g), m(_a.b, _b.b), m(_a.a, _b.a));
	}

	//a tool's highlight (a coloured tint), not the power view's shading (greys)
	bool highlighted(sf::Color _c)
	{
		const int hi = std::max({ _c.r, _c.g, _c.b }), lo = std::min({ _c.r, _c.g, _c.b });
		return hi > 0 && float(hi - lo) / float(hi) > 0.25f;
	}
}

namespace lighting
{
	std::string normalMapFile(const std::string& _artFile) { return besideArt(_artFile, "_normal"); }
	std::string glowMapFile(const std::string& _artFile) { return besideArt(_artFile, "_glow"); }
	std::string heightMapFile(const std::string& _artFile) { return besideArt(_artFile, "_height"); }

	sf::Image madeNormalMap(const sf::Image& _art)
	{
		sf::Image normals;
		std::vector<float> heights;
		readOutline(_art, normals, heights);
		return normals;
	}

	bool writeNormalMap(const std::string& _artFile, bool _replace, std::string& _message)
	{
		sf::Image art;
		if (_artFile.empty() || !art.loadFromFile(_artFile))
		{
			_message = "can't load the art \"" + _artFile + "\"";
			return false;
		}
		const std::string file = normalMapFile(_artFile);
		if (!_replace && std::filesystem::exists(file))
		{
			_message = file + " is there already";
			return false;
		}
		if (!madeNormalMap(art).saveToFile(file))
		{
			_message = "can't write " + file;
			return false;
		}
		_message = "wrote " + file + ": paint over it, then F5";
		mapsWritten++;
		return true;
	}

	bool renderer::available()
	{
		if (!loaded && !failed)
			failed = !load();
		return loaded;
	}

	bool renderer::load()
	{
		if (!sf::Shader::isAvailable())
		{
			std::cout << "[LIGHTING] shaders aren't available here: the decks are drawn unlit" << std::endl;
			return false;
		}
		for (const auto& [shader, source] : { std::make_pair(&roomPass, roomShader), std::make_pair(&normalPass, normalShader),
			std::make_pair(&glowPass, glowShader), std::make_pair(&blackPass, blackShader) })
		{
			if (!shader->loadFromMemory(damageLook::vertexShader, std::string(damageLook::fragmentFunctions) + hiddenFunction + source))
			{
				std::cout << "[LIGHTING] a shader didn't compile: the decks are drawn unlit" << std::endl;
				return false;
			}
		}
		const std::pair<sf::Shader*, const char*> shaders[] = { { &lightPass, lightShader }, { &composite, compositeShader }, { &glowSource, glowSourceShader },
			{ &blur, blurShader }, { &adder, addShader }, { &flatPass, flatShader } };
		for (const auto& [shader, source] : shaders)
		{
			if (!shader->loadFromMemory(source, sf::Shader::Fragment))
			{
				std::cout << "[LIGHTING] a shader didn't compile: the decks are drawn unlit" << std::endl;
				return false;
			}
		}
		if (!figurePass.loadFromMemory(std::string(hiddenFunction) + figureShader, sf::Shader::Fragment) ||
			!spotPass.loadFromMemory(std::string(turnFunctions) + spotShader, sf::Shader::Fragment) ||
			!turnPass.loadFromMemory(std::string(turnFunctions) + turnShader, sf::Shader::Fragment))
		{
			std::cout << "[LIGHTING] a shader didn't compile: the decks are drawn unlit" << std::endl;
			return false;
		}
		figurePass.setUniform("texture", sf::Shader::CurrentTexture);
		flatPass.setUniform("texture", sf::Shader::CurrentTexture);
		levels.create(256, 1);
		levelPixels.assign(256 * 4, 0);
		//a soft dot for the particles
		const unsigned n = 64;
		sf::Image image;
		image.create(n, n, sf::Color::Transparent);
		for (unsigned y = 0; y < n; y++)
			for (unsigned x = 0; x < n; x++)
			{
				const float dx = (x + 0.5f - n * 0.5f) / (n * 0.5f), dy = (y + 0.5f - n * 0.5f) / (n * 0.5f);
				float a = std::clamp(1.f - std::sqrt(dx * dx + dy * dy), 0.f, 1.f);
				a = a * a * (3.f - 2.f * a);
				image.setPixel(x, y, sf::Color(255, 255, 255, sf::Uint8(a * 255.f)));
			}
		dot.loadFromImage(image);
		dot.setSmooth(true);
		loaded = true;
		return true;
	}

	void renderer::prepareTurns(station& _body, textureManager& _textures)
	{
		if (!options.enabled || !available())
			return;
		auto& t = turnsToCome;
		if (t.body != &_body || t.revision != _body.getRevision() || t.generation != catalogueGeneration())
		{
			t.body = &_body;
			t.revision = _body.getRevision();
			t.generation = catalogueGeneration();
			t.next = 0;
			t.from = _body.getHeading();
			//each item, each way it is turned, once
			std::set<std::pair<std::string, std::string>> looks;
			for (const char* roof : { "roof", "roofEdgeUL", "roofEdgeUR", "roofEdgeLL", "roofEdgeLR" })
				if (findTileType(roof))
					looks.insert({ roof, "" });
			for (int k = 0; k < _body.getLayerListSize(); k++)
			{
				const isometricLevel& level = *_body.getIsoLevel(float(k));
				for (const int i : level.builtTiles())
					level.levelTiles[size_t(i)].forEachObject([&](tileObject* _o) {
						if (_o->type && !_o->isPart())
							looks.insert({ _o->type->key, _o->settingsText(false) });
					});
			}
			t.looks.assign(looks.begin(), looks.end());
		}
		//(the nearest headings first)
		static const int order[8] = { 1, 7, 2, 6, 3, 5, 4, 0 };
		while (t.next < t.looks.size() * 8)
		{
			const auto& [key, turned] = t.looks[t.next % t.looks.size()];
			tileObject ghost(&_textures, key);
			if (!turned.empty())
				ghost.applySettingsText(turned);
			ghost.heading = turning::wrap(t.from + order[t.next / t.looks.size()]);
			t.next++;
			if (!ghost.type)
				continue;
			if (ghost.heading == 0)
				ghost.fitSprite(&_textures, sf::Vector2f());
			else
				ghost.fitTurned(&_textures, sf::Vector2f());
			if (!ghost.getTexture() || maps.count(std::make_pair(ghost.getTexture(), ghost.type)))
				continue;
			mapsFor(ghost);
			return;
		}
	}

	const renderer::outline* renderer::outlineOf(const shadowCaster& _caster)
	{
		if (_caster.decks.empty())
			return nullptr;
		outline& o = outlines[_caster.decks.front()];
		const int heading = _caster.decks.front()->getHeading();
		if (o.picture && o.revision == _caster.revision && o.generation == catalogueGeneration() && o.heading == heading && o.by == _caster.turned.by)
			return &o;
		o.revision = _caster.revision;
		o.generation = catalogueGeneration();
		o.heading = heading;
		o.by = _caster.turned.by;
		//a diamond for each tile with something on it (a truss lets half the light by)
		sf::VertexArray tiles(sf::Triangles);
		sf::Vector2f least(1e9f, 1e9f), most(-1e9f, -1e9f);
		float widest = 0.f;
		for (size_t k = 0; k < _caster.decks.size(); k++)
		{
			const isometricLevel& level = *_caster.decks[k];
			const int wide = int(level.getSizeW());
			for (const int i : level.builtTiles())
			{
				bool solid = false, any = false;
				level.levelTiles[size_t(i)].forEachObject([&](tileObject* _o) {
					any = true;
					solid = solid || _o->layer != tileLayer::background;
				});
				if (!any)
					continue;
				const sf::Uint8 much = solid ? 255 : 128;
				const sf::Color colour(k == 0 ? much : 0, k == 1 ? much : 0, k == 2 ? much : 0, k >= 3 ? much : 0);
				const float x = float(i % wide + 1), y = float(i / wide + 1);
				sf::Vector2f c[4] = { level.tileCentreWorld({ x - 0.5f, y - 0.5f }), level.tileCentreWorld({ x + 0.5f, y - 0.5f }),
					level.tileCentreWorld({ x + 0.5f, y + 0.5f }), level.tileCentreWorld({ x - 0.5f, y + 0.5f }) };
				for (sf::Vector2f& p : c)
				{
					p = _caster.turned.place(p);
					const sf::Vector2f off = p - _caster.turned.about;
					widest = std::max(widest, std::sqrt(off.x * off.x + off.y * off.y * 4.f));
				}
				for (const int n : { 0, 1, 2, 0, 2, 3 })
					tiles.append(sf::Vertex(c[n], colour));
				for (const sf::Vector2f& p : c)
				{
					least = sf::Vector2f(std::min(least.x, p.x), std::min(least.y, p.y));
					most = sf::Vector2f(std::max(most.x, p.x), std::max(most.y, p.y));
				}
			}
		}
		if (tiles.getVertexCount() == 0)
			return nullptr;
		o.area = sf::FloatRect(least - sf::Vector2f(4.f, 4.f), most - least + sf::Vector2f(8.f, 8.f));
		//(turning: a picture that holds it at any angle, not one of another size each frame)
		if (_caster.turned.on())
		{
			widest = std::ceil(widest) + 4.f;
			o.area = sf::FloatRect(_caster.turned.about - sf::Vector2f(widest, widest * 0.5f), sf::Vector2f(widest * 2.f, widest));
		}
		const float fine = std::min(1.f, 2048.f / std::max(o.area.width, o.area.height));
		const sf::Vector2u pixels(unsigned(std::ceil(o.area.width * fine)), unsigned(std::ceil(o.area.height * fine)));
		if (!o.picture || o.picture->getSize() != pixels)
		{
			o.picture = std::make_unique<sf::RenderTexture>();
			if (!o.picture->create(pixels.x, pixels.y))
			{
				o.picture.reset();
				return nullptr;
			}
			o.picture->setSmooth(true);
		}
		o.picture->setView(sf::View(o.area));
		o.picture->clear(sf::Color::Transparent);
		o.picture->draw(tiles, sf::RenderStates(sf::BlendMode(sf::BlendMode::One, sf::BlendMode::One)));
		o.picture->display();
		return &o;
	}

	const renderer::artMaps& renderer::mapsFor(const tileObject& _object)
	{
		const sf::Texture* texture = _object.getTexture();
		const auto key = std::make_pair(texture, _object.type);
		auto found = maps.find(key);
		if (found != maps.end())
			return found->second;
		artMaps& m = maps[key];
		const sf::Image art = texture->copyToImage();
		const sf::Vector2u size = art.getSize();
		//the normals: hand-made (tiles/<art>_normal.png) or made from the outline; the heights hand-made
		//(tiles/<art>_height.png, red = px above the floor) or from the outline
		sf::Image normalImage;
		std::vector<float> heights;
		readOutline(art, normalImage, heights);
		const std::string artFile = artFileOf(_object);
		//(slanted by the game: flat, though its outline isn't a diamond. so are the pipe arms under a device with maps)
		const sf::Color flat = normalColour(0.f, 0.8660f, 0.5f, 255);
		if (artFile.empty())
		{
			std::fill(heights.begin(), heights.end(), 0.f);
			for (unsigned y = 0; y < size.y; y++)
				for (unsigned x = 0; x < size.x; x++)
					normalImage.setPixel(x, y, flat);
		}
		sf::Image handMade;
		if (!artFile.empty() && std::filesystem::exists(normalMapFile(artFile)) && handMade.loadFromFile(normalMapFile(artFile)))
		{
			if (handMade.getSize() == size)
			{
				normalImage = handMade;
				if (_object.type && !_object.type->drawArms.empty())
					for (unsigned y = 0; y < size.y; y++)
						for (unsigned x = 0; x < size.x; x++)
							if (handMade.getPixel(x, y).a < 128)
							{
								normalImage.setPixel(x, y, flat);
								heights[size_t(y) * size.x + x] = 0.f;
							}
			}
			else
				std::cout << "[LIGHTING] " << normalMapFile(artFile) << " isn't the size of its art: left out" << std::endl;
		}
		if (!artFile.empty() && std::filesystem::exists(heightMapFile(artFile)) && handMade.loadFromFile(heightMapFile(artFile)))
		{
			if (handMade.getSize() == size)
			{
				for (unsigned y = 0; y < size.y; y++)
					for (unsigned x = 0; x < size.x; x++)
						heights[size_t(y) * size.x + x] = float(handMade.getPixel(x, y).r);
			}
			else
				std::cout << "[LIGHTING] " << heightMapFile(artFile) << " isn't the size of its art: left out" << std::endl;
		}
		for (unsigned y = 0; y < size.y; y++)
			for (unsigned x = 0; x < size.x; x++)
			{
				sf::Color c = normalImage.getPixel(x, y);
				c.a = sf::Uint8(std::min(heights[size_t(y) * size.x + x], 255.f));
				normalImage.setPixel(x, y, c);
			}
		m.normals.loadFromImage(normalImage);
		//the glow: hand-made (tiles/<art>_glow.png), or the art's bright pixels that are coloured or near white
		sf::Image glowImage;
		glowImage.create(size.x, size.y, sf::Color::Transparent);
		const lightProperties* light = _object.type ? &_object.type->light : nullptr;
		if (!artFile.empty() && std::filesystem::exists(glowMapFile(artFile)) && handMade.loadFromFile(glowMapFile(artFile)))
		{
			if (handMade.getSize() == size)
				glowImage = handMade;
			else
				std::cout << "[LIGHTING] " << glowMapFile(artFile) << " isn't the size of its art: left out" << std::endl;
		}
		else if (light && light->gives && light->glow > 0.0)
		{
			for (unsigned y = 0; y < size.y; y++)
				for (unsigned x = 0; x < size.x; x++)
				{
					const sf::Color c = art.getPixel(x, y);
					if (c.a < 128)
						continue;
					const float hi = std::max({ c.r, c.g, c.b }) / 255.f, lo = std::min({ c.r, c.g, c.b }) / 255.f;
					const float saturation = hi > 0.f ? (hi - lo) / hi : 0.f;
					if (hi >= float(light->glow) && (saturation >= 0.4f || hi >= 0.92f))
						glowImage.setPixel(x, y, sf::Color(c.r, c.g, c.b, 255));
				}
		}
		for (const float h : heights)
			m.tallest = std::max(m.tallest, std::min(h, 255.f));
		for (unsigned y = 0; y < size.y && !m.glows; y++)
			for (unsigned x = 0; x < size.x && !m.glows; x++)
				m.glows = glowImage.getPixel(x, y).a >= 128;
		m.glow.loadFromImage(glowImage);
		return m;
	}

	int renderer::roomOf(isometricLevel& _level, const deckScan& _scan, const tileObject& _object, sf::Vector2i _tile) const
	{
		sf::Vector2i at = _tile;
		if (_object.layer == tileLayer::wall && turning::showsOutside(_object.wallEdge, _level.getHeading()))
		{
			const sf::Vector2i beyond = _tile + footprint::step(_object.wallEdge);
			if (_level.isInLevel(beyond) && _level.inArea(beyond))
				at = beyond;
		}
		return _scan.rooms[size_t(_level.coords2TileIndex(at.x, at.y))];
	}

	renderer::deckScan& renderer::scanOf(isometricLevel& _level, bool _joinFloors)
	{
		deckScan& s = scans[&_level];
		if (s.revision == _level.getRevision() && s.generation == catalogueGeneration() && !s.rooms.empty() && s.joinsFloors == _joinFloors && s.heading == _level.getHeading())
			return s;
		//(turned: its steam and smoke in the air would hang where its vents were)
		if (!s.rooms.empty() && s.heading != _level.getHeading())
			particles.erase(std::remove_if(particles.begin(), particles.end(), [&](const particle& _p) { return _p.level == &_level; }), particles.end());
		s = deckScan();
		s.revision = _level.getRevision();
		s.generation = catalogueGeneration();
		s.joinsFloors = _joinFloors;
		s.heading = _level.getHeading();
		const int w = int(_level.getSizeW()), h = int(_level.getSizeH());
		//each tile's walls (bits 0-3, by edge) and its floor (bit 4), read from the tiles with something built on them (a
		//bare tile has neither): the flood below looks them up for every tile it passes
		std::vector<std::uint8_t> built(_level.levelTiles.size(), 0);
		for (int i : _level.builtTiles())
		{
			const tile& t = _level.levelTiles[size_t(i)];
			t.forEachObject([&](tileObject* _o) {
				if (_o->layer == tileLayer::wall && _o->wallEdge >= 0 && _o->wallEdge < 4)
					built[size_t(i)] |= std::uint8_t(1 << _o->wallEdge);
			});
			if (t.hasFloor())
				built[size_t(i)] |= 16;
		}
		auto wallOn = [&](int _x, int _y, int _edge) {
			return _level.isInLevel(sf::Vector2i(_x, _y)) && (built[size_t(_level.coords2TileIndex(_x, _y))] & (1 << _edge)) != 0;
		};
		auto floorOn = [&](sf::Vector2i _t) { return _level.isInLevel(_t) && (built[size_t(_level.coords2TileIndex(_t.x, _t.y))] & 16) != 0; };
		//rooms: tiles joined to their neighbours where no wall stands between them, floors with floors and open tiles with
		//open tiles (walls: 0 UL the -x side, 1 UR -y, 2 LL +y, 3 LR +x)
		s.rooms.assign(_level.levelTiles.size(), 0);
		//(a deck with nothing built on it, as a big site's decks over the ground mostly are: one open room, nothing that
		//lights; no need to flood through it tile by tile)
		if (_level.builtTiles().empty())
		{
			for (int y = 1; y <= h; y++)
				for (int x = 1; x <= w; x++)
					if (_level.inArea(sf::Vector2i(x, y)))
						s.rooms[size_t(_level.coords2TileIndex(x, y))] = 1;
			s.roomCount = 1;
			s.outdoor.assign(2, 0);
			s.outdoor[1] = 1;
			return s;
		}
		for (int y0 = 1; y0 <= h; y0++)
			for (int x0 = 1; x0 <= w; x0++)
			{
				const int start = _level.coords2TileIndex(x0, y0);
				if (s.rooms[size_t(start)] != 0 || !_level.inArea(sf::Vector2i(x0, y0)))
					continue;
				const bool floored = floorOn(sf::Vector2i(x0, y0));
				const int room = ++s.roomCount;
				s.rooms[size_t(start)] = room;
				std::vector<sf::Vector2i> todo{ { x0, y0 } };
				while (!todo.empty())
				{
					const sf::Vector2i t = todo.back();
					todo.pop_back();
					const struct { int dx, dy, mine, theirs; } ways[4] = { { 1, 0, 3, 0 }, { -1, 0, 0, 3 }, { 0, 1, 2, 1 }, { 0, -1, 1, 2 } };
					for (const auto& way : ways)
					{
						const sf::Vector2i n(t.x + way.dx, t.y + way.dy);
						if (!_level.isInLevel(n) || !_level.inArea(n))
							continue;
						const int i = _level.coords2TileIndex(n.x, n.y);
						if (s.rooms[size_t(i)] != 0 || (!_joinFloors && floorOn(n) != floored))
							continue;
						if (wallOn(t.x, t.y, way.mine) || wallOn(n.x, n.y, way.theirs))
							continue;
						s.rooms[size_t(i)] = room;
						todo.push_back(n);
					}
				}
			}
		//the rooms out in the open: those with open tiles (no floor) in them
		s.outdoor.assign(size_t(s.roomCount + 1), 0);
		s.openSided.assign(size_t(s.roomCount + 1), 0);
		for (const int i : _level.builtTiles())
		{
			const sf::Vector2i t(i % w + 1, i / w + 1);
			for (int edge = 0; floorOn(t) && edge < 4; edge++)
				if (const sf::Vector2i n = t + footprint::step(edge); !floorOn(n) && !wallOn(t.x, t.y, edge) && !wallOn(n.x, n.y, 3 - edge))
					s.openSided[size_t(s.rooms[size_t(i)])] = 1;
		}
		for (int y = 1; y <= h; y++)
			for (int x = 1; x <= w; x++)
			{
				const int room = s.rooms[size_t(_level.coords2TileIndex(x, y))];
				if (room != 0 && !floorOn(sf::Vector2i(x, y)))
					s.outdoor[size_t(room)] = 1;
			}
		//what lights, gives off steam or smoke, and where sparks can fly
		std::uniform_real_distribution<float> phase(0.f, 6.283f);
		for (int index : _level.builtTiles())
			{
				const int x = index % w + 1, y = index / w + 1;
				if (!_level.inArea(sf::Vector2i(x, y)))
					continue;
				_level.levelTiles[size_t(index)].forEachObject([&](tileObject* _o) {
					if (!_o->type || _o->isPart())
						return;
					const tileTypeInfo& type = *_o->type;
					if (type.electrical.conductor)
						s.cables.push_back({ x, y });
					if (type.electrical.source)
						s.generator = true;
					if (type.emits.emits())
						s.vents.push_back({ _o, sf::Vector2f(), 0.f });
					if (!type.light.gives)
						return;
					lightThing l;
					l.object = _o;
					l.tile = { x, y };
					l.phase = phase(random);
					l.room = s.rooms[size_t(index)];
					//over its footprint's middle; a docking point's at its dock
					const bool machine = footprint::isMachine(type);
					const sf::Vector2i size = machine ? footprint::turnedSize(type, _o->turns()) : sf::Vector2i(1, 1);
					const sf::Vector2i origin = machine ? _o->origin : sf::Vector2i(x, y);
					l.floor = _level.tileCentreWorld(sf::Vector2f(origin.x + (size.x - 1) * 0.5f, origin.y + (size.y - 1) * 0.5f));
					sf::Vector2i dockTile;
					int face = 0;
					if (shipParts::placedDock(*_o, sf::Vector2i(x, y), dockTile, face) && _level.isInLevel(dockTile))
					{
						l.floor = _level.tileCentreWorld(sf::Vector2f(dockTile));
						l.room = s.rooms[size_t(_level.coords2TileIndex(dockTile.x, dockTile.y))];
					}
					s.lights.push_back(l);
				});
			}
		//where steam and smoke come from: a place in the art (its top, unless the item says), through the sprite's own
		//placing (mirrored sprites included)
		for (ventThing& v : s.vents)
		{
			const emitProperties& e = v.object->type->emits;
			sf::Vector2f at = e.at;
			//(a place in its art is one in its own picture: turned with the ship, its top does)
			if (at.x < 0.f || at.y < 0.f || s.heading != 0)
			{
				const sf::Vector2u size = v.object->getTexture() ? v.object->getTexture()->getSize() : sf::Vector2u(64, 64);
				at = sf::Vector2f(size.x * 0.5f, 0.f);
				if (const sf::Texture* t = v.object->getTexture())
				{
					//the art's top at its middle column
					const sf::Image art = t->copyToImage();
					for (unsigned y = 0; y < size.y; y++)
						if (art.getPixel(size.x / 2, y).a >= 128)
						{
							at.y = float(y) + 2.f;
							break;
						}
				}
			}
			v.at = v.object->getTransform().transformPoint(at);
		}
		return s;
	}

	void renderer::burst(sf::Vector2f _at, const isometricLevel* _level)
	{
		auto uniform = [&](float _a, float _b) { return std::uniform_real_distribution<float>(_a, _b)(random); };
		const int count = int(uniform(50.f, 90.f));
		for (int i = 0; i < count; i++)
		{
			particle p;
			p.position = _at;
			const float a = uniform(0.f, 6.283f), up = uniform(0.1f, 1.f), speed = uniform(60.f, 170.f);
			p.velocity = sf::Vector2f(std::cos(a) * speed * (1.f - up * 0.5f), std::sin(a) * speed * 0.5f * (1.f - up * 0.5f) - up * speed * 1.3f);
			p.life = uniform(0.35f, 1.1f);
			p.size0 = uniform(2.5f, 4.f);
			p.size1 = 1.f;
			p.gravity = 420.f;
			p.drag = 0.4f;
			p.floor = _at.y + uniform(-6.f, 6.f);
			p.from = sf::Color(255, 252, 220, 255);
			p.to = sf::Color(255, 110, 30, 0);
			p.additive = true;
			p.streak = true;
			p.level = _level;
			particles.push_back(p);
		}
	}

	void renderer::sparks(const isometricLevel* _level, sf::Vector2i _tile)
	{
		sparksWanted.push_back({ _level, _tile });
	}

	void renderer::sparksSomewhere()
	{
		randomSparksWanted = true;
	}

	double sunlight::timeOfDay(double _gameSeconds) const
	{
		if (!moves())
			return 0.5;
		const double t = phase + _gameSeconds / (double(dayMinutes) * 60.0);
		return t - std::floor(t);
	}

	void sunlight::setTimeOfDay(double _timeOfDay, double _gameSeconds)
	{
		if (!moves())
			return;
		const double p = _timeOfDay - _gameSeconds / (double(dayMinutes) * 60.0);
		phase = p - std::floor(p);
	}

	sunlight sunlight::at(double _gameSeconds) const
	{
		if (!moves())
			return *this;
		sunlight now = *this;
		const double h = (timeOfDay(_gameSeconds) - 0.5) * 6.283185307;   //0 at noon, -pi/2 at sunrise
		const float height = elevation * float(std::cos(h));
		now.azimuth = azimuth + float(h * 180.0 / 3.14159265);
		//fading out as it sets, gone at night; low, it grazes the ground
		auto smooth = [](float _a, float _b, float _x) { const float t = std::clamp((_x - _a) / (_b - _a), 0.f, 1.f); return t * t * (3.f - 2.f * t); };
		now.strength = strength * smooth(-4.f, 6.f, height);
		now.elevation = std::max(height, 2.f);
		//near the horizon, warmer
		const float warm = 0.7f * (1.f - smooth(0.f, 18.f, height));
		now.colour = colour + (sf::Vector3f(1.f, 0.55f, 0.3f) - colour) * warm;
		return now;
	}

	std::string sunlight::clockText(double _gameSeconds) const
	{
		const double t = timeOfDay(_gameSeconds);
		const int minutes = int(t * 24.0 * 60.0) % (24 * 60);
		const sunlight now = at(_gameSeconds);
		const double h = (t - 0.5) * 6.283185307;
		const float height = elevation * float(std::cos(h));
		const char* part = height > 10.f ? "day" : height > -4.f ? (t < 0.5 ? "dawn" : "dusk") : "night";
		(void)now;
		char text[32];
		std::snprintf(text, sizeof(text), "%02d:%02d %s", minutes / 60, minutes % 60, part);
		return text;
	}

	sf::Vector2f swing::turned(sf::Vector2f _at, float _lift, float _by) const
	{
		const float x = _at.x - about.x, y = (_at.y + _lift - about.y) * 2.f, c = std::cos(_by), s = std::sin(_by);
		return sf::Vector2f(about.x + x * c - y * s, about.y + (x * s + y * c) * 0.5f - _lift);
	}

	bool renderer::fits(const turnPictures& _what)
	{
		//(heights are in 8 bits; a very big ship's pictures would take too much memory)
		return _what.radius > 0.f && _what.radius < 1900.f && _what.up < 250.f;
	}

	renderer::picture* renderer::pictureAt(int _heading)
	{
		for (const std::unique_ptr<picture>& p : pictures)
			if (p->heading == turning::wrap(_heading))
				return p.get();
		return nullptr;
	}

	bool renderer::hasPicture(const turnPictures& _what, int _heading) const
	{
		if (picturesOf.of != _what.of || picturesOf.look != _what.look || mapsGeneration != catalogueGeneration() || mapsSeen != mapsWritten)
			return false;
		for (const std::unique_ptr<picture>& p : pictures)
			if (p->heading == turning::wrap(_heading))
				return true;
		return false;
	}

	bool renderer::keepPicture(const turnPictures& _what, const std::vector<deck>& _decks, sf::Vector2f _about)
	{
		if (!options.enabled || _decks.empty() || !available() || !fits(_what))
			return false;
		if (picturesOf.of != _what.of || picturesOf.look != _what.look || mapsGeneration != catalogueGeneration() || mapsSeen != mapsWritten)
		{
			for (const std::unique_ptr<picture>& p : pictures)
				p->heading = -1;
			lowest = highest = 0.f;
		}
		picturesOf = _what;
		for (const deck& d : _decks)
			lowest = std::min(lowest, d.lift);
		//(room round it for art that stands out over its tiles)
		const float margin = 72.f;
		const sf::Vector2u wanted(unsigned(std::ceil(_what.radius + margin)) * 2, unsigned(std::ceil(_what.radius + 2.f * margin + _what.up)));
		if (pictureSize != wanted)
		{
			pictures.clear();
			pictureSize = wanted;
		}
		//as many as there is room for (all eight of a small ship), at least the two shown and the next; else the one longest unused
		const size_t bytes = size_t(wanted.x) * wanted.y * 16, most = std::clamp(size_t(192) * 1024 * 1024 / bytes, size_t(3), size_t(8));
		picture* into = pictureAt(_decks.front().level->getHeading());
		for (const std::unique_ptr<picture>& p : pictures)
			if (!into && p->heading < 0)
				into = p.get();
		if (!into && pictures.size() < most)
		{
			pictures.push_back(std::make_unique<picture>());
			into = pictures.back().get();
			for (sf::RenderTexture* t : { &into->colours, &into->normals, &into->rooms, &into->glows })
				if (!t->create(wanted.x, wanted.y))
				{
					pictures.pop_back();
					return false;
				}
		}
		for (const std::unique_ptr<picture>& p : pictures)
			if (!into || (into->heading >= 0 && into->heading != turning::wrap(_decks.front().level->getHeading()) && p->used < into->used))
				into = p.get();
		into->heading = turning::wrap(_decks.front().level->getHeading());
		into->used = ++pictureUses;
		const sf::Vector2f middle(float(wanted.x / 2), std::ceil(_what.up + margin + _what.radius * 0.5f));
		into->about = middle + _about - sf::Vector2f(std::floor(_about.x), std::floor(_about.y));
		pictureFrom = sf::Vector2f(std::floor(_about.x), std::floor(_about.y)) - middle;
		made++;
		return drawOn(nullptr, _decks, 0.f, true, false, into);
	}

	bool renderer::draw(sf::RenderWindow& _window, const std::vector<deck>& _decks, float _dt, bool _paused, bool _viewOn)
	{
		return drawOn(&_window, _decks, _dt, _paused, _viewOn, nullptr);
	}

	//into the window, or (_into) only its colours, normals, rooms and glow into a picture of a ship at its heading
	bool renderer::drawOn(sf::RenderWindow* _window, const std::vector<deck>& _decks, float _dt, bool _paused, bool _viewOn, picture* _into)
	{
		//(the subfloor view is a builder's view: drawn as the art is, see-through, not lit)
		if (!options.enabled || subfloor::shown || _decks.empty() || !available())
			return false;
		const float dt = _paused ? 0.f : std::min(_dt, 0.1f);
		clock += dt;
		if (!_into)
			terrainMesh::waterClock = clock;
		//under a sky with air: its light low in the evening and morning, warm; what the water mirrors of it, as bright as it
		//is though the ground is dark; under rain clouds a duller sun and a greyer, evener light
		sunlight sunNow = sun ? sun->at(gameSeconds) : sunlight();
		sf::Vector3f skyLight, mirrored(0.52f, 0.64f, 0.70f);
		const float wetness = std::clamp(air.rain, 0.f, 1.f);
		if (sun && (air.on() || wetness > 0.f))
		{
			const float up = sun->strength > 0.f ? std::clamp(sunNow.strength / sun->strength, 0.f, 1.f) : 0.f;
			const float t = std::clamp((sunNow.elevation - 2.f) / 22.f, 0.f, 1.f), evening = (1.f - t * t * (3.f - 2.f * t)) * up * (1.f - wetness);
			sunNow.strength *= 1.f - 0.55f * wetness;
			skyLight = sf::Vector3f(0.36f, 0.24f, 0.20f) * evening + sf::Vector3f(0.13f, 0.15f, 0.16f) * (wetness * up);
			mirrored += (sf::Vector3f(1.75f, 1.02f, 0.86f) - mirrored) * evening;
			mirrored += (sf::Vector3f(0.50f, 0.56f, 0.58f) - mirrored) * wetness;
		}
		if (!_into)
		{
			terrainMesh::waterSky = mirrored;
			terrainMesh::rain = wetness;
		}
		auto uniform = [&](float _a, float _b) { return std::uniform_real_distribution<float>(_a, _b)(random); };

		//the pictures the size of the window
		if (_window && _window->getSize() != size)
		{
			size = _window->getSize();
			for (sf::RenderTexture* t : { &normals, &rooms, &colours, &glows, &lightMap, &scene, &spots })
				t->create(size.x, size.y);
			for (sf::RenderTexture* t : { &normalsKept, &roomsKept, &glowsKept })
				t->create(size.x + 2 * keptMargin, size.y + 2 * keptMargin);
			for (sf::RenderTexture* t : { &glowA, &glowB })
			{
				t->create(std::max(size.x / 2, 1u), std::max(size.y / 2, 1u));
				t->setSmooth(true);
			}
			drawnFor.clear();
			glowDrawnFor.clear();
		}
		if (mapsGeneration != catalogueGeneration() || mapsSeen != mapsWritten)
		{
			//new content (F5, or the editor saved), or a map written: the art and its maps may have changed
			maps.clear();
			mapsGeneration = catalogueGeneration();
			mapsSeen = mapsWritten;
		}
		//a ship between two headings: from its pictures at the two nearest
		picture* from = nullptr;
		picture* towards = nullptr;
		const float eighth = 0.785398163f;
		float share = 0.f;
		if (_window && turn.on())
		{
			const float k = float(_decks.front().level->getHeading()) + turn.by / eighth;
			from = pictureAt(int(std::floor(k)));
			towards = pictureAt(int(std::floor(k)) + 1);
			share = k - std::floor(k);
			if (!from || !towards || picturesOf.of != _decks.front().of)
				from = towards = nullptr;
			else
				from->used = towards->used = ++pictureUses;
		}
		const bool turned = from != nullptr;
		const bool whole = turned || _into;
		const float underneath = turned ? -lowest : 0.f;   //from the lowest deck's floor to the shown one's
		const swing none, &swung = turned ? turn : none;
		sf::View view;
		if (_into)
			view = sf::View(sf::FloatRect(pictureFrom, sf::Vector2f(pictureSize)));
		else
			view = _window->getView();
		const float scale = float(size.x) / view.getSize().x;   //screen px per world px
		const sf::FloatRect seen(view.getCenter() - view.getSize() * 0.5f, view.getSize());
		onScreen = _decks.front().level;
		for (const deck& d : _decks)
			if (d.moved == sf::Transform::Identity && !d.builtOnly)
				onScreen = d.level;

		//each deck's scan, and where its rooms start among all the decks' (rooms are numbered across them)
		std::vector<deckScan*> deckScans;
		std::vector<int> roomBase, roomCounts;
		int roomTotal = 0;
		for (const deck& d : _decks)
		{
			deckScans.push_back(&scanOf(*d.level, d.ground != nullptr));
			roomBase.push_back(roomTotal);
			roomCounts.push_back(deckScans.back()->roomCount);
			roomTotal += deckScans.back()->roomCount;
		}
		//(a ship's front edges, and so its roofs' rooms, are not the same at every heading: in its pictures all its roofs are
		//one room, after the others)
		if (whole)
		{
			roomTotal = 0;
			for (size_t k = 0; k < _decks.size(); k++)
				if (!_decks[k].roof)
				{
					roomBase[k] = roomTotal;
					roomTotal += roomCounts[k];
				}
			bool counted = false;
			for (size_t k = 0; k < _decks.size(); k++)
				if (_decks[k].roof)
				{
					roomBase[k] = roomTotal;
					roomCounts[k] = counted ? 0 : 1;
					counted = true;
				}
		}

		//every sprite drawn, in the game's order, as it lands on the screen's grid, that meets _within (the screen, or a patch
		//of it). with _withFigures, who is on a deck (the player) too: after the last tile it is over, then the front walls
		//of the tiles it is over again (in front of it)
		//(the decks share one grid, each moved onto it by its offset: they are drawn row by row of it together, so a body
		//beside the deck on screen overlaps it as its own sprites do)
		//(a ship parked turned has a grid of its own: paintParts)
		std::vector<paintParts::item> onGrids;
		for (const deck& d : _decks)
			onGrids.push_back({ d.level, d.offset, &d.moved, d.grid, d.lift });
		const paintParts paintOrder(onGrids);
		//(the terrain: a row's in runs, each tile's before anything on that tile of the row; _visitGround(deck, row, from x,
		//to x) in the deck's own tiles)
		auto shutIn = [&](size_t _k, sf::Vector2i _tile) {
			const deckScan& s = *deckScans[_k];
			const size_t room = size_t(s.rooms[size_t(_decks[_k].level->coords2TileIndex(_tile.x, _tile.y))]);
			return _decks[_k].level->hasFloor(_tile) && room < s.openSided.size() && !s.openSided[room];
		};
		auto eachThingOf = [&](const paintParts::part& _part, auto&& _visit, auto&& _visitFigure, auto&& _visitGround, const sf::FloatRect& _within, bool _withFigures) {
			const std::vector<size_t>& those = _part.decks;
			int left = 1, top = 1, right = 0, bottom = 0;
			for (const size_t k : those)
			{
				const deck& d = _decks[k];
				const int l = 1 + d.offset.x, t = 1 + d.offset.y, r = int(d.level->getSizeW()) + d.offset.x, b = int(d.level->getSizeH()) + d.offset.y;
				const bool first = k == those.front();
				left = first ? l : std::min(left, l);
				top = first ? t : std::min(top, t);
				right = first ? r : std::max(right, r);
				bottom = first ? b : std::max(bottom, b);
			}
			//only the tiles that can show in _within (a big site's grid is mostly off it)
			{
				int sl = 0, st = 0, sr = -1, sb = -1;
				for (const size_t k : those)
				{
					const bool first = k == those.front();
					int l, t, r, b;
					tilesSeen(*_decks[k].level, _decks[k].moved, _decks[k].offset, _within, drawMargin + (_decks[k].ground ? _decks[k].ground->reachPx() : 0.f), l, t, r, b);
					sl = first ? l : std::min(sl, l);
					st = first ? t : std::min(st, t);
					sr = first ? r : std::max(sr, r);
					sb = first ? b : std::max(sb, b);
				}
				left = std::max(left, sl);
				top = std::max(top, st);
				right = std::min(right, sr);
				bottom = std::min(bottom, sb);
			}
			//with terrain about, nearly all the tiles there are bare: of a deck drawn built-only just the ones with something on
			//them, or someone, are gone to, and of the others (a parked ship's own, its blank grid showing) their own tiles,
			//not the whole land's. in the same order as going to them all
			struct stop { int y, x; size_t deck; };
			std::vector<stop> stops;
			bool onlyStops = false;
			for (const size_t k : those)
				onlyStops = onlyStops || _decks[k].ground;
			for (const size_t k : those)
				onlyStops = onlyStops && turning::wrap(_decks[k].level->getHeading()) == 0;
			std::vector<size_t> entire;   //those gone all over
			int entireLeft = right + 1, entireRight = left - 1;
			if (onlyStops)
			{
				for (const size_t k : those)
				{
					const deck& d = _decks[k];
					const int wide = int(d.level->getSizeW());
					if (!d.builtOnly)
					{
						entire.push_back(k);
						entireLeft = std::max(left, std::min(entireLeft, 1 + d.offset.x));
						entireRight = std::min(right, std::max(entireRight, wide + d.offset.x));
						continue;
					}
					auto add = [&](int _x, int _y) {
						const int gx = _x + d.offset.x, gy = _y + d.offset.y;
						if (gx >= left && gx <= right && gy >= top && gy <= bottom)
							stops.push_back({ gy, gx, k });
					};
					for (const int i : d.level->builtTiles())
						add(i % wide + 1, i / wide + 1);
					if (_withFigures)
						for (const figure* f : d.figures)
							add(f->after.x, f->after.y);
				}
				std::sort(stops.begin(), stops.end(), [](const stop& _a, const stop& _b) {
					return _a.y != _b.y ? _a.y < _b.y : _a.x != _b.x ? _a.x < _b.x : _a.deck < _b.deck; });
				stops.erase(std::unique(stops.begin(), stops.end(), [](const stop& _a, const stop& _b) {
					return _a.y == _b.y && _a.x == _b.x && _a.deck == _b.deck; }), stops.end());
			}
			size_t nextStop = 0;
			std::vector<int> groundDone(_decks.size(), 0);
			//(decks drawn together are all turned the same way; one with terrain never is, so there a row is one of the grid's)
			const turning::order order{ _decks[those.front()].level->getHeading(), left, top, right, bottom };
			for (int row = 0; left <= right && top <= bottom && row < order.rows(); row++)
			{
				const int gy = top + row;
				//(of a grid with a turned ship in it, only what is behind that, or in front: this row's from fromX to toX)
				int fromX = left, toX = right;
				if (_part.slice >= 0)
					paintOrder.rowOf(_part.slice, gy, left, right, fromX, toX);
				int groundFrom = left, groundTo = right;
				if (_part.slice >= 0)
					paintOrder.rowOf(_part.slice, gy, left, right, groundFrom, groundTo, true);
				for (const size_t k : those)
					groundDone[k] = groundFrom - 1 - _decks[k].offset.x;
				auto groundUpTo = [&](int _gx) {
					for (const size_t k : those)
					{
						const deck& d = _decks[k];
						if (!d.ground)
							continue;
						const int y = gy - d.offset.y, x1 = std::min(std::min(_gx, groundTo) - d.offset.x, d.ground->width());
						if (y < 1 || y > d.ground->depth() || x1 <= groundDone[k])
							continue;
						if (d.ground->anything(y, groundDone[k] + 1, x1) && d.moved.transformRect(d.ground->rowBounds(y, groundDone[k] + 1, x1)).intersects(_within))
							_visitGround(k, y, groundDone[k] + 1, x1);
						groundDone[k] = x1;
					}
				};
				auto visitTile = [&](size_t k, sf::Vector2i onGrid) {
						const deck& d = _decks[k];
						isometricLevel& level = *d.level;
						const int gx = onGrid.x, x = onGrid.x - d.offset.x, y = onGrid.y - d.offset.y;
						const bool shows = _part.slice < 0 || (gx >= fromX && gx <= toX);
						if (!level.isInLevel(sf::Vector2i(x, y)) || !level.inArea(sf::Vector2i(x, y)))
							return;
						tile& t = level.levelTiles[size_t(level.coords2TileIndex(x, y))];
						//(a bare tile of a deck drawn built-only has nothing to draw, but whoever stands there still is: the
						//player out on open ground)
						if (shows && (!d.builtOnly || t.hasAnything()))
						level.eachOnTile(sf::Vector2i(x, y), [&](tileObject* _o) {
							//(what runs under the floor is hidden by it)
							if (!_o->getTexture() || _o->isPart() || (d.builtOnly && _o->layer == tileLayer::background) || subfloor::under(*_o))
								return;
							if (d.noHull && _o->type && _o->type->hull)
								return;
							//(a machine of several tiles is drawn at the last of them, after the roof over the others: shut in, it isn't drawn)
							if (d.roofed && _o->type && _o->type->footprint.x * _o->type->footprint.y > 1 && shutIn(k, sf::Vector2i(x, y)))
								return;
							if (!d.moved.transformRect(_o->getGlobalBounds()).intersects(_within))
								return;
							groundUpTo(gx);
							_visit(k, *_o, sf::Vector2i(x, y));
						});
						if (!_withFigures)
							return;
						for (const figure* f : d.figures)
						{
							//(by where it stands: close by a turned ship, the tile may be under it)
							if (_part.slice >= 0 && f->sprite &&
								paintOrder.sliceAt(d.moved.transformPoint(f->sprite->getPosition()) + sf::Vector2f(0.f, d.lift + f->stands)) != _part.slice)
								continue;
							if (!f->sprite || f->after != sf::Vector2i(x, y) || !d.moved.transformRect(f->sprite->getGlobalBounds()).intersects(_within))
								continue;
							groundUpTo(gx);
							_visitFigure(k, *f);
							for (const sf::Vector2i& o : f->over)
							{
								if (!level.isInLevel(o) || !level.inArea(o))
									continue;
								const tile& under = level.levelTiles[size_t(level.coords2TileIndex(o.x, o.y))];
								for (int i = 0; i < 4; i++)
									if (const int edge = turning::sidesInOrder(level.getHeading())[i]; !turning::inFront(edge, level.getHeading()))
										continue;
									else if (tileObject* wall = const_cast<tileObject*>(under.wallAt(edge)); wall && wall->getTexture() &&
										d.moved.transformRect(wall->getGlobalBounds()).intersects(_within))
										_visit(k, *wall, o);
							}
						}
				};
				if (onlyStops)
				{
					auto stopsBefore = [&](int _x, size_t _deck) {
						for (; nextStop < stops.size() && stops[nextStop].y == gy && (stops[nextStop].x < _x || (stops[nextStop].x == _x && stops[nextStop].deck < _deck)); nextStop++)
							visitTile(stops[nextStop].deck, sf::Vector2i(stops[nextStop].x, gy));
					};
					for (int gx = entireLeft; gx <= entireRight; gx++)
						for (const size_t k : entire)
							if (const int y = gy - _decks[k].offset.y; y >= 1 && y <= int(_decks[k].level->getSizeH()))
							{
								stopsBefore(gx, k);
								visitTile(k, sf::Vector2i(gx, gy));
							}
					stopsBefore(right + 1, 0);
				}
				else
					for (int column = 0; column < order.columns(); column++)
						for (const size_t k : those)
							visitTile(k, order.at(row, column));
				groundUpTo(right);
			}
		};
		auto eachThing = [&](auto&& _visit, auto&& _visitFigure, auto&& _visitGround, const sf::FloatRect& _within, bool _withFigures) {
			for (const paintParts::part& p : paintOrder.list())
				eachThingOf(p, _visit, _visitFigure, _visitGround, _within, _withFigures);
		};
		auto noGround = [](size_t, int, int, int) {};
		auto eachSprite = [&](auto&& _visit, auto&& _visitFigure, const sf::FloatRect& _within, bool _withFigures) {
			eachThing(_visit, _visitFigure, noGround, _within, _withFigures);
		};
		auto noFigure = [](size_t, const figure&) {};
		auto roomOfFigure = [&](size_t _k, const figure& _f) {
			isometricLevel& level = *_decks[_k].level;
			if (!level.isInLevel(_f.tile))
				return 0;
			return roomBase[_k] + deckScans[_k]->rooms[size_t(level.coords2TileIndex(_f.tile.x, _f.tile.y))];
		};
		const sf::Glsl::Vec4 unworn(0.f, 0.f, 0.f, 0.f);
		//(on a ship between two headings: carried round with the floor under it, upright)
		auto movedFigure = [&](size_t _k, const figure& _f) {
			sf::Transform t;
			const sf::Vector2f at = _decks[_k].moved.transformPoint(_f.sprite->getPosition());
			t.translate(swung.place(at, _decks[_k].lift) - at);
			return t * _decks[_k].moved;
		};

		//who moves about (the player) is drawn into the normals, rooms and glow each frame without drawing them all again:
		//they are kept without it, copied, and a patch round each one drawn again in order, it among them. a patch: the
		//screen's pixels round its sprite, and a view that draws only into them
		struct patch { sf::FloatRect world; sf::View view; };
		std::vector<patch> patches;
		{
			const sf::Vector2f topLeft = view.getCenter() - view.getSize() * 0.5f;
			const float perPixelX = view.getSize().x / float(size.x), perPixelY = view.getSize().y / float(size.y);
			for (const deck& d : _decks)
				for (const figure* f : d.figures)
				{
					if (!f->sprite || whole)
						continue;
					const sf::FloatRect bounds = d.moved.transformRect(f->sprite->getGlobalBounds());
					if (!bounds.intersects(seen))
						continue;
					const int left = std::max(int(std::floor((bounds.left - topLeft.x) / perPixelX)) - 2, 0);
					const int top = std::max(int(std::floor((bounds.top - topLeft.y) / perPixelY)) - 2, 0);
					const int right = std::min(int(std::ceil((bounds.left + bounds.width - topLeft.x) / perPixelX)) + 2, int(size.x));
					const int bottom = std::min(int(std::ceil((bounds.top + bounds.height - topLeft.y) / perPixelY)) + 2, int(size.y));
					if (right <= left || bottom <= top)
						continue;
					patch p;
					p.world = sf::FloatRect(topLeft.x + left * perPixelX, topLeft.y + top * perPixelY, (right - left) * perPixelX, (bottom - top) * perPixelY);
					p.view = sf::View(p.world);
					p.view.setViewport(sf::FloatRect(float(left) / size.x, float(top) / size.y, float(right - left) / size.x, float(bottom - top) / size.y));
					patches.push_back(p);
				}
		}
		//the kept pictures' area: the screen and a margin round it. they are drawn again when the view leaves it (or zooms,
		//or the decks change); until then each frame copies them in, moved as the view has moved (to the nearest pixel)
		const sf::Vector2f screenTopLeft = view.getCenter() - view.getSize() * 0.5f;
		const sf::Vector2f perPixel(view.getSize().x / float(size.x), view.getSize().y / float(size.y));
		const bool keptStillCovers = keptArea.width > 0.f && seen.left >= keptArea.left && seen.top >= keptArea.top &&
			seen.left + seen.width <= keptArea.left + keptArea.width && seen.top + seen.height <= keptArea.top + keptArea.height;
		const sf::FloatRect newKeptArea(screenTopLeft - perPixel * float(keptMargin),
			sf::Vector2f(perPixel.x * float(size.x + 2 * keptMargin), perPixel.y * float(size.y + 2 * keptMargin)));
		sf::VertexArray turnQuad(sf::TriangleStrip, 4);
		//a kept picture copied into the one drawn with, and each patch in it cleared to _clear (then drawn again by the caller)
		auto copyAndClear = [&](sf::RenderTexture& _kept, sf::RenderTexture& _into, sf::Color _clear) {
			_into.setView(_into.getDefaultView());
			sf::Sprite kept(_kept.getTexture());
			kept.setPosition(std::round((keptArea.left - screenTopLeft.x) / perPixel.x), std::round((keptArea.top - screenTopLeft.y) / perPixel.y));
			_into.draw(kept, sf::RenderStates(sf::BlendNone));
			for (const patch& p : patches)
			{
				_into.setView(p.view);
				sf::RectangleShape blank(sf::Vector2f(p.world.width, p.world.height));
				blank.setPosition(p.world.left, p.world.top);
				blank.setFillColor(_clear);
				_into.draw(blank, sf::RenderStates(sf::BlendNone));
			}
		};

		frameTiming::mark(nullptr);
		//---- the normals and the rooms: kept, drawn again only when the view, the decks or the content change; and who
		//moves about drawn in each frame ----
		//the ground among the decks, and the shown deck's floor over the haze's level there, px. each thing's height over that
		//level is kept with its room, so the haze on it is the same whichever deck is shown (on a ramp, that changes)
		const deck* land = nullptr;
		for (const deck& d : _decks)
			if (d.ground)
				land = &d;
		const float floorOverHaze = land ? (float(land->levelIndex * terrainTuning::stepsPerDeck) - air.level) * terrainTuning::stepPx - land->lift : 0.f;
		const float heightStep = terrainMesh::depthStep, levelByte = 81.f;   //(from 160 px under that level to 348 over it)
		auto heightByte = [&](float _lift) { return std::clamp(std::round((_lift + floorOverHaze) / heightStep) + levelByte, 1.f, 255.f); };
		//a room's number in its colour's red and green; blue: 0 on a deck's blank grid (no sun on it), else how high the floor
		//its heights are from is over the haze's level (heightByte); alpha: 1
		//out in the open (haze lies there), less inside
		auto roomId = [&](int _room, float _lift) {
			bool open = false;
			for (size_t k = 0; k < _decks.size() && !open; k++)
			{
				const int r = _room - roomBase[k];
				open = r >= 1 && r <= roomCounts[k] && (_decks[k].roof || (size_t(r) < deckScans[k]->outdoor.size() && deckScans[k]->outdoor[size_t(r)]));
			}
			return sf::Glsl::Vec4(float(_room % 256) / 255.f, float(_room / 256) / 255.f, whole ? 1.f : heightByte(_lift) / 255.f, open ? 1.f : 0.6f);
		};
		sf::RenderTexture* roomTarget = &roomsKept;
		sf::RenderTexture* normalTarget = &normalsKept;
		auto roomAndNormal = [&](size_t _k, tileObject& _o, sf::Vector2i _tile) {
			const deck& d = _decks[_k];
			const int room = roomBase[_k] + (whole && d.roof ? 1 : roomOf(*d.level, *deckScans[_k], _o, _tile));
			const sf::Glsl::Vec4 wear = damageLook::wearOf(_o);
			sf::Glsl::Vec4 id = roomId(room, d.lift);
			if (_o.layer == tileLayer::background)
				id.z = 0.f;
			roomPass.setUniform("id", id);
			roomPass.setUniform("wear", wear);
			sf::RenderStates r(sf::BlendNone, d.moved, nullptr, &roomPass);
			roomTarget->draw(_o, r);
			const artMaps& own = mapsFor(_o);
			if (_into)
				highest = std::max(highest, d.lift + own.tallest);
			normalPass.setUniform("normals", own.normals);
			normalPass.setUniform("lift", _into ? d.lift - lowest + 1.f : 0.f);
			normalPass.setUniform("mirrored", _o.getScale().x < 0.f ? 1.f : 0.f);
			normalPass.setUniform("wear", wear);
			r.shader = &normalPass;
			normalTarget->draw(_o, r);
		};
		//the terrain's rooms (runs of tiles in one room: open ground is its deck's open room there) and its normals
		auto roomAndNormalOfGround = [&](size_t _k, int _y, int _x0, int _x1) {
			const deck& d = _decks[_k];
			isometricLevel& level = *d.level;
			auto roomAt = [&](int _x) {
				if (!level.isInLevel(sf::Vector2i(_x, _y)))
					return 0;
				const int r = deckScans[_k]->rooms[size_t(level.coords2TileIndex(_x, _y))];
				return r == 0 ? 0 : roomBase[_k] + r;
			};
			for (int from = _x0; from <= _x1;)
			{
				const int room = roomAt(from);
				int to = from;
				while (to < _x1 && roomAt(to + 1) == room)
					to++;
				flatPass.setUniform("id", roomId(room, d.lift));
				flatPass.setUniform("under", 1.f);
				d.ground->draw(*roomTarget, sf::RenderStates(sf::BlendNone, d.moved, nullptr, &flatPass), terrainMesh::set::depths, _y, from, to);
				from = to + 1;
			}
			d.ground->draw(*normalTarget, sf::RenderStates(sf::BlendNone, d.moved, nullptr, nullptr), terrainMesh::set::normals, _y, _x0, _x1);
		};
		auto roomAndNormalOfFigure = [&](size_t _k, const figure& _f) {
			const int room = roomOfFigure(_k, _f);
			roomPass.setUniform("id", roomId(room, _decks[_k].lift + _f.stands));
			roomPass.setUniform("wear", unworn);
			sf::RenderStates r(sf::BlendNone, movedFigure(_k, _f), nullptr, &roomPass);
			roomTarget->draw(*_f.sprite, r);
			if (_f.normals)
			{
				normalPass.setUniform("normals", *_f.normals);
				normalPass.setUniform("lift", turned ? _decks[_k].lift + underneath : 0.f);
				normalPass.setUniform("mirrored", 0.f);
				normalPass.setUniform("wear", unworn);
				r.shader = &normalPass;
				normalTarget->draw(*_f.sprite, r);
			}
		};
		std::vector<float> key = { view.getSize().x, view.getSize().y, float(mapsGeneration), float(mapsSeen), floorOverHaze };
		for (const deck& d : _decks)
		{
			key.push_back(float(reinterpret_cast<std::uintptr_t>(d.level) & 0xffffff));
			key.push_back(float(d.level->getRevision() & 0xffffff));
			key.push_back(float(d.level->getHeading() + (d.level->isCutLow() ? turning::count : 0)));
			key.push_back(d.ground ? float(d.ground->revision() & 0xffffff) : -1.f);
			const float* m = d.moved.getMatrix();
			key.insert(key.end(), m, m + 16);
		}
		if (_into)
		{
			roomTarget = &_into->rooms;
			normalTarget = &_into->normals;
			keptArea = seen;
			drawnFor.clear();
			glowDrawnFor.clear();
			for (sf::RenderTexture* t : { roomTarget, normalTarget })
			{
				t->setView(view);
				t->clear(sf::Color::Transparent);
			}
			eachThing(roomAndNormal, noFigure, noGround, seen, false);
			roomTarget->display();
			normalTarget->display();
		}
		else if (!turned && (key != drawnFor || !keptStillCovers))
		{
			drawnFor = key;
			keptArea = newKeptArea;
			keptGeneration++;
			const sf::View keptView(keptArea);
			normalsKept.setView(keptView);
			roomsKept.setView(keptView);
			normalsKept.clear(sf::Color(128, 238, 191, 0));
			roomsKept.clear(sf::Color::Transparent);
			eachThing(roomAndNormal, noFigure, roomAndNormalOfGround, keptArea, false);
			normalsKept.display();
			roomsKept.display();
		}
		frameTiming::mark("normals and rooms, when redrawn");
		//a ship between two headings: which height of each picture shows where, then its colours, normals, rooms and glow there
		auto fromPictures = [&](sf::RenderTexture& _onto, sf::RenderTexture picture::*_which, float _what, sf::Color _clear) {
			_onto.setView(view);
			_onto.clear(_clear);
			turnPass.setUniform("what", _what);
			turnPass.setUniform("first", (from->*_which).getTexture());
			turnPass.setUniform("second", (towards->*_which).getTexture());
			_onto.draw(turnQuad, sf::RenderStates(sf::BlendNone, sf::Transform::Identity, nullptr, &turnPass));
			_onto.display();
		};
		if (turned)
		{
			const sf::Vector2f middle = turn.place(turnMiddle), corner = screenTopLeft - middle;
			const float a = share * eighth, b = (share - 1.f) * eighth;
			for (sf::Shader* p : { &spotPass, &turnPass })
			{
				p->setUniform("resolution", sf::Glsl::Vec2(float(size.x), float(size.y)));
				p->setUniform("corner", sf::Glsl::Vec3(corner.x, corner.y, perPixel.x));
				p->setUniform("pictureSize", sf::Glsl::Vec2(sf::Vector2f(pictureSize)));
				p->setUniform("abouts", sf::Glsl::Vec4(from->about.x, from->about.y, towards->about.x, towards->about.y));
				p->setUniform("turns", sf::Glsl::Vec4(std::cos(a), std::sin(a), std::cos(b), std::sin(b)));
				p->setUniform("span", sf::Glsl::Vec3(lowest, std::ceil(highest), share));
			}
			const float r = picturesOf.radius + 72.f, top = middle.y - r * 0.5f - 36.f - highest, bottom = middle.y + r * 0.5f + 36.f - lowest;
			turnQuad[0].position = sf::Vector2f(middle.x - r, top);
			turnQuad[1].position = sf::Vector2f(middle.x + r, top);
			turnQuad[2].position = sf::Vector2f(middle.x - r, bottom);
			turnQuad[3].position = sf::Vector2f(middle.x + r, bottom);
			spotPass.setUniform("first", from->normals.getTexture());
			spotPass.setUniform("second", towards->normals.getTexture());
			spots.setView(view);
			spots.clear(sf::Color::Transparent);
			spots.draw(turnQuad, sf::RenderStates(sf::BlendNone, sf::Transform::Identity, nullptr, &spotPass));
			spots.display();
			turnPass.setUniform("spots", spots.getTexture());
			frameTiming::mark("turning: what shows where");
			fromPictures(normals, &picture::normals, 1.f, sf::Color(128, 238, 191, 0));
			fromPictures(rooms, &picture::rooms, 2.f, sf::Color::Transparent);
			fromPictures(colours, &picture::colours, 0.f, sf::Color::Transparent);
			fromPictures(glows, &picture::glows, 2.f, sf::Color::Transparent);
			roomTarget = &rooms;
			normalTarget = &normals;
			frameTiming::mark("turning: normals, rooms, colours and glow");
		}
		else if (!_into)
		{
			copyAndClear(normalsKept, normals, sf::Color(128, 238, 191, 0));
			copyAndClear(roomsKept, rooms, sf::Color::Transparent);
			roomTarget = &rooms;
			normalTarget = &normals;
			for (const patch& p : patches)
			{
				normals.setView(p.view);
				rooms.setView(p.view);
				eachThing(roomAndNormal, roomAndNormalOfFigure, roomAndNormalOfGround, p.world, true);
			}
			normals.display();
			rooms.display();
		}

		frameTiming::mark("normals and rooms, copied");
		//---- the colours each frame (tool highlights and the power view's shading change them); the glow kept, drawn
		//again when the view, the decks or the tool highlights change, and who moves about drawn in each frame ----
		//the glow levels' rows: the things that light on screen this frame, and the highlights (row 255)
		std::map<const tileObject*, int> rows;
		std::vector<std::pair<size_t, const lightThing*>> onScreenLights;
		for (size_t k = 0; k < _decks.size(); k++)
			for (const lightThing& l : deckScans[k]->lights)
				if (int(rows.size()) < figureRow - 1 && (whole || _decks[k].moved.transformRect(l.object->getGlobalBounds()).intersects(keptArea)))
				{
					rows[l.object] = int(rows.size()) + 1;
					onScreenLights.push_back({ k, &l });
				}
		sf::RenderTexture& colourTarget = _into ? _into->colours : colours;
		if (!turned)
		{
			colourTarget.setView(view);
			colourTarget.clear(sf::Color::Transparent);   //(so its colours come out times their alpha)
			eachThing([&](size_t _k, tileObject& _o, sf::Vector2i) {
				colourTarget.draw(_o, damageLook::statesFor(_o, sf::RenderStates(_decks[_k].moved)));
			}, [&](size_t _k, const figure& _f) {
				colourTarget.draw(*_f.sprite, sf::RenderStates(_decks[_k].moved));
			}, [&](size_t _k, int _y, int _x0, int _x1) {
				_decks[_k].ground->draw(colourTarget, sf::RenderStates(_decks[_k].moved), terrainMesh::set::colours, _y, _x0, _x1);
			}, seen, true);
			colourTarget.display();
		}
		frameTiming::mark("the ground and sprites (colours)");
		//which sprites in the kept area carry a tool's highlight, and its colour (the kept glow shows them)
		std::uint64_t highlights = 1469598103934665603ull;
		if (!whole)
		eachSprite([&](size_t, tileObject& _o, sf::Vector2i) {
			if (highlighted(_o.getColor()))
			{
				highlights = (highlights ^ std::uint64_t(reinterpret_cast<std::uintptr_t>(&_o))) * 1099511628211ull;
				highlights = (highlights ^ std::uint64_t(_o.getColor().toInteger())) * 1099511628211ull;
			}
		}, noFigure, keptArea, false);
		sf::RenderTexture* glowTarget = &glowsKept;
		auto glowOf = [&](size_t _k, tileObject& _o, sf::Vector2i) {
			const sf::RenderStates states(sf::BlendNone, _decks[_k].moved, nullptr, nullptr);
			const bool lit = highlighted(_o.getColor());
			const auto row = rows.find(&_o);
			const artMaps* m = row != rows.end() || lit ? &mapsFor(_o) : nullptr;
			if (!lit && (!m || !m->glows))
			{
				//nothing on it glows: black
				sf::RenderStates black = states;
				blackPass.setUniform("wear", damageLook::wearOf(_o));
				black.shader = &blackPass;
				glowTarget->draw(_o, black);
				return;
			}
			glowPass.setUniform("glowMap", m->glow);
			glowPass.setUniform("row", !lit ? float(row->second) / 255.f : 0.f);
			glowPass.setUniform("highlight", lit ? 1.f : 0.f);
			glowPass.setUniform("wear", damageLook::wearOf(_o));
			sf::RenderStates glowing = states;
			glowing.shader = &glowPass;
			glowTarget->draw(_o, glowing);
		};
		auto glowOfGround = [&](size_t _k, int _y, int _x0, int _x1) {
			flatPass.setUniform("id", sf::Glsl::Vec4(0.f, 0.f, 0.f, 0.f));
			flatPass.setUniform("under", 0.f);
			_decks[_k].ground->draw(*glowTarget, sf::RenderStates(sf::BlendNone, _decks[_k].moved, nullptr, &flatPass), terrainMesh::set::colours, _y, _x0, _x1);
		};
		auto glowOfFigure = [&](size_t _k, const figure& _f) {
			sf::RenderStates states(sf::BlendNone, movedFigure(_k, _f), nullptr, nullptr);
			if (_f.glow)
			{
				glowPass.setUniform("glowMap", *_f.glow);
				glowPass.setUniform("row", float(figureRow) / 255.f);
				glowPass.setUniform("highlight", 0.f);
				glowPass.setUniform("wear", unworn);
				states.shader = &glowPass;
			}
			else
			{
				blackPass.setUniform("wear", unworn);
				states.shader = &blackPass;
			}
			glowTarget->draw(*_f.sprite, states);
		};
		std::vector<float> glowKey = drawnFor;
		glowKey.insert(glowKey.end(), { float(keptGeneration & 0xffffff), float(highlights & 0xffffff), float((highlights >> 24) & 0xffffff),
			float(highlights >> 48), float(rows.size()) });
		if (_into)
		{
			glowTarget = &_into->glows;
			glowTarget->setView(view);
			glowTarget->clear(sf::Color::Transparent);
			eachThing(glowOf, noFigure, noGround, seen, false);
			glowTarget->display();
			return true;
		}
		if (turned)
		{
			//who is on it, over it (what stands nearer hides them)
			glowTarget = &glows;
			for (size_t k = 0; k < _decks.size(); k++)
				for (const figure* f : _decks[k].figures)
				{
					if (!f->sprite)
						continue;
					const float stands = swung.place(_decks[k].moved.transformPoint(f->sprite->getPosition()), _decks[k].lift).y + _decks[k].lift - turn.about.y;
					sf::Shader* const passes[] = { &roomPass, &normalPass, &glowPass, &blackPass, &figurePass };
					for (sf::Shader* p : passes)
					{
						p->setUniform("spots", spots.getTexture());
						p->setUniform("behind", sf::Glsl::Vec4(1.f, stands, _decks[k].lift, 0.f));
						p->setUniform("screen", sf::Glsl::Vec4(float(size.x), screenTopLeft.y - turn.about.y, perPixel.y, float(size.y)));
						p->setUniform("lowestDeck", lowest);
					}
					colours.draw(*f->sprite, sf::RenderStates(sf::BlendAlpha, movedFigure(k, *f), nullptr, &figurePass));
					roomAndNormalOfFigure(k, *f);
					glowOfFigure(k, *f);
					for (sf::Shader* p : passes)
						p->setUniform("behind", unworn);
				}
			for (sf::RenderTexture* t : { &colours, &normals, &rooms, &glows })
				t->display();
		}
		else if (glowKey != glowDrawnFor)
		{
			glowDrawnFor = glowKey;
			glowsKept.setView(sf::View(keptArea));
			glowsKept.clear(sf::Color::Transparent);
			eachThing(glowOf, noFigure, glowOfGround, keptArea, false);
			glowsKept.display();
		}
		if (!turned)
		{
			copyAndClear(glowsKept, glows, sf::Color::Transparent);
			glowTarget = &glows;
			for (const patch& p : patches)
			{
				glows.setView(p.view);
				eachThing(glowOf, glowOfFigure, glowOfGround, p.world, true);
			}
			glows.display();
		}

		frameTiming::mark("what glows");
		//---- this frame's lights, from the simulation ----
		struct onLight { sf::Vector2f floor; float lift; sf::Vector3f colour; float reach; int room; sf::Vector2f way; float spotCos = -2.f; };
		std::vector<onLight> lights;
		std::fill(levelPixels.begin(), levelPixels.end(), sf::Uint8(0));
		auto setLevel = [&](int _row, sf::Vector3f _level) {
			auto byte = [](float _v) { return sf::Uint8(std::clamp(_v * 0.5f * 255.f, 0.f, 255.f)); };   //halved: up to 2
			levelPixels[size_t(_row) * 4] = byte(_level.x);
			levelPixels[size_t(_row) * 4 + 1] = byte(_level.y);
			levelPixels[size_t(_row) * 4 + 2] = byte(_level.z);
			levelPixels[size_t(_row) * 4 + 3] = 255;
		};
		setLevel(highlightRow, sf::Vector3f(0.85f, 0.85f, 0.85f));
		setLevel(figureRow, sf::Vector3f(1.3f, 1.3f, 1.3f));
		//per deck: each electrical device's share of its rated power (by its machine), whether each generator runs,
		//and the networks that have a generator (a lamp on one of those with no power has had its power fail)
		struct deviceState { float share = 0.f; bool running = false; bool failed = false; };
		std::vector<std::map<const tileObject*, deviceState>> devicesOf(_decks.size());
		std::vector<std::map<const tileObject*, float>> speedsOf(_decks.size());
		for (size_t k = 0; k < _decks.size(); k++)
		{
			const deck& d = _decks[k];
			if (d.machines)
				for (const processorState& state : d.machines->machines())
					if (state.machine)
						speedsOf[k][&state.machine->machine()] = float(state.speed);
			if (!d.power)
				continue;
			const electricalNetwork& power = *d.power;
			std::set<int> withSource;
			for (const electricalDevice& device : power.devices())
				if (device.isSource)
					withSource.insert(device.island);
			for (int i = 0; i < int(power.devices().size()); i++)
			{
				const electricalDevice& device = power.devices()[size_t(i)];
				const networkNode& node = power.network().nodes()[size_t(device.node)];
				if (node.level != d.levelIndex || node.tileIndex >= int(d.level->levelTiles.size()))
					continue;
				//the device is the objectOnNode-th electrical object on its tile (as powerView finds it)
				tileObject* sprite = nullptr;
				int electricalIndex = 0;
				for (tileObject* object : d.level->levelTiles[size_t(node.tileIndex)].allObjects())
				{
					if (!object->type || !electricalMedium.hasNode(*object))
						continue;
					if (electricalIndex++ == device.objectOnNode)
					{
						sprite = object;
						break;
					}
				}
				if (!sprite || sprite->type != device.type)
					continue;
				deviceState& s = devicesOf[k][&sprite->machine()];
				if (device.isSource)
				{
					const generatorState* state = power.generatorStatus(i);
					const bool trip = state && state->tripped;
					s.running = device.switchedOn && !trip;
					//a generator tripping throws sparks
					const auto key = std::make_pair(&power, node.level * 1000000 + node.tileIndex * 16 + device.key.ordinal);
					if (trip && !tripped[key] && options.particles)
						sparksWanted.push_back({ d.level, node.tile });
					tripped[key] = trip;
					continue;
				}
				const double rated = electrical::ratedLoadWatts(device.type->electrical);
				s.share = std::max(s.share, float(rated > 0.0 ? std::clamp(device.power.real() / rated, 0.0, 1.2) : 0.0));
				//its power has failed: its network has a generator, or there is one on the deck that has stopped or broken
				s.failed = withSource.count(device.island) > 0 || deckScans[k]->generator;
			}
			//cables past their insulation's rating spark now and then, more often the hotter they are
			for (const networkNode& node : power.network().nodes())
			{
				if (node.level != d.levelIndex || node.conductors == 0)
					continue;
				const double celsius = power.cableTemperature(int(&node - power.network().nodes().data()));
				if (!std::isfinite(celsius) || celsius < thermalEffects::cableHot)
					continue;
				float& due = cableDue[{ d.level, node.tileIndex }];
				due -= dt;
				if (due <= 0.f)
				{
					if (options.particles)
						sparksWanted.push_back({ d.level, node.tile });
					const double heat = std::clamp((celsius - thermalEffects::cableHot) / (thermalEffects::cableOverheating - thermalEffects::cableHot), 0.0, 2.0);
					due = uniform(0.4f, 1.6f) * float(3.0 / (0.3 + heat));
				}
			}
		}
		//(on a ship between two headings, all heights are from its lowest deck's floor: a lamp is put by the point under it there)
		auto lampAt = [&](size_t _k, sf::Vector2f _floor) {
			return swung.place(_floor, _decks[_k].lift) + sf::Vector2f(0.f, turned ? _decks[_k].lift + underneath : 0.f);
		};
		for (const auto& [k, l] : onScreenLights)
		{
			const deck& d = _decks[k];
			const lightProperties& p = l->object->type->light;
			const tileObject* machine = &l->object->machine();
			const auto device = devicesOf[k].find(machine);
			const deviceState state = device != devicesOf[k].end() ? device->second : deviceState();
			float on = 1.f;
			bool red = false;
			switch (p.follows)
			{
			case lightDriver::power:
				on = state.share;
				if (on < 0.02f && p.emergency && options.emergency && state.failed)
					red = true;
				break;
			case lightDriver::running:
				on = state.running ? 1.f : 0.f;
				red = !state.running && device != devicesOf[k].end();
				break;
			case lightDriver::working:
			{
				const auto speed = speedsOf[k].find(machine);
				const float s = speed != speedsOf[k].end() ? speed->second : 0.f;
				on = s > 0.f ? 0.3f + 0.7f * s : 0.1f;
				break;
			}
			case lightDriver::always:
				on = 1.f;
				break;
			case lightDriver::blink:
				on = beacon(clock);
				break;
			}
			if (p.flicker > 0.0)
				on *= float(1.0 - p.flicker) + float(p.flicker) * fire(clock + l->phase);
			//a damaged light stutters: now and then it drops out for a moment, more often the worse it is
			const float damage = float(machine->damage());
			if (damage > 0.2f)
			{
				const float h = std::fmod(std::abs(std::sin((std::floor(clock * 14.f) + l->phase * 13.f) * 12.9898f) * 43758.5453f), 1.f);
				if (h < damage * 0.45f)
					on *= 0.15f;
			}
			sf::Vector3f glow(1.3f * on, 1.3f * on, 1.3f * on);
			const sf::Vector3f own(p.colour.r / 255.f, p.colour.g / 255.f, p.colour.b / 255.f);
			sf::Vector3f colour = own * float(p.brightness) * on;
			float reach = float(p.reach);
			if (red)
			{
				//a lamp on its emergency battery, or a generator that has stopped: red, pulsing or blinking
				const float r = p.follows == lightDriver::power ? pulse(clock) : (blinkOn(clock) ? 1.f : 0.f);
				glow = sf::Vector3f(1.6f, 0.12f, 0.08f) * r;
				colour = sf::Vector3f(1.f, 0.1f, 0.06f) * (p.follows == lightDriver::power ? 1.5f * r : 0.8f * r);
				reach = p.follows == lightDriver::power ? std::min(reach, 8.f) : std::min(reach, 3.5f);
			}
			setLevel(rows[l->object], glow);
			if (colour.x + colour.y + colour.z > 0.003f && p.brightness > 0.0)
				lights.push_back({ lampAt(k, d.moved.transformPoint(l->floor)), float(p.height) + (turned ? d.lift + underneath : 0.f), colour, reach, roomBase[k] + l->room });
		}

		//torches: a cone of light along the floor ahead of whoever carries one, in the room of the tile it shines from
		for (size_t k = 0; k < _decks.size(); k++)
			for (const figure* f : _decks[k].figures)
			{
				if (f->torchReach <= 0.f)
					continue;
				isometricLevel& level = *_decks[k].level;
				const sf::Vector2i from = level.tileAtWorld(f->torchFloor);
				const bool inside = level.isInLevel(from) && level.inArea(from) && level.hasFloor(from) == level.hasFloor(f->tile);
				const int room = inside ? roomBase[k] + deckScans[k]->rooms[size_t(level.coords2TileIndex(from.x, from.y))] : roomOfFigure(k, *f);
				sf::Vector2f way(f->torchWay.x, f->torchWay.y * 2.f);
				const float length = std::sqrt(way.x * way.x + way.y * way.y);
				way = length > 0.f ? way / length : sf::Vector2f(0.f, 1.f);
				if (turned)
					way = sf::Vector2f(way.x * std::cos(turn.by) - way.y * std::sin(turn.by), way.x * std::sin(turn.by) + way.y * std::cos(turn.by));
				lights.push_back({ lampAt(k, _decks[k].moved.transformPoint(f->torchFloor)), f->torchHeight + (turned ? _decks[k].lift + underneath : 0.f), f->torchColour * 1.7f, f->torchReach, room, way,
					std::cos(f->torchHalfAngle) });
			}

		//sparks asked for (by the panel, a hot cable, a tripped generator), with a flash that lights their room
		if (randomSparksWanted)
		{
			randomSparksWanted = false;
			for (size_t k = 0; k < _decks.size(); k++)
				if (_decks[k].level == onScreen && !deckScans[k]->cables.empty())
					sparksWanted.push_back({ onScreen, deckScans[k]->cables[size_t(random() % deckScans[k]->cables.size())] });
		}
		for (const auto& [level, at] : sparksWanted)
			for (size_t k = 0; k < _decks.size(); k++)
			{
				isometricLevel& here = *_decks[k].level;
				if (&here != level || !here.isInLevel(at))
					continue;
				const sf::Vector2f where = swung.place(_decks[k].moved.transformPoint(here.tileCentreWorld(sf::Vector2f(at))), _decks[k].lift);
				if (options.particles)
					burst(where, level);
				flashes.push_back({ level, where, deckScans[k]->rooms[size_t(here.coords2TileIndex(at.x, at.y))], 0.f });
			}
		sparksWanted.clear();
		for (flash& f : flashes)
		{
			f.age += dt;
			for (size_t k = 0; k < _decks.size(); k++)
				if (_decks[k].level == f.level && f.age < 0.35f)
				{
					const float fade = 1.f - f.age / 0.35f;
					lights.push_back({ f.at, 8.f, sf::Vector3f(1.f, 0.85f, 0.55f) * (3.5f * fade * fade * uniform(0.6f, 1.f)), 6.f, roomBase[k] + f.room });
				}
		}
		flashes.erase(std::remove_if(flashes.begin(), flashes.end(), [](const flash& _f) { return _f.age >= 0.35f; }), flashes.end());
		levels.update(levelPixels.data());
		lightCount = int(lights.size());

		//---- the light picture: a quad a light, adding ----
		lightMap.setView(view);
		lightMap.clear(sf::Color::Black);
		lightPass.setUniform("normals", normals.getTexture());
		lightPass.setUniform("rooms", rooms.getTexture());
		lightPass.setUniform("resolution", sf::Glsl::Vec2(float(size.x), float(size.y)));
		lightPass.setUniform("useRooms", options.rooms ? 1.f : 0.f);
		lightPass.setUniform("useNormals", options.normalMaps ? 1.f : 0.f);
		lightPass.setUniform("scale", scale);
		lightPass.setUniform("heightScale", heightScale);
		lightPass.setUniform("shadow", 0.f);
		//the sun: over the whole screen, a pass for each room out in the open. first: what the shadows then take off again is
		//only its light
		if (sun && sunNow.on())
		{
			const sunlight* sun = &sunNow;
			const float az = sun->azimuth * 3.14159265f / 180.f, el = sun->elevation * 3.14159265f / 180.f;
			//the way to it along the floor on the screen, in the floor's frame (y doubled), then up
			sf::Vector2f way(std::sin(az), -std::cos(az) * 2.f);
			way /= std::sqrt(way.x * way.x + way.y * way.y);
			const sf::Vector3f toSun(way.x * std::cos(el), way.y * std::cos(el), std::sin(el));
			lightPass.setUniform("directional", 1.f);
			lightPass.setUniform("lightPos", sf::Glsl::Vec3(toSun.x, toSun.y, toSun.z));
			lightPass.setUniform("colour", sf::Glsl::Vec3(sun->colour.x * sun->strength * 0.5f, sun->colour.y * sun->strength * 0.5f, sun->colour.z * sun->strength * 0.5f));
			lightPass.setUniform("spot", sf::Glsl::Vec3(0.f, 0.f, -2.f));
			lightPass.setUniform("useRooms", 1.f);
			sf::VertexArray quad(sf::TriangleStrip, 4);
			quad[0].position = sf::Vector2f(seen.left, seen.top);
			quad[1].position = sf::Vector2f(seen.left + seen.width, seen.top);
			quad[2].position = sf::Vector2f(seen.left, seen.top + seen.height);
			quad[3].position = sf::Vector2f(seen.left + seen.width, seen.top + seen.height);
			for (size_t k = 0; k < _decks.size(); k++)
				for (int r = 1; r <= roomCounts[k]; r++)
				{
					if (!_decks[k].roof && (size_t(r) >= deckScans[k]->outdoor.size() || !deckScans[k]->outdoor[size_t(r)]))
						continue;
					const int room = roomBase[k] + r;
					lightPass.setUniform("room", sf::Glsl::Vec2(float(room % 256), float(room / 256)));
					lightMap.draw(quad, sf::RenderStates(sf::BlendAdd, sf::Transform::Identity, nullptr, &lightPass));
				}
			//a ship in the air: its shadow, on all but itself. under rain clouds there is hardly one, its edge lost
			//(a sky with air lights it a little; what the ground about it throws back does even without)
			for (const shadowCaster& c : casters)
			{
				const float strength = c.strength * (air.on() ? 0.72f : 0.88f) * (1.f - 0.65f * wetness);
				const outline* o = strength > 0.01f ? outlineOf(c) : nullptr;
				if (!o)
					continue;
				lightMap.setActive(true);
				const float deckPx = float(terrainTuning::stepsPerDeck) * terrainTuning::stepPx, soft = 0.025f + 0.12f * wetness;
				const int count = std::min(int(c.decks.size()), 4);
				//where it can fall on the screen: from the ground at its lowest to as high as a picture's heights go
				const sf::Vector2f away = sf::Vector2f(-toSun.x, -toSun.y * 0.5f) / std::max(toSun.z, 0.02f) * heightScale;
				const float top = c.height + float(count) * deckPx, low = std::min(c.under, 0.f) - deckPx, high = 255.f;
				sf::Vector2f least(1e9f, 1e9f), most(-1e9f, -1e9f);
				for (const float z : { low, high })
					for (const float from : { c.height, top })
					{
						const float up = std::max(from - z, 0.f), edge = 2.f + soft * up;
						const sf::Vector2f at = sf::Vector2f(o->area.left, o->area.top) + c.toFloor + away * up - sf::Vector2f(0.f, z);
						least = sf::Vector2f(std::min(least.x, at.x - edge), std::min(least.y, at.y - edge));
						most = sf::Vector2f(std::max(most.x, at.x + o->area.width + edge), std::max(most.y, at.y + o->area.height + edge));
					}
				sf::FloatRect on;
				if (!sf::FloatRect(least, most - least).intersects(seen, on))
					continue;
				const sf::Vector2f first = (sf::Vector2f(o->area.left, o->area.top) + c.toFloor - sf::Vector2f(seen.left, seen.top)) * scale;
				lightPass.setUniform("shadow", strength);
				lightPass.setUniform("outline", o->picture->getTexture());
				lightPass.setUniform("outlineArea", sf::Glsl::Vec4(first.x, first.y, o->area.width * scale, o->area.height * scale));
				lightPass.setUniform("decks", sf::Glsl::Vec4(c.height * scale, deckPx * scale, float(count), soft));
				quad[0].position = sf::Vector2f(on.left, on.top);
				quad[1].position = sf::Vector2f(on.left + on.width, on.top);
				quad[2].position = sf::Vector2f(on.left, on.top + on.height);
				quad[3].position = sf::Vector2f(on.left + on.width, on.top + on.height);
				const sf::BlendMode takenOff(sf::BlendMode::One, sf::BlendMode::One, sf::BlendMode::ReverseSubtract, sf::BlendMode::Zero, sf::BlendMode::One, sf::BlendMode::Add);
				for (size_t k = 0; k < _decks.size(); k++)
				{
					if (_decks[k].of == c.of)
						continue;
					lightPass.setUniform("ground", sf::Glsl::Vec2(_decks[k].lift * scale, c.under * scale));
					for (int r = 1; r <= roomCounts[k]; r++)
					{
						if (!_decks[k].roof && (size_t(r) >= deckScans[k]->outdoor.size() || !deckScans[k]->outdoor[size_t(r)]))
							continue;
						const int room = roomBase[k] + r;
						lightPass.setUniform("room", sf::Glsl::Vec2(float(room % 256), float(room / 256)));
						lightMap.draw(quad, sf::RenderStates(takenOff, sf::Transform::Identity, nullptr, &lightPass));
					}
				}
				lightPass.setUniform("shadow", 0.f);
			}
			lightPass.setUniform("directional", 0.f);
			lightPass.setUniform("useRooms", options.rooms ? 1.f : 0.f);
		}
		for (const onLight& l : lights)
		{
			const float r = l.reach * perMetre;
			const sf::FloatRect area(l.floor.x - r, l.floor.y - r * 0.5f - tallest, 2.f * r, r + tallest);
			if (!area.intersects(seen))
				continue;
			const sf::Vector2i at = lightMap.mapCoordsToPixel(l.floor, view);
			lightPass.setUniform("lightPos", sf::Glsl::Vec3(float(at.x), float(at.y), l.lift * heightScale * scale));
			lightPass.setUniform("colour", sf::Glsl::Vec3(l.colour.x * 0.5f, l.colour.y * 0.5f, l.colour.z * 0.5f));
			lightPass.setUniform("radius", r * scale);
			lightPass.setUniform("room", sf::Glsl::Vec2(float(l.room % 256), float(l.room / 256)));
			lightPass.setUniform("spot", sf::Glsl::Vec3(l.way.x, l.way.y, l.spotCos));
			sf::VertexArray quad(sf::TriangleStrip, 4);
			quad[0].position = sf::Vector2f(area.left, area.top);
			quad[1].position = sf::Vector2f(area.left + area.width, area.top);
			quad[2].position = sf::Vector2f(area.left, area.top + area.height);
			quad[3].position = sf::Vector2f(area.left + area.width, area.top + area.height);
			lightMap.draw(quad, sf::RenderStates(sf::BlendAdd, sf::Transform::Identity, nullptr, &lightPass));
		}
		lightMap.display();

		frameTiming::mark("lamps and sun");
		//---- the scene: the colours lit, the glow added ----
		scene.setView(scene.getDefaultView());
		{
			const float a = std::max(options.ambient, _viewOn ? options.viewAmbient : outside ? options.outsideAmbient * outsideShare : 0.f);
			composite.setUniform("texture", sf::Shader::CurrentTexture);
			composite.setUniform("light", lightMap.getTexture());
			composite.setUniform("glow", glows.getTexture());
			composite.setUniform("levels", levels);
			composite.setUniform("solid", overBackdrop ? 0.f : 1.f);
			composite.setUniform("ambient", sf::Glsl::Vec3(a, a, std::min(1.f, a * 1.06f)));
			//the haze: over decks with terrain, or beside them, or flying over them (not while a view is read)
			const bool hazy = (land || overGround) && (air.on() || wetness > 0.f) && !_viewOn;
			if (hazy)
			{
				const sunlight& now = sunNow;
				const float high = std::sqrt(std::max(std::sin(now.elevation * 3.14159265f / 180.f), 0.f)) * now.strength * 0.5f;
				composite.setUniform("haze", sf::Glsl::Vec4(air.colour.x * (a + skyLight.x + now.colour.x * high), air.colour.y * (a + skyLight.y + now.colour.y * high),
					air.colour.z * (a + skyLight.z + now.colour.z * high), air.all));
				composite.setUniform("hazeLow", sf::Glsl::Vec3(air.low, land ? 0.f : (floorOverGround * float(terrainTuning::stepsPerDeck) - air.level) * terrainTuning::stepPx - underneath, clock));
				composite.setUniform("floors", turned ? sf::Glsl::Vec2(0.f, 0.f) : sf::Glsl::Vec2(heightStep, levelByte));
				//(where the site's first tile is at the terrain's foot: that stays by the ground whichever deck, or ship on it, is shown)
				const sf::Vector2f foot = land ? land->moved.transformPoint(land->level->tileCentreWorld(sf::Vector2f(1.f, 1.f))) +
					sf::Vector2f(0.f, float(land->levelIndex * terrainTuning::stepsPerDeck) * terrainTuning::stepPx) : sf::Vector2f();
				composite.setUniform("skyLight", sf::Glsl::Vec3(skyLight));
				composite.setUniform("rain", sf::Glsl::Vec3(wetness, clock, scale));
				composite.setUniform("seen", sf::Glsl::Vec4(seen.left - foot.x, seen.top - foot.y, seen.width, seen.height));
				composite.setUniform("normals", normals.getTexture());
				composite.setUniform("rooms", rooms.getTexture());
				composite.setUniform("ripples", terrainMesh::ripples());
			}
			else
			{
				composite.setUniform("haze", sf::Glsl::Vec4(0.f, 0.f, 0.f, 0.f));
				composite.setUniform("hazeLow", sf::Glsl::Vec3(0.f, 0.f, 0.f));
				composite.setUniform("rain", sf::Glsl::Vec3(0.f, 0.f, 1.f));
			}
			scene.draw(sf::Sprite(colours.getTexture()), sf::RenderStates(sf::BlendNone, sf::Transform::Identity, nullptr, &composite));
		}

		frameTiming::mark("lit together, and haze");
		//---- particles: steam and smoke from what gives them off, sparks ----
		std::set<const isometricLevel*> drawnLevels;
		for (const deck& d : _decks)
			drawnLevels.insert(d.level);
		if (options.particles)
		{
			for (size_t k = 0; k < _decks.size(); k++)
				for (ventThing& v : deckScans[k]->vents)
				{
					const emitProperties& e = v.object->type->emits;
					float rate = float(e.rate);
					const tileObject* machine = &v.object->machine();
					if (e.follows == lightDriver::working)
					{
						const auto speed = speedsOf[k].find(machine);
						rate *= speed != speedsOf[k].end() ? speed->second : 0.f;
					}
					else if (e.follows == lightDriver::power || e.follows == lightDriver::running)
					{
						const auto device = devicesOf[k].find(machine);
						rate *= device == devicesOf[k].end() ? 0.f : e.follows == lightDriver::power ? device->second.share : (device->second.running ? 1.f : 0.f);
					}
					if (rate <= 0.01f)
						continue;
					const bool smoke = e.kind == "smoke";
					v.due -= dt * rate;
					while (v.due <= 0.f)
					{
						v.due += smoke ? 1.f / 7.f : 1.f / 12.f;
						particle p;
						p.position = swung.place(_decks[k].moved.transformPoint(v.at), _decks[k].lift) + sf::Vector2f(uniform(-3.f, 3.f), 0.f);
						p.level = _decks[k].level;
						if (smoke)
						{
							p.velocity = sf::Vector2f(uniform(2.f, 10.f), uniform(-18.f, -12.f));
							p.life = uniform(3.5f, 5.f);
							p.size0 = 10.f;
							p.size1 = 50.f;
							p.drag = 0.25f;
							p.from = sf::Color(92, 86, 80, 170);
							p.to = sf::Color(140, 134, 128, 0);
						}
						else
						{
							p.velocity = sf::Vector2f(uniform(-8.f, 8.f), uniform(-30.f, -22.f));
							p.life = uniform(2.4f, 3.4f);
							p.size0 = 8.f;
							p.size1 = 34.f;
							p.drag = 0.5f;
							p.from = sf::Color(225, 230, 238, 110);
							p.to = sf::Color(205, 210, 220, 0);
						}
						particles.push_back(p);
					}
				}
		}
		for (particle& p : particles)
		{
			p.age += dt;
			p.velocity.y += p.gravity * dt;
			p.velocity *= std::exp(-p.drag * dt);
			p.position += p.velocity * dt;
			if (p.position.y > p.floor && p.velocity.y > 0.f)
			{
				p.position.y = p.floor;
				p.velocity.y = -p.velocity.y * 0.35f;
				p.velocity.x *= 0.6f;
			}
		}
		particles.erase(std::remove_if(particles.begin(), particles.end(), [&](const particle& _p) {
			return _p.age >= _p.life || !drawnLevels.count(_p.level) || !options.particles; }), particles.end());
		//soft dots (and sparks' streaks): the glowing ones, or steam and smoke
		sf::VertexArray smokeDots(sf::Triangles), sparkDots(sf::Triangles), sparkStreaks(sf::Lines);
		for (const particle& p : particles)
		{
			const float t = p.age / p.life;
			const sf::Color c = mixColour(p.from, p.to, t);
			const float s = (p.size0 + (p.size1 - p.size0) * t) * 0.5f;
			const sf::Vector2f corners[4] = { { -s, -s }, { s, -s }, { s, s }, { -s, s } };
			const sf::Vector2f uv[4] = { { 0.f, 0.f }, { 64.f, 0.f }, { 64.f, 64.f }, { 0.f, 64.f } };
			sf::VertexArray& dots = p.additive ? sparkDots : smokeDots;
			for (int k : { 0, 1, 2, 0, 2, 3 })
				dots.append(sf::Vertex(p.position + corners[k], c, uv[k]));
			if (p.streak)
			{
				sparkStreaks.append(sf::Vertex(p.position, c));
				sparkStreaks.append(sf::Vertex(p.position - p.velocity * 0.035f, sf::Color(c.r, c.g, c.b, 0)));
			}
		}
		scene.setView(view);
		{
			sf::RenderStates soft;
			soft.texture = &dot;
			scene.draw(smokeDots, soft);
			soft.blendMode = sf::BlendAdd;
			scene.draw(sparkDots, soft);
			scene.draw(sparkStreaks, sf::RenderStates(sf::BlendAdd));
		}
		scene.display();

		//---- the glow: what glows at its levels and the sparks, blurred ----
		if (options.glow)
		{
			glowA.setView(glowA.getDefaultView());
			glowA.clear(sf::Color::Black);
			glowSource.setUniform("texture", sf::Shader::CurrentTexture);
			glowSource.setUniform("levels", levels);
			sf::Sprite source(glows.getTexture());
			source.setScale(0.5f, 0.5f);
			glowA.draw(source, sf::RenderStates(&glowSource));
			glowA.setView(view);
			sf::RenderStates add;
			add.texture = &dot;
			add.blendMode = sf::BlendAdd;
			glowA.draw(sparkDots, add);
			glowA.draw(sparkStreaks, sf::RenderStates(sf::BlendAdd));
			glowA.display();
			const sf::Vector2f texel(1.f / float(glowA.getSize().x), 1.f / float(glowA.getSize().y));
			auto blurInto = [&](sf::RenderTexture& _from, sf::RenderTexture& _to, sf::Vector2f _way) {
				_to.setView(_to.getDefaultView());
				blur.setUniform("texture", sf::Shader::CurrentTexture);
				blur.setUniform("way", sf::Glsl::Vec2(_way));
				_to.draw(sf::Sprite(_from.getTexture()), sf::RenderStates(sf::BlendNone, sf::Transform::Identity, nullptr, &blur));
				_to.display();
			};
			blurInto(glowA, glowB, { texel.x * 1.5f, 0.f });
			blurInto(glowB, glowA, { 0.f, texel.y * 1.5f });
			blurInto(glowA, glowB, { texel.x * 4.f, 0.f });
			blurInto(glowB, glowA, { 0.f, texel.y * 4.f });
		}

		frameTiming::mark("glow blurred");
		//---- onto the window: one window pixel per picture pixel. (not the window's default view: SFML keeps that at the
		//size the window was made, so after a resize the lit deck would be stretched away from everything else) ----
		_window->setView(sf::View(sf::FloatRect(0.f, 0.f, float(size.x), float(size.y))));
		_window->draw(sf::Sprite(scene.getTexture()), sf::RenderStates(sf::BlendMode(sf::BlendMode::One, sf::BlendMode::OneMinusSrcAlpha)));
		if (options.glow)
		{
			adder.setUniform("texture", sf::Shader::CurrentTexture);
			adder.setUniform("strength", options.glowStrength);
			sf::Sprite glow(glowA.getTexture());
			glow.setScale(2.f, 2.f);
			_window->draw(glow, sf::RenderStates(sf::BlendAdd, sf::Transform::Identity, nullptr, &adder));
		}
		frameTiming::mark("onto the window");
		_window->setView(view);
		return true;
	}

	void renderer::drawPanel(bool& _open, float _scale, ImFont* _font)
	{
		if (!_open)
			return;
		if (_font)
			ImGui::PushFont(_font);
		ImGui::SetNextWindowPos(ImVec2(240.f * _scale, 90.f * _scale), ImGuiCond_FirstUseEver);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.f * _scale, 8.f * _scale));
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.f * _scale, 5.f * _scale));
		if (ImGui::Begin("Lighting", &_open, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse))
		{
			const float wide = 220.f * _scale;
			ImGui::Checkbox("Lighting", &options.enabled);
			if (!available())
				ImGui::TextColored(uiTheme::warning, "shaders don't work here: the decks are drawn unlit");
			ImGui::SetNextItemWidth(wide);
			ImGui::SliderFloat("ambient", &options.ambient, 0.f, 1.f, "%.2f");
			ImGui::SetNextItemWidth(wide);
			ImGui::SliderFloat("ambient in the views", &options.viewAmbient, 0.f, 1.f, "%.2f");
			ImGui::SliderFloat("ambient outside", &options.outsideAmbient, 0.f, 1.f, "%.2f");
			ImGui::Checkbox("normal maps", &options.normalMaps);
			ImGui::Checkbox("walls keep light in its room", &options.rooms);
			ImGui::Checkbox("glow", &options.glow);
			ImGui::SameLine();
			ImGui::SetNextItemWidth(150.f * _scale);
			ImGui::SliderFloat("##glowStrength", &options.glowStrength, 0.f, 2.f, "strength %.2f");
			ImGui::Checkbox("steam, smoke and sparks", &options.particles);
			ImGui::Checkbox("emergency lights", &options.emergency);
			if (sun)
			{
				ImGui::Separator();
				ImGui::TextColored(uiTheme::bright(), "Sun (this region)");
				ImGui::SliderFloat("strength", &sun->strength, 0.f, 2.f, "%.2f");
				ImGui::SliderFloat("way to it", &sun->azimuth, 0.f, 360.f, "%.0f deg clockwise from up");
				ImGui::SliderFloat("height", &sun->elevation, 5.f, 85.f, "%.0f deg at noon");
				ImGui::SliderFloat("day", &sun->dayMinutes, 0.f, 120.f, sun->moves() ? "%.0f game minutes" : "none: it stays put");
				if (sun->moves())
				{
					float t = float(sun->timeOfDay(gameSeconds));
					if (ImGui::SliderFloat("time of day", &t, 0.f, 1.f, sun->clockText(gameSeconds).c_str()))
						sun->setTimeOfDay(t, gameSeconds);
				}
				ImGui::ColorEdit3("colour", &sun->colour.x, ImGuiColorEditFlags_NoInputs);
			}
			if (ImGui::Button("Sparks (a test)"))
				sparksSomewhere();
			ImGui::SameLine();
			if (ImGui::Button("Read the maps again"))
				forgetMaps();
			ImGui::TextDisabled("%d lights, %d particles", lightCount, particleCount());
		}
		ImGui::End();
		ImGui::PopStyleVar(2);
		if (_font)
			ImGui::PopFont();
	}
}
