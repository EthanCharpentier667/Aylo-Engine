// A length of a stroke of paint: a strip bent along a curve, that a loaded brush leaves as it goes (client/strokes.luau).
// The model lies in its XY plane, x along the stroke (0 to 1) and y across it; the curve goes from the model's origin
// to `shape.zw`, pulled toward `shape.xy` (a quadratic Bezier), in metres. Each length starts where the one before it
// ended, turned the same way, so that a stroke of many shows no seam: `run` goes on along it.
// The bristles leave streaks along the stroke; as the brush runs out of paint, gaps open between them.
#pragma mesh
#pragma lit
#pragma cull none
#include "lib/paint.glsl"

uniform vec3 baseColor = vec3(0.12, 0.52, 0.78);  // sRGB
uniform float gloss = 0.12;                       // wet paint shines
uniform float bristles = 15.0;                    // streaks across the stroke

// All zero until the script gives a length its values: it draws nothing.
instance uniform vec4 shape = vec4(0.0);  // the curve's middle point, and its end
instance uniform vec4 run = vec4(0.0);    // metres along the stroke at each end; its width at each
instance uniform vec4 paint = vec4(1.0, 1.0, 0.0, 0.0);  // how much paint at each end; a random number per stroke; -
instance uniform vec4 life = vec4(0.0);   // how much of the curve is painted; 0 to 1 as it falls; -

varying vec3 place;   // metres along the stroke, -1 to 1 across it, how much paint
varying vec3 across;  // across the stroke, in the world

void vertex() {
	float t = VERTEX.x * life.x;
	vec2 middle = shape.xy;
	vec2 end = shape.zw;
	vec2 at = 2.0 * (1.0 - t) * t * middle + t * t * end;
	vec2 along = 2.0 * (1.0 - t) * middle + 2.0 * t * (end - middle);
	// The first length of a stroke is pulled to where it starts: there, it goes straight to its end.
	along = normalize(length(along) > 0.0001 ? along : end + vec2(0.00001, 0.0));
	vec2 side = vec2(-along.y, along.x);
	float metres = mix(run.x, run.y, t);
	float width = mix(run.z, run.w, t);
	float edge = VERTEX.y * 2.0;
	at += side * VERTEX.y * width;

	// Falling: it runs down in strings, some faster than the others.
	float fall = life.y;
	float strings = valueNoise(vec3(at.x * 9.0 + MODEL_MATRIX[3].x * 9.0, paint.z * 7.0, 0.0));
	at.y -= fall * fall * (0.5 + 2.0 * strings);

	VERTEX = vec3(at, VERTEX.z);
	NORMAL = vec3(0.0, 0.0, 1.0);
	place = vec3(metres, edge, mix(paint.x, paint.y, t));
	across = mat3(MODEL_MATRIX) * vec3(side, 0.0);
}

// How thick the paint is at a place: ridges the bristles left, long along the stroke, fine across it.
float ridges(vec2 at) {
	return valueNoise(vec3(at.y * bristles, at.x * 1.3, paint.z * 31.0)) * 0.6
		+ valueNoise(vec3(at.y * bristles * 2.3, at.x * 3.1, paint.z * 31.0 + 9.0)) * 0.4;
}

void fragment() {
	float thick = ridges(place.xy);
	// Its edges wander, more where the brush is dry.
	float wander = valueNoise(vec3(place.x * 7.0, sign(place.y) * 5.0, paint.z * 17.0)) - 0.5;
	float inside = 1.0 - abs(place.y) - 0.06 - max(wander, 0.0) * 0.28;
	if (inside < 0.0) { discard; }
	// Gaps between the streaks as the paint runs out, first toward the edges; and as it falls apart.
	float left = place.z * 1.25 - life.y * 1.3 + smoothstep(0.0, 0.5, inside) * 0.12;
	if (thick < 0.85 - left) { discard; }

	vec3 base = srgbToLinear(baseColor);
	float tone = paintBands(clamp(thick, 0.0, 1.0), 5.0, 0.2) * 2.0 - 1.0;
	vec3 colour = paintTone(base, tone * 0.75);
	// The paint gathers on the edges of the stroke, a little darker.
	colour = mix(paintTone(base, -0.55), colour, smoothstep(0.0, 0.12, inside));
	ALBEDO = colour;

	float slope = ridges(place.xy + vec2(0.0, 0.03)) - thick;
	NORMAL = normalize(NORMAL - normalize(across) * slope * 1.3);
	ROUGHNESS = 0.4;
}

void light() {
	paintLight(ALBEDO, NORMAL, LIGHT_DIR, LIGHT_COLOR, ATTENUATION, SHADOW, DIFFUSE_LIGHT, SPECULAR_LIGHT);
	vec3 halfway = normalize(LIGHT_DIR + VIEW_DIR);
	SPECULAR_LIGHT += LIGHT_COLOR * ATTENUATION * SHADOW * smoothstep(0.94, 0.985, dot(NORMAL, halfway)) * gloss;
}
