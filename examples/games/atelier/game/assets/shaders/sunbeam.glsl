// The sunbeam: the window's opening pushed along the sun's light to the floor (models/sunbeam.glb), drawn added to
// what is behind it. It is brighter where the eye looks through more of it, comes in streaks that drift slowly, fades
// at the window and the floor and on its sides, and carries specks of dust that catch the light.
// Its UV: x along the beam (0 at the window, 1 at the floor), y across each side (0 to 1).
#pragma mesh
#pragma blend additive
#pragma cull none
#pragma depth test nowrite
#pragma shadow off
#include "@aylo/noise.glsl"
#include "@aylo/color.glsl"

uniform vec3 beamColor = vec3(1.0, 0.78, 0.48);   // sRGB
uniform float strength = 1.1;
uniform vec3 beamDir = vec3(0.3, -0.5, 0.8);      // the sun's light, unit: scripts/client/sun.luau sets it
uniform float streakScale = 2.2;                  // streaks per metre across the beam
uniform float drift = 0.05;                       // how fast the streaks move
uniform float dust = 0.35;                        // how bright the specks are; 0 for none

void fragment() {
	float along = UV.x;
	float ends = smoothstep(0.03, 0.35, along) * (1.0 - smoothstep(0.45, 1.0, along));
	float sides = sin(3.14159265 * clamp(UV.y, 0.0, 1.0));

	// Streaks: a noise of the position across the beam, the same all along it.
	vec3 p = WORLD_POSITION - dot(WORLD_POSITION, beamDir) * beamDir;
	float streaks = valueNoise(p * streakScale + vec3(TIME * drift)) * 0.7
		+ valueNoise(p * streakScale * 3.1 - vec3(TIME * drift * 1.7)) * 0.3;
	streaks = smoothstep(0.25, 0.85, streaks);

	// Seen edge on, the eye goes through more light.
	float grazing = 1.0 - abs(dot(NORMAL, VIEW_DIR)) * 0.6;

	// Dust: rare bright specks, drifting down slowly and sideways.
	vec3 q = WORLD_POSITION * 26.0 + vec3(TIME * 0.15, TIME * 0.35, 0.0);
	float speck = smoothstep(0.93, 0.97, valueNoise(q)) * dust;

	vec3 light = srgbToLinear(beamColor) * strength;
	COLOR = vec4(light * (ends * sides * grazing * (0.35 + streaks) + light * 6.0 * speck * ends), 1.0);
}
