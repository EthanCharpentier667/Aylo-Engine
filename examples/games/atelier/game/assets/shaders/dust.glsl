// A puff of dust (models/dust.glb): soft at its edges, where the eye grazes it, and thin. Its colour and its fade come
// from the renderer's colour: scripts/client/dust.luau grows it, lifts it and fades it out.
#pragma mesh
#pragma blend alpha
#pragma cull back
#pragma depth test nowrite
#pragma shadow off

uniform float density = 0.8; // how opaque its middle is

void fragment() {
	float facing = clamp(dot(normalize(NORMAL), VIEW_DIR), 0.0, 1.0);
	COLOR *= density * smoothstep(0.0, 0.75, facing); // premultiplied: the colour fades with the alpha
}
