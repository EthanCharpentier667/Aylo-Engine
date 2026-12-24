// Wood painted by hand, in the style of the mannequin's and the brushes' textures: long streaks along the grain, a
// light stripe down the middle of each face, darker toward its edges, short dark strokes across. A coat of paint can
// cover it (the window frame), worn off on the edges where the wood shows.
// The model's UVs carry the grain: u in metres along the piece, v from 0 to 1 across each face (0.5 its middle).
#pragma mesh
#pragma lit
#include "lib/paint.glsl"

uniform vec3 darkColor = vec3(0.45, 0.18, 0.09);   // sRGB: the deep streaks and the edges
uniform vec3 woodColor = vec3(0.82, 0.50, 0.22);   // the wood's middle tone
uniform vec3 lightColor = vec3(1.0, 0.84, 0.52);   // the light stripe and streaks
uniform vec3 coatColor = vec3(0.55, 0.68, 0.56);   // a coat of paint over the wood
uniform float coat = 0.0;                          // 0 bare wood, 1 painted all over
uniform float wear = 0.5;                          // how much of the coat the edges lose
uniform float grainScale = 1.0;                    // streaks closer together (more) or apart (less)
uniform float strokes = 0.5;                       // the short dark strokes across the grain
uniform float groundShade = 0.3;                   // darker toward the floor
uniform float groundHeight = 0.35;

// Three painted tones from a light value -1 (dark) to 1 (light), in flat bands.
vec3 woodTone(float light) {
	float v = paintBands(clamp(light * 0.5 + 0.5, 0.0, 1.0), 4.0, 0.18);
	vec3 dark = srgbToLinear(darkColor);
	vec3 mid = srgbToLinear(woodColor);
	vec3 bright = srgbToLinear(lightColor);
	return v < 0.5 ? mix(dark, mid, v * 2.0) : mix(mid, bright, v * 2.0 - 1.0);
}

void fragment() {
	float along = UV.x * grainScale;
	float across = UV.y * 2.0 - 1.0;                  // -1 to 1 across the face, 0 its middle

	// The streaks: long and thin along the grain, wavering a little.
	float waver = valueNoise(vec2(along * 1.3, 4.0)) * 0.35;
	float grain = fbm(vec2(along * 1.6, (across + waver) * 5.0), 3, 0.5, 2.1);
	float fine = valueNoise(vec2(along * 7.0, (across + waver) * 22.0));

	// The painted light: the middle of the face lit, its edges in shade, broken by the streaks.
	float middle = 1.0 - abs(across);
	float light = mix(-0.75, 0.55, smoothstep(0.0, 0.85, middle)) + (grain - 0.5) * 1.1 + (fine - 0.5) * 0.45;
	light += dot(NORMAL, vec3(0.0, 1.0, 0.0)) * 0.15;
	vec3 colour = woodTone(light);

	// A thin light stripe down the middle, broken along its length.
	float stripe = 1.0 - smoothstep(0.08, 0.2, abs(across + (fine - 0.5) * 0.25 - 0.05));
	stripe *= smoothstep(0.35, 0.6, valueNoise(vec2(along * 2.5, 9.0)));
	colour = mix(colour, srgbToLinear(lightColor) * 1.05, stripe * 0.8);

	// Short dark strokes across the grain, here and there.
	vec2 cell = vec2(along * 9.0, across * 2.0);
	float hatch = abs(fract(cell.x + cell.y * 0.35) - 0.5);
	float hatchOn = step(0.72, whiteNoise(floor(vec2(cell.x, cell.y + 3.0))));
	colour = mix(colour, srgbToLinear(darkColor), (1.0 - smoothstep(0.04, 0.09, hatch)) * hatchOn * strokes * 0.7);

	// The coat of paint: its own light and shade, worn off on the edges and in patches.
	if (coat > 0.0) {
		float coatLight = mix(-0.85, 0.6, smoothstep(0.0, 0.85, middle)) + (grain - 0.5) * 0.6 + (fine - 0.5) * 0.35;
		coatLight = paintBands(clamp(coatLight * 0.5 + 0.5, 0.0, 1.0), 4.0, 0.18) * 2.0 - 1.0;
		vec3 paint = paintTone(srgbToLinear(coatColor), coatLight);
		paint = mix(paint, paintTone(srgbToLinear(coatColor), 1.0) * 1.1, stripe * 0.6);
		float edge = smoothstep(0.55, 0.95, abs(across));
		float patches = valueNoise(vec2(along * 4.0, across * 3.0 + 7.0));
		float bare = smoothstep(0.55, 0.62, edge * 0.7 + patches * 0.6) * wear;
		colour = mix(colour, paint, coat * (1.0 - bare));
	}

	ALBEDO = colour * mix(1.0 - groundShade, 1.0, smoothstep(0.0, groundHeight, WORLD_POSITION.y));
	NORMAL = paintedNormal(NORMAL, LOCAL_POSITION, 5.0, 0.73, 5.0, 0.25);
	ROUGHNESS = 1.0;
}

void light() {
	paintLight(ALBEDO, NORMAL, LIGHT_DIR, LIGHT_COLOR, ATTENUATION, SHADOW, DIFFUSE_LIGHT, SPECULAR_LIGHT);
}
