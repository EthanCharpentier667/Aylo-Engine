// The hand-painted look, shared by every material of the atelier.
//
// Two tricks, both taken from the Blender study the scene started from:
// - brush-stroke normals: the surface's normal, pushed by a noise (Blender's "linear light" mix), is replaced by the
//   centre of the Voronoi cell it falls in. Neighbouring pixels share a cell, so the light changes in flat patches, as
//   strokes of paint do, instead of a smooth gradient;
// - a painted light: a wrapped, softly banded diffuse, so the shadow side keeps colour and the lit side reads as one
//   stroke of light. Shadows are tinted cool by the ambient light of the scene.
//
// A material that includes this file writes `NORMAL = paintedNormal(...)` in its fragment() and calls `paintLight()`
// from its light().

#include "@aylo/noise.glsl"
#include "@aylo/color.glsl"

// How much light wraps past the terminator: 0 is plain Lambert, 1 lights the whole back side a little.
uniform float wrap = 0.35;
// Where the lit band starts (0 to 1 over the wrapped light), and how soft its edge is.
uniform float bandStart = 0.32;
uniform float bandSoftness = 0.22;
// 0: the smooth wrapped light; 1: only the band. In between: a band with some of the gradient left.
uniform float bandMix = 0.6;
// A broad highlight, as a lighter stroke of paint on the lit side.
uniform float highlight = 0.12;

// A random point in each unit cell of space, stable on every GPU.
vec3 paintCellHash(vec3 cell) {
	vec3 p = vec3(dot(cell, vec3(127.1, 311.7, 74.7)), dot(cell, vec3(269.5, 183.3, 246.1)),
		dot(cell, vec3(113.5, 271.9, 124.6)));
	return fract(sin(p) * 43758.5453);
}

// The feature point of the Voronoi cell `p` falls in (Blender's Voronoi "Position" output, F1, Euclidean).
vec3 voronoiCellPoint(vec3 p) {
	// Only the 2 x 2 x 2 cells nearest to p, not the 27 around it: the point of a farther cell is rarely the nearest,
	// and where it is, the patch's edge moves a little, which a stroke of paint does anyway. A third of the work.
	vec3 base = floor(p) + step(0.5, fract(p)) - 1.0;
	vec3 best = p;
	float bestDistance = 1e9;
	for (int z = 0; z <= 1; z++) {
		for (int y = 0; y <= 1; y++) {
			for (int x = 0; x <= 1; x++) {
				vec3 cell = base + vec3(float(x), float(y), float(z));
				vec3 point = cell + paintCellHash(cell);
				vec3 offset = point - p;
				float distance = dot(offset, offset);
				if (distance < bestDistance) {
					bestDistance = distance;
					best = point;
				}
			}
		}
	}
	return best;
}

// The brush-stroke normal.
//   normal       the surface's normal, unit (NORMAL in fragment())
//   position     where the strokes are anchored: LOCAL_POSITION for a model that moves, WORLD_POSITION for a wall
//   noiseScale   how many wobbles of the strokes per unit of `position`
//   push         how far the noise pushes the normal (Blender's mix factor, 0.73 in the study)
//   cells        how many patches across a turn of the normal: fewer is bigger strokes (8.9 in the study)
//   strength     0 keeps the smooth normal, 1 is fully painted
vec3 paintedNormal(vec3 normal, vec3 position, float noiseScale, float push, float cells, float strength) {
	vec3 q = position * noiseScale;
	vec3 noise = vec3(fbm(q, 2, 0.5, 2.0), fbm(q + vec3(17.3, 5.1, 9.7), 2, 0.5, 2.0),
		fbm(q + vec3(41.7, 23.3, 3.1), 2, 0.5, 2.0));
	// Blender's noise colour is 0..1, and linear light adds 2 * blend - 1: here fbm is already about -1..1.
	vec3 pushed = normal + push * noise;
	vec3 cellPoint = voronoiCellPoint(pushed * cells) / cells;
	vec3 painted = length(cellPoint) > 0.0001 ? normalize(cellPoint) : normal;
	// A stroke never turns the surface away from where it faces.
	if (dot(painted, normal) < 0.2) {
		painted = normalize(painted + normal);
	}
	return normalize(mix(normal, painted, strength));
}

// What one light gives a painted surface. Call it from light(), with the built-ins of light().
void paintLight(vec3 albedo, vec3 normal, vec3 lightDir, vec3 lightColor, float attenuation, float shadow,
	inout vec3 diffuseLight, inout vec3 specularLight) {
	float facing = dot(normal, lightDir);
	float wrapped = clamp((facing + wrap) / (1.0 + wrap), 0.0, 1.0);
	float band = smoothstep(bandStart - bandSoftness, bandStart + bandSoftness, wrapped);
	float lit = mix(wrapped, band, bandMix);
	// Energy as Lambert's (albedo / pi), so the lights keep the balance they have in Blender.
	vec3 reaching = lightColor * attenuation * shadow;
	diffuseLight += albedo * reaching * lit / 3.14159265;
	// A broad, soft highlight where the light hits straight on.
	specularLight += reaching * highlight * smoothstep(0.75, 0.95, facing) / 3.14159265;
}

// ---- Hand-painted textures: what a texture artist paints by hand, made from a base colour ----

// Moves a hue (0 to 1) toward another by `amount` of the way, the short way round the wheel.
float hueToward(float hue, float target, float amount) {
	float delta = target - hue;
	delta -= floor(delta + 0.5);
	return fract(hue + delta * amount);
}

// How much the tones turn the hue (warm lights, cool shades): 1 as a painter does; 0 keeps the hue (a saturated blue
// would turn green on its way to a warm light).
uniform float warmth = 1.0;

// The tone of a colour in the light or in the shade, as a painter mixes it: the light warmer, lighter and a little
// less saturated; the shade cooler, darker and more saturated. `light` is -1 (deep shade) to 1 (full light).
vec3 paintTone(vec3 linearColour, float light) {
	vec3 hsv = rgbToHsv(linearToSrgb(linearColour));
	if (light >= 0.0) {
		hsv.x = hueToward(hsv.x, 0.12, 0.25 * light * warmth);
		hsv.y *= 1.0 - 0.2 * light;
		hsv.z = min(hsv.z * (1.0 + 0.45 * light), 1.0);
	} else {
		float shade = -light;
		hsv.x = hueToward(hsv.x, 0.7, 0.2 * shade * warmth);
		hsv.y = min(hsv.y * (1.0 + 0.25 * shade), 1.0);
		hsv.z *= 1.0 - 0.5 * shade;
	}
	return srgbToLinear(hsvToRgb(hsv));
}

// Brush strokes: a noise stretched along the strokes (x) and fine across them (y), 0 to 1.
float brushStrokes(vec3 p) {
	return valueNoise(p) * 0.65 + valueNoise(p * vec3(2.3, 2.1, 2.7) + vec3(5.2)) * 0.35;
}

// Cuts a smooth value into `tones` flat tones, with edges as soft as a loaded brush leaves them.
float paintBands(float value, float tones, float softness) {
	float scaled = value * tones;
	float band = floor(scaled);
	return (band + smoothstep(0.5 - softness, 0.5 + softness, scaled - band)) / tones;
}
