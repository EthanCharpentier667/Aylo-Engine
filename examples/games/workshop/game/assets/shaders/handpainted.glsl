// A hand-painted texture, made in the shader from one base colour: what a texture artist paints on a prop.
// - Baked light: lighter on top and toward the upper left, darker underneath, as painted on the texture; the scene's
//   lights still shade it on top of that.
// - Three tones mixed from the base colour (lib/paint.glsl, paintTone): warm lights, cool shades.
// - Brush strokes around the object's vertical axis (the turned props: pots, tins) that break the edges of the tones.
// - A light edge where the top of the object faces up (a rim, a lip).
// - Optional: specks of paint splashed on it, and a crisp gloss for what is wet.
#pragma mesh
#pragma lit
#include "lib/paint.glsl"

uniform vec3 baseColor = vec3(0.6, 0.5, 0.4);    // sRGB
uniform float bake = 0.8;                        // how much light is painted in: 0 none, 1 strong
uniform float strokeScale = 18.0;                // strokes per metre up the object
uniform float strokeAmount = 0.35;               // how much the strokes break the tones
uniform float rim = 0.6;                         // how light the upward edges are
uniform float dabs = 0.22;                       // the small dabs of lighter and darker paint inside each tone
uniform float stains = 0.0;                      // vertical stains and chalky patches (terracotta, old tins)
uniform float splashes = 0.0;                    // how many specks of paint: 0 none, 1 many
uniform float splashScale = 40.0;                // specks per metre
uniform float gloss = 0.0;                       // a crisp highlight, for wet paint
uniform float groundShade = 0.3;                 // darker toward the floor
uniform float groundHeight = 0.35;

void fragment() {
	vec3 base = srgbToLinear(baseColor);
	vec3 local = LOCAL_POSITION;
	vec3 box = (local - AABB_MIN) / max(AABB_MAX - AABB_MIN, vec3(0.0001));

	// Around the vertical axis: the strokes run around the object, fine up it.
	float angle = atan(local.z, local.x);
	vec3 around = vec3(cos(angle) * 1.4, sin(angle) * 1.4, local.y * strokeScale);
	float strokes = brushStrokes(around * vec3(1.0, 1.0, 1.0)) - 0.5;

	// The painted light: from above and from the upper left of the object.
	vec3 n = normalize(NORMAL_MATRIX * vec3(0.0, 1.0, 0.0));
	float facing = dot(NORMAL, normalize(vec3(-0.45, 0.8, 0.4)));
	float painted = mix(-0.8, 0.7, box.y) + facing * 0.25 + strokes * strokeAmount * 2.0;
	painted = paintBands(clamp(painted * 0.5 + 0.5, 0.0, 1.0), 4.0, 0.25) * 2.0 - 1.0;
	vec3 colour = paintTone(base, painted * bake);

	// Dabs: short strokes of a lighter or darker mix inside each tone, the hand's trace.
	float dab = brushStrokes(around * vec3(3.0, 3.0, 2.2) + vec3(11.0)) - 0.5;
	colour = mix(colour, paintTone(base, painted * bake + sign(dab) * 0.6), smoothstep(0.08, 0.2, abs(dab)) * dabs * 2.0);

	// Stains: darker streaks running down, and chalky light patches.
	if (stains > 0.0) {
		float streak = valueNoise(vec3(cos(angle) * 6.0, sin(angle) * 6.0, local.y * 3.0));
		colour = mix(colour, paintTone(base, -0.8), smoothstep(0.62, 0.8, streak) * (1.0 - box.y) * stains);
		float chalk = valueNoise(local * 70.0 + vec3(3.0)) * valueNoise(local * 9.0 + vec3(1.0));
		colour = mix(colour, mix(colour, vec3(0.85, 0.8, 0.72), 0.4), smoothstep(0.45, 0.6, chalk) * stains * 0.6);
	}

	// The light edge of what faces up near the top (a lip, a rim), broken by the strokes.
	float up = smoothstep(0.55, 0.85, dot(NORMAL, n)) * smoothstep(0.6, 0.95, box.y);
	colour = mix(colour, paintTone(base, 1.0) * 1.1, up * rim * smoothstep(-0.2, 0.2, strokes + 0.1));

	// Specks of paint: red, blue and ochre, like the atelier's pots.
	if (splashes > 0.0) {
		vec3 cell = floor(local * splashScale);
		float pick = whiteNoise(cell);
		vec3 offset = fract(local * splashScale) - (0.3 + 0.4 * vec3(whiteNoise(cell + 1.0), whiteNoise(cell + 2.0), whiteNoise(cell + 3.0)));
		float drop = 1.0 - smoothstep(0.12, 0.2, length(offset) * (0.7 + whiteNoise(cell + 4.0)));
		vec3 speck = pick < 0.33 ? vec3(0.81, 0.23, 0.17) : (pick < 0.66 ? vec3(0.12, 0.52, 0.78) : vec3(0.86, 0.62, 0.22));
		colour = mix(colour, srgbToLinear(speck), drop * step(whiteNoise(cell + 7.0), splashes * 0.35));
	}

	ALBEDO = colour * mix(1.0 - groundShade, 1.0, smoothstep(0.0, groundHeight, WORLD_POSITION.y));
	NORMAL = paintedNormal(NORMAL, LOCAL_POSITION, 5.0, 0.73, 5.0, 0.4);
	ROUGHNESS = 1.0;
}

void light() {
	paintLight(ALBEDO, NORMAL, LIGHT_DIR, LIGHT_COLOR, ATTENUATION, SHADOW, DIFFUSE_LIGHT, SPECULAR_LIGHT);
	if (gloss > 0.0) {
		vec3 halfway = normalize(LIGHT_DIR + VIEW_DIR);
		SPECULAR_LIGHT += LIGHT_COLOR * ATTENUATION * SHADOW * smoothstep(0.95, 0.975, dot(NORMAL, halfway)) * gloss;
	}
}
