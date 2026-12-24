// The atelier's floor: wide planks of painted wood, laid along X, in world space. The planks and their joints are worked
// out here; their noise (the grain, the joints' wobble, the brush strokes) is baked in textures/floor.png (made by the
// generator floor_tex.py): one texture read for each pixel, where computing it cost a good part of the frame.
#pragma mesh
#pragma lit
#include "lib/paint.glsl"

uniform vec3 woodColor = vec3(0.55, 0.36, 0.22);     // sRGB
uniform vec3 woodDark = vec3(0.33, 0.19, 0.11);      // sRGB: the grain and the darker planks
uniform vec3 gapColor = vec3(0.24, 0.13, 0.08);      // sRGB: between the planks
uniform float plankWidth = 0.24;                     // metres, across
uniform float plankLength = 2.4;                     // metres, along X
uniform float noisePeriod = 8.0;                     // noise units across the texture, as it was baked
uniform float strokeTile = 8.0;                      // metres of brush strokes across the texture, as it was baked
uniform float strokeStrength = 0.6;
// R: the grain's fBm, G: the wobble's fBm (both 0.5 + 0.5 * value), B: one random value per brush stroke.
uniform sampler2D grainNoise;

// The texture at `q`, over `units` across it, repeating, with the mip level of the unrepeated coordinate. A macro, not a
// function: the derivatives exist only in fragment(), and a function would be compiled for the vertex stage too.
#define BAKED(q, units) textureGrad(grainNoise, fract((q) / (units)), dFdx((q) / (units)), dFdy((q) / (units))).rgb

void fragment() {
	vec2 p = WORLD_POSITION.xz;
	float row = floor(p.y / plankWidth);
	// Each row starts its planks somewhere else, so the joints do not line up.
	float shift = fract(sin(row * 12.9898) * 43758.5453) * plankLength;
	float along = (p.x + shift) / plankLength;
	float plank = floor(along);
	float seed = fract(sin(dot(vec2(row, plank), vec2(27.17, 91.31))) * 43758.5453);

	// The grain: noise stretched along the plank, then cut into a few painted tones.
	float grain = BAKED(vec2(p.x * 0.8 + seed * 13.0, p.y * 9.0), noisePeriod).r;
	grain = floor(grain * 4.0) / 4.0;
	vec3 wood = mix(srgbToLinear(woodColor), srgbToLinear(woodDark), grain * 0.55 + seed * 0.35);

	// The gaps: a thin dark line on each side of a plank, wobbling a little as a brush would.
	float wobble = (BAKED(vec2(p.x * 3.0, row), noisePeriod).g * 2.0 - 1.0) * 0.006;
	float across = fract(p.y / plankWidth) * plankWidth + wobble;
	float edge = min(across, plankWidth - across);
	float joint = min(fract(along), 1.0 - fract(along)) * plankLength;
	float gap = 1.0 - smoothstep(0.002, 0.008, min(edge, joint));
	ALBEDO = mix(wood, srgbToLinear(gapColor), gap);

	// Each stroke tilts the light its own way, so it changes in flat patches as strokes of paint do.
	float stroke = BAKED(p, strokeTile).b;
	float angle = stroke * 6.2831853;
	float amount = (0.05 + 0.15 * fract(stroke * 7.31)) * strokeStrength;
	NORMAL = normalize(NORMAL + vec3(cos(angle), 0.0, sin(angle)) * amount);
	ROUGHNESS = 1.0;
}

void light() {
	paintLight(ALBEDO, NORMAL, LIGHT_DIR, LIGHT_COLOR, ATTENUATION, SHADOW, DIFFUSE_LIGHT, SPECULAR_LIGHT);
}
