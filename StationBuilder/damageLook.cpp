#include "damageLook.h"
#include "tileObject.h"
#include <cmath>
#include <iostream>
#include <string>

namespace damageLook
{
	const char* const vertexShader = R"(
varying vec2 artPixel;
void main()
{
    gl_Position = gl_ModelViewProjectionMatrix * gl_Vertex;
    gl_TexCoord[0] = gl_TextureMatrix[0] * gl_MultiTexCoord0;
    gl_FrontColor = gl_Color;
    artPixel = gl_MultiTexCoord0.xy;   // SFML gives texture coordinates in pixels
}
)";

	//everything is worked out on whole pixels of the art (moved by the object's seed), so it stays pixel art
	const char* const fragmentFunctions = R"(
uniform vec4 wear;            // its damage (0..1), its pattern's seed, and 1 for a floor
varying vec2 artPixel;
float dmgHash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float dmgNoise(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(dmgHash(i), dmgHash(i + vec2(1.0, 0.0)), f.x), mix(dmgHash(i + vec2(0.0, 1.0)), dmgHash(i + vec2(1.0, 1.0)), f.x), f.y);
}
float dmgFbm(vec2 p) { return 0.5 * dmgNoise(p) + 0.25 * dmgNoise(p * 2.03) + 0.125 * dmgNoise(p * 4.01) + 0.125 * dmgNoise(p * 8.05); }
vec2 dmgPixel() { return floor(artPixel) + wear.yz; }
// how far into a hole's patch a pixel is: holes where this is above 0
float dmgHoleDepth()
{
    if (wear.x < 0.5) return -1.0;
    return dmgFbm(dmgPixel() / 7.0 + 31.0) - (1.0 - (wear.x - 0.5) * 0.9);
}
bool damageHole() { return dmgHoleDepth() > 0.0; }
// cracks: the edges between cells, thin
float dmgCrack(vec2 p)
{
    vec2 g = p / 9.0;
    vec2 i = floor(g);
    vec2 f = fract(g);
    float f1 = 8.0;
    float f2 = 8.0;
    for (int y = -1; y <= 1; y++)
        for (int x = -1; x <= 1; x++)
        {
            vec2 o = vec2(float(x), float(y));
            vec2 r = o + vec2(dmgHash(i + o), dmgHash(i + o + 17.0)) - f;
            float dd = dot(r, r);
            if (dd < f1) { f2 = f1; f1 = dd; }
            else if (dd < f2) f2 = dd;
        }
    return sqrt(f2) - sqrt(f1);
}
// a scratch: a short stroke along an iso line (two pixels across for one down), one to a cell at most
bool dmgScratch(vec2 p)
{
    vec2 cell = floor(p / 12.0);
    if (dmgHash(cell + 3.1) > wear.x * 0.8) return false;
    vec2 q = p - cell * 12.0 - floor(vec2(1.0 + 5.0 * dmgHash(cell + 7.0), 2.0 + 8.0 * dmgHash(cell + 9.0)));
    float len = floor(3.0 + 5.0 * dmgHash(cell + 13.0));
    if (q.x < 0.0 || q.x >= 2.0 * len) return false;
    float way = dmgHash(cell + 11.0) > 0.5 ? 1.0 : -1.0;
    return abs(q.y - way * floor(q.x / 2.0)) < 0.5;
}
vec3 wornColour(vec3 c)
{
    float d = wear.x;
    if (d <= 0.0) return c;
    vec2 p = dmgPixel();
    float luma = dot(c, vec3(0.299, 0.587, 0.114));
    // grime, darker in broad patches
    c *= 1.0 - d * 0.45 * dmgFbm(p / 11.0 + 13.0);
    // rust: brown patches with ragged edges, keeping the art's light and shade, pitted inside
    float rust = dmgFbm(p / 14.0) * 0.75 + dmgFbm(p / 4.0 + 7.0) * 0.25;
    float rustFrom = 1.0 - d * 0.7;
    if (rust > rustFrom)
    {
        vec3 tone = mix(vec3(0.30, 0.15, 0.08), vec3(0.52, 0.27, 0.12), dmgHash(floor(p / 2.0) * 1.7));
        float amount = clamp((rust - rustFrom) * 5.0, 0.0, 0.8);
        c = mix(c, tone * (0.45 + 0.75 * luma), amount);
        if (dmgHash(p * 3.1) < amount * 0.15) c *= 0.55;
    }
    // cracks, where the damage is worst
    if (dmgFbm(p / 14.0 + 5.0) > 1.1 - d * 0.7 && dmgCrack(p) < 0.1) c *= 0.35;
    // scratches: bare metal
    if (dmgScratch(p)) c = mix(c, vec3(0.80, 0.80, 0.76) * (0.65 + 0.5 * luma), 0.6);
    // scraps of metal lying on it: a two-pixel shard with a shadow under it
    vec2 cell = floor(p / 7.0);
    if (dmgHash(cell + 23.0) < d * 0.22)
    {
        vec2 q = p - cell * 7.0 - floor(vec2(1.0 + 4.0 * dmgHash(cell + 29.0), 1.0 + 4.0 * dmgHash(cell + 37.0)));
        if (q.x >= 0.0 && q.x <= 1.0 && q.y == 0.0) c = vec3(0.58 + 0.25 * dmgHash(cell + 41.0)) * vec3(1.0, 0.97, 0.92);
        else if (q.x >= 0.0 && q.x <= 1.0 && q.y == 1.0) c *= 0.4;
    }
    // the scorched rim of a hole
    float hole = dmgHoleDepth();
    if (hole > -0.07) c *= 0.3;
    return c;
}
// a normal dented by the damage (in the picture's frame)
vec3 dentNormal(vec3 n)
{
    float d = wear.x;
    if (d <= 0.0) return n;
    vec2 p = dmgPixel();
    float a = dmgFbm(p / 6.0 + 71.0);
    vec2 slope = vec2(dmgFbm((p + vec2(1.0, 0.0)) / 6.0 + 71.0) - a, dmgFbm((p + vec2(0.0, 1.0)) / 6.0 + 71.0) - a) * 6.0 * d;
    return normalize(n + vec3(-slope.x, slope.y, 0.0));
}
)";

	namespace
	{
		//the art as it is, worn
		const char* const drawShader = R"(
uniform sampler2D texture;
void main()
{
    vec4 c = texture2D(texture, gl_TexCoord[0].xy);
    if (damageHole())
    {
        // a floor's hole is a dark pit (space under it); anything else's, see through
        if (wear.w < 0.5) discard;
        gl_FragColor = vec4(0.02, 0.02, 0.03, c.a) * gl_Color;
        return;
    }
    gl_FragColor = vec4(wornColour(c.rgb), c.a) * gl_Color;
}
)";
		sf::Shader shader;
		bool tried = false, loaded = false;
	}

	bool available()
	{
		if (!tried)
		{
			tried = true;
			loaded = sf::Shader::isAvailable() && shader.loadFromMemory(vertexShader, std::string(fragmentFunctions) + drawShader);
			if (!loaded)
				std::cout << "[DAMAGE] the damage look's shader didn't load: damaged things are drawn as they are" << std::endl;
		}
		return loaded;
	}

	sf::Glsl::Vec4 wearOf(const tileObject& _object)
	{
		//its pattern's seed: whole pixels, from where it is drawn
		const sf::Vector2f at = _object.getPosition();
		return sf::Glsl::Vec4(float(_object.damage()), std::floor(std::fmod(std::abs(at.x) * 0.37f, 211.f)), std::floor(std::fmod(std::abs(at.y) * 0.61f, 199.f)),
			_object.layer == tileLayer::floor ? 1.f : 0.f);
	}

	sf::RenderStates statesFor(const tileObject& _object, sf::RenderStates _states)
	{
		if (_object.damage() <= 0.0 || !available())
			return _states;
		shader.setUniform("texture", sf::Shader::CurrentTexture);
		shader.setUniform("wear", wearOf(_object));
		_states.shader = &shader;
		return _states;
	}
}
