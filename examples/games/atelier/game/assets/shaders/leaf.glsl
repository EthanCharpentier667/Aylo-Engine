// The atelier's leaves, painted as a texture artist would: a gradient from a deep teal-green at the stem to a sunny
// yellow-green at the tip, each leaf a little different, a light midrib and side veins, a light edge and a thin dark
// outline, and its underside yellower. The sun shining through a leaf lights it warm.
// The models' leaves are laid out with UV.x along the leaf (0 at the stem, 1 at the tip) and UV.y across (0.5 the rib).
#pragma mesh
#pragma lit
#pragma cull none
#include "lib/paint.glsl"

uniform vec3 deepColor = vec3(0.07, 0.27, 0.22);      // sRGB, at the stem, in the shade
uniform vec3 midColor = vec3(0.22, 0.52, 0.2);        // sRGB, the body of the leaf
uniform vec3 tipColor = vec3(0.7, 0.8, 0.3);          // sRGB, the tip and the lit edge
uniform vec3 veinColor = vec3(0.74, 0.84, 0.46);      // sRGB
uniform vec3 outlineColor = vec3(0.05, 0.16, 0.1);    // sRGB
uniform float variation = 0.6;                        // how much the leaves differ
uniform float veins = 7.0;                            // side veins along a leaf
uniform float translucency = 0.9;                     // the sun through the leaf
uniform float sheen = 0.55;                           // the waxy glint painted along the rib

void fragment() {
	float along = UV.x;
	float across = abs(UV.y * 2.0 - 1.0);
	float side = sign(UV.y - 0.5);

	// One tone per leaf, from where the leaf is: some bluer, some yellower.
	float leafTone = valueNoise(WORLD_POSITION * 4.0) - 0.5;
	float strokes = brushStrokes(vec3(along * 3.0, across * 14.0, leafTone * 9.0)) - 0.5;

	// The painted gradient: deep at the stem and along the rib's shade, light at the tip and the outer edge.
	float t = along * 0.8 + across * 0.25 + leafTone * variation * 0.4 + strokes * 0.3;
	t = paintBands(clamp(t, 0.0, 1.0), 3.0, 0.2);
	vec3 colour = t < 0.5 ? mix(srgbToLinear(deepColor), srgbToLinear(midColor), t * 2.0)
						  : mix(srgbToLinear(midColor), srgbToLinear(tipColor), (t - 0.5) * 2.0);

	// The midrib and the side veins, running out and toward the tip.
	float rib = 1.0 - smoothstep(0.035, 0.08, across);
	float veinLine = abs(fract(along * veins - across * 1.1) - 0.5);
	float vein = (1.0 - smoothstep(0.03, 0.08, veinLine)) * smoothstep(0.08, 0.2, across) * (1.0 - smoothstep(0.75, 0.95, across));
	colour = mix(colour, srgbToLinear(veinColor), max(rib * (1.0 - along * 0.5), vein * 0.6) * 0.85);
	// Between the veins, the leaf bulges a little: darker by each vein, as painted.
	colour *= 1.0 - (1.0 - smoothstep(0.0, 0.18, veinLine)) * 0.18 * smoothstep(0.1, 0.25, across);

	// Strokes along the leaf, following the veins.
	float streak = brushStrokes(vec3((along * veins - across * 1.1) * 1.5, across * 3.0, leafTone * 7.0)) - 0.5;
	colour *= 1.0 + streak * 0.35;

	// The waxy glint: a pale stroke on one side of the rib, from the base to past the middle.
	float glint = smoothstep(0.1, 0.18, across) * (1.0 - smoothstep(0.3, 0.45, across)) * step(0.0, side)
		* smoothstep(0.1, 0.25, along) * (1.0 - smoothstep(0.55, 0.8, along));
	colour = mix(colour, vec3(0.9, 0.95, 0.75), glint * sheen * smoothstep(-0.1, 0.2, streak + 0.15));

	// A light edge, then a thin dark outline right at the border.
	colour = mix(colour, srgbToLinear(tipColor), smoothstep(0.72, 0.9, across) * 0.35);
	colour = mix(colour, srgbToLinear(outlineColor), smoothstep(0.93, 0.99, across));

	// The underside: paler and yellower.
	if (!FRONT_FACING) {
		colour = mix(colour, srgbToLinear(tipColor), 0.3);
	}
	ALBEDO = colour;
	NORMAL = paintedNormal(NORMAL, WORLD_POSITION, 4.0, 0.73, 4.0, 0.35);
	ROUGHNESS = 0.8;
}

void light() {
	paintLight(ALBEDO, NORMAL, LIGHT_DIR, LIGHT_COLOR, ATTENUATION, SHADOW, DIFFUSE_LIGHT, SPECULAR_LIGHT);
	float behind = max(dot(-NORMAL, LIGHT_DIR), 0.0);
	vec3 through = ALBEDO * vec3(1.5, 1.3, 0.4);
	DIFFUSE_LIGHT += through * LIGHT_COLOR * ATTENUATION * SHADOW * behind * translucency / 3.14159265;
}
