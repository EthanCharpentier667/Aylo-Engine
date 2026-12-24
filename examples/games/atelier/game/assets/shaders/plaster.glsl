// The atelier's walls and ceiling: plaster painted in big, uneven patches, like the backdrop of the study.
// The patches and the brush strokes are baked in textures/plaster.png (made by the generator plaster_tex.py), laid
// over each wall in world space: one texture read for each pixel, where computing the noise cost a third of the frame.
#pragma mesh
#pragma lit
#include "lib/paint.glsl"

uniform vec3 baseColor = vec3(0.42, 0.45, 0.5);      // sRGB
uniform vec3 stainColor = vec3(0.31, 0.33, 0.39);    // sRGB: the darker patches
uniform vec3 dabColor = vec3(0.56, 0.57, 0.58);      // sRGB: the lighter dabs
uniform float tileSize = 8.0;                        // metres covered by the texture, as it was baked
uniform float strokeStrength = 0.7;                  // 0: a smooth wall; 1: every stroke tilted its full amount
// R: the stains, G: the dabs, B: one random value per brush stroke.
uniform sampler2D masks;

void fragment() {
	// The plane of the wall: the two world axes across its normal.
	vec3 facing = abs(NORMAL);
	vec3 across = facing.x > facing.y && facing.x > facing.z ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
	vec3 up = normalize(cross(NORMAL, across));
	vec2 uv = vec2(dot(WORLD_POSITION, across), dot(WORLD_POSITION, up)) / tileSize;
	vec3 m = textureGrad(masks, fract(uv), dFdx(uv), dFdy(uv)).rgb;

	vec3 colour = mix(srgbToLinear(baseColor), srgbToLinear(stainColor), m.r);
	colour = mix(colour, srgbToLinear(dabColor), m.g * 0.6);
	ALBEDO = colour * COLOR.rgb;

	// Each stroke tilts the light its own way, so it changes in flat patches as strokes of paint do.
	float angle = m.b * 6.2831853;
	float amount = (0.05 + 0.15 * fract(m.b * 7.31)) * strokeStrength;
	NORMAL = normalize(NORMAL + (across * cos(angle) + up * sin(angle)) * amount);
	ROUGHNESS = 1.0;
}

void light() {
	paintLight(ALBEDO, NORMAL, LIGHT_DIR, LIGHT_COLOR, ATTENUATION, SHADOW, DIFFUSE_LIGHT, SPECULAR_LIGHT);
}
