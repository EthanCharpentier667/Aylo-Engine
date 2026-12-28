// @aylo/unlit.glsl: a 3D material of one colour whatever the light: a hologram, a sign, a cartoon look.
#pragma mesh
#include "@aylo/color.glsl"

uniform vec4 color = vec4(0.8, 0.8, 0.8, 1.0);  // As the colour picker shows it, times the model's own colour.
uniform float brightness = 1.0;                 // Over 1, it glows with a bloom effect.
uniform vec2 tiling = vec2(1.0, 1.0);           // How many times the texture repeats.
uniform vec2 offset = vec2(0.0, 0.0);
uniform sampler2D colorTexture;                 // The colour, times `color`.

void fragment() {
    vec4 painted = texture(colorTexture, UV * tiling + offset);  // Premultiplied by its alpha, as every image.
    COLOR *= painted * vec4(srgbToLinear(color.rgb) * color.a, color.a);
    COLOR.rgb *= brightness;
}
