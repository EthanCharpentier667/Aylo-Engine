// The canvas on the easel: the picture from its texture, and around it the primed cloth painted by hand, as the
// mannequin is: cream tones in flat bands, long diagonal brush strokes, warmer where lit, cooler and darker toward the
// edges. Where the texture is paint (coloured), the picture stays as it is.
#pragma mesh
#pragma lit
#include "lib/paint.glsl"

uniform vec3 primeColor = vec3(0.93, 0.87, 0.75);  // sRGB, the primed cloth
uniform float strokeScale = 9.0;                   // strokes per metre
uniform float edgeShade = 0.7;                     // how much darker toward the edges

void fragment() {
	vec3 picture = ALBEDO;
	float high = max(picture.r, max(picture.g, picture.b));
	float low = min(picture.r, min(picture.g, picture.b));
	// The background is light and little coloured (the paint is strongly coloured): there, no paint.
	float background = smoothstep(0.3, 0.15, high - low) * smoothstep(0.3, 0.5, high);

	// Long strokes on a slant, and finer ones on the other slant over them.
	vec2 uv = UV;
	vec2 slant = vec2(uv.x * 0.8 + uv.y * 0.6, uv.y * 0.8 - uv.x * 0.6);
	float strokes = fbm(vec2(slant.x * strokeScale * 0.25, slant.y * strokeScale * 2.0), 3, 0.5, 2.0);
	float fine = valueNoise(vec2(slant.y * strokeScale * 1.5, slant.x * strokeScale * 8.0));

	// Painted light: the middle and the top left lighter, the edges darker.
	vec2 fromCentre = abs(uv - 0.5) * 2.0;
	float edge = max(fromCentre.x, fromCentre.y);
	float light = 0.35 - smoothstep(0.55, 1.0, edge) * edgeShade + (0.5 - uv.x) * 0.25 + (uv.y - 0.5) * 0.25;
	light += (strokes - 0.5) * 0.45 + (fine - 0.5) * 0.15;
	light = paintBands(clamp(light * 0.5 + 0.5, 0.0, 1.0), 4.0, 0.2) * 2.0 - 1.0;
	vec3 primed = paintTone(srgbToLinear(primeColor), light * 0.35);

	ALBEDO = mix(picture, primed, background);
	NORMAL = paintedNormal(NORMAL, LOCAL_POSITION, 6.0, 0.73, 5.0, 0.2);
	ROUGHNESS = 1.0;
	METALLIC = 0.0;
}

void light() {
	paintLight(ALBEDO, NORMAL, LIGHT_DIR, LIGHT_COLOR, ATTENUATION, SHADOW, DIFFUSE_LIGHT, SPECULAR_LIGHT);
}
