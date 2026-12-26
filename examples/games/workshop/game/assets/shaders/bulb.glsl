// The bulb of a lamp: it gives light, it takes none. Brighter than white, so that the bloom spreads it.
#pragma mesh
#pragma shadow off

uniform vec3 glow = vec3(1.0, 0.78, 0.45); // linear
uniform float brightness = 4.0;

void fragment() {
	COLOR = vec4(glow * brightness, 1.0);
}
