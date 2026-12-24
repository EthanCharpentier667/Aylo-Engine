// A mote of light (models/dust.glb, tiny): added to what is behind it, brightest in its middle. Its colour and its
// fade come from the renderer's colour: scripts/client/dust.luau moves it.
#pragma mesh
#pragma blend additive
#pragma cull back
#pragma depth test nowrite
#pragma shadow off

uniform float density = 0.55; // how bright its middle is

void fragment() {
	float facing = clamp(dot(normalize(NORMAL), VIEW_DIR), 0.0, 1.0);
	COLOR = vec4(COLOR.rgb * density * facing * facing * facing, 1.0); // added: the colour (faded by the alpha) is the light
}
