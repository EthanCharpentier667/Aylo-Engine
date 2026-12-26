// The label round a pot of paint: cream paper, a band of the paint's colour round it, its edges worn,
// all painted by hand. Uses the pot's own axes (the pot stands on Y, the label goes round it).
#pragma mesh
#pragma lit
#include "lib/paint.glsl"

uniform vec3 paperColor = vec3(0.93, 0.87, 0.74);  // sRGB
uniform vec3 paintColor = vec3(0.81, 0.23, 0.17);  // sRGB, the band
uniform float labelBottom = 0.04;                  // metres up the pot, as modelled
uniform float labelTop = 0.115;

void fragment() {
	vec3 local = LOCAL_POSITION;
	float angle = atan(local.z, local.x);              // -pi to pi round the pot
	float v = clamp((local.y - labelBottom) / (labelTop - labelBottom), 0.0, 1.0);
	float u = angle / 6.2831853 + 0.5;                 // 0 to 1 round the pot

	float strokes = brushStrokes(vec3(cos(angle) * 1.4, sin(angle) * 1.4, local.y * 60.0)) - 0.5;
	vec3 paper = srgbToLinear(paperColor);
	vec3 colour = paintTone(paper, clamp((v - 0.5) * 0.6 + strokes * 0.5, -1.0, 1.0));

	// A band of the paint's colour round the middle, its edges brushed unevenly.
	float edge = (valueNoise(vec3(u * 40.0, 0.0, 2.0)) - 0.5) * 0.12;
	float band = smoothstep(0.30, 0.34, v + edge) * (1.0 - smoothstep(0.66, 0.70, v - edge));
	colour = mix(colour, paintTone(srgbToLinear(paintColor), strokes * 0.8), band);

	// Worn at the top and bottom edges: the tin shows through.
	float worn = smoothstep(0.08, 0.0, min(v, 1.0 - v) + strokes * 0.08);
	colour = mix(colour, paintTone(vec3(0.3, 0.32, 0.38), 0.0), worn);

	ALBEDO = colour;
	NORMAL = paintedNormal(NORMAL, LOCAL_POSITION, 5.0, 0.73, 5.0, 0.3);
	ROUGHNESS = 1.0;
}

void light() {
	paintLight(ALBEDO, NORMAL, LIGHT_DIR, LIGHT_COLOR, ATTENUATION, SHADOW, DIFFUSE_LIGHT, SPECULAR_LIGHT);
}
