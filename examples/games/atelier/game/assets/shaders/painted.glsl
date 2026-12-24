// A model painted by hand: its own colours and texture (from the file), brush-stroke normals and the painted light.
// The mannequin, the props and the wooden trims of the room use it.
#pragma mesh
#pragma lit
#include "lib/paint.glsl"

// Multiplies the model's colours (sRGB, as a colour picker gives it).
uniform vec3 tint = vec3(1.0);
// The strokes, anchored to the model so they stay put when it moves: see paintedNormal() in lib/paint.glsl.
uniform float strokeScale = 3.0;
uniform float strokePush = 0.73;
uniform float strokeCells = 6.0;
uniform float strokeStrength = 0.85;
// A crisp painted highlight, for what is wet or glossy (fresh paint): 0 for none.
uniform float gloss = 0.0;
// Darker toward the floor, as a painter grounds an object: how much, and over how many metres.
uniform float groundShade = 0.3;
uniform float groundHeight = 0.35;

void fragment() {
	ALBEDO *= srgbToLinear(tint);
	ALBEDO *= mix(1.0 - groundShade, 1.0, smoothstep(0.0, groundHeight, WORLD_POSITION.y));
	NORMAL = paintedNormal(NORMAL, LOCAL_POSITION, strokeScale, strokePush, strokeCells, strokeStrength);
	ROUGHNESS = 1.0;
	METALLIC = 0.0;
}

void light() {
	paintLight(ALBEDO, NORMAL, LIGHT_DIR, LIGHT_COLOR, ATTENUATION, SHADOW, DIFFUSE_LIGHT, SPECULAR_LIGHT);
	if (gloss > 0.0) {
		vec3 halfway = normalize(LIGHT_DIR + VIEW_DIR);
		float spot = smoothstep(0.95, 0.975, dot(NORMAL, halfway));
		SPECULAR_LIGHT += LIGHT_COLOR * ATTENUATION * SHADOW * spot * gloss;
	}
}
