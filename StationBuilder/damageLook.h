#pragma once
#include <SFML/Graphics.hpp>

class tileObject;

//the look of damage, drawn over a damaged object's own sprite, so no item needs damage art (damageLook.cpp):
//  - grime, and rust in patches that keep the art's light and shade
//  - scratches: short strokes of bare metal along the iso lines
//  - cracks, and dents (in the lighting's normals, so they catch the light)
//  - scraps of metal lying on it
//  - from half damaged, holes punched through, with scorched rims (see through, except a floor's: dark pits, space under them)
//it works on the art's own pixels, so it stays pixel art, and grows with the damage. each object's pattern is its own,
//from where it is. drawn by tile.cpp (the deck as it is) and by the lighting (lighting.cpp), which uses the same holes
//and dents in its passes
namespace damageLook
{
	//GLSL (as SFML's shaders take it) for shaders that draw sprites with the look:
	//  vertexShader: passes the art's pixel on (varying artPixel) as well as what SFML's own does
	//  fragmentFunctions: uniform vec4 wear (its damage, its pattern's seed, 1 for a floor); bool damageHole() (a pixel punched
	//  through: discard it); vec3 wornColour(vec3) (the art's colour, worn); vec3 dentNormal(vec3) (a normal, dented)
	extern const char* const vertexShader;
	extern const char* const fragmentFunctions;
	//the wear uniform for an object: its damage, its pattern's seed, and 1 for a floor (whose holes are dark pits, not see
	//through: what is under a floor is space)
	sf::Glsl::Vec4 wearOf(const tileObject& _object);
	//the states to draw an object with: _states with the damage shader (its wear set) when it is damaged, else as they are
	sf::RenderStates statesFor(const tileObject& _object, sf::RenderStates _states);
	//shaders work here
	bool available();
}
