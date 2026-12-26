// The landscape behind the window: a painting, already blurred as if out of focus, drawn as it is (no light falls
// on it), a little brighter and hazier than the room so it reads as far away and sunlit.
#pragma mesh
#pragma shadow off
#include "@aylo/color.glsl"

uniform float brightness = 1.25;
uniform vec3 haze = vec3(1.0, 0.82, 0.6);     // sRGB, the warm air between the window and the hills
uniform float hazeAmount = 0.15;

void fragment() {
	COLOR.rgb = mix(COLOR.rgb, srgbToLinear(haze) * COLOR.a, hazeAmount) * brightness;
}
