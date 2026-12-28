// @aylo/lit.glsl: the engine's 3D material, lit by the lights and the sky of the scene. What a new material starts with.
#pragma mesh
#pragma lit
#include "@aylo/color.glsl"

uniform vec4 color = vec4(0.8, 0.8, 0.8, 1.0);  // As the colour picker shows it, times the model's own colour.
uniform float metallic = 0.0;                   // 0: plastic, wood, stone. 1: metal.
uniform float roughness = 0.5;                  // 0: a mirror. 1: chalk.
uniform vec3 emissionColor = vec3(0.0);         // The light it gives off itself.
uniform float emissionStrength = 1.0;
uniform float normalStrength = 1.0;             // How deep the bumps of normalTexture look.
uniform vec2 tiling = vec2(1.0, 1.0);           // How many times the textures repeat.
uniform vec2 offset = vec2(0.0, 0.0);
uniform sampler2D colorTexture;    // The colour, times `color`.
uniform sampler2D normalTexture;   // A tangent-space normal map, green up (OpenGL).
uniform sampler2D surfaceTexture;  // As glTF: red the occlusion, green the roughness, blue the metal.

void fragment() {
    vec2 uv = UV * tiling + offset;
    vec4 painted = texture(colorTexture, uv);  // Premultiplied by its alpha, as every image.
    vec3 paint = painted.a > 0.0 ? painted.rgb / painted.a : vec3(0.0);
    ALBEDO *= srgbToLinear(color.rgb) * paint;
    ALPHA *= color.a * painted.a;

    // The two others hold data in an image the engine reads as colours: back to what the file has.
    vec3 surface = linearToSrgb(texture(surfaceTexture, uv).rgb);
    AO *= surface.r;
    ROUGHNESS = clamp(roughness * surface.g, 0.0, 1.0);
    METALLIC = clamp(metallic * surface.b, 0.0, 1.0);

    vec3 bump = linearToSrgb(texture(normalTexture, uv).rgb);
    bool hasBump = bump.x + bump.y < 1.99;  // No texture reads white, which no normal map holds.
    if (hasBump) {
        vec3 along = TANGENT;
        vec3 up = BINORMAL;
        if (dot(TANGENT, TANGENT) == 0.0) {
            // A model without tangents: the directions the texture grows in, from how it changes between the pixels.
            vec3 right = dFdx(WORLD_POSITION);
            vec3 down = dFdy(WORLD_POSITION);
            vec3 overRight = cross(down, NORMAL);
            vec3 overDown = cross(NORMAL, right);
            float side = dot(NORMAL, cross(right, down)) < 0.0 ? -1.0 : 1.0;
            along = (overRight * dFdx(uv).x + overDown * dFdy(uv).x) * side;
            up = -(overRight * dFdx(uv).y + overDown * dFdy(uv).y) * side;  // V grows down the image
            float size = sqrt(max(dot(along, along), dot(up, up)));
            along = size > 0.0 ? along / size : vec3(0.0);
            up = size > 0.0 ? up / size : vec3(0.0);
        }
        vec3 tilted = bump * 2.0 - 1.0;
        tilted.xy *= normalStrength;
        NORMAL = normalize(mat3(along, up, NORMAL) * tilted);
    }
    EMISSION += srgbToLinear(emissionColor) * emissionStrength;
}
