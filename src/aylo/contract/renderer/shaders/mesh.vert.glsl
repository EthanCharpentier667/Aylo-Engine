/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** mesh.vert
*/

// The vertex stage of static meshes (`#pragma mesh`): a vertex of the model, placed by the draw's model matrix and seen
// through the frame's 3D camera. The draw's data (common.glsl, AYLO_MESH) is in the frame's buffer of mesh draws.
layout(location = 0) in vec3 ayloPosition;  // In the model's space.
layout(location = 1) in vec3 ayloNormal;    // In the model's space.
layout(location = 2) in vec2 ayloUv;
layout(location = 3) in vec4 ayloTangent;      // In the model's space; w: the bitangent's sign.
layout(location = 4) in vec4 ayloVertexColor;  // White without one.
layout(location = 5) in vec2 ayloUv2;
layout(location = 6) in uvec4 ayloSkinJoints;   // The joints a skinned vertex follows; 0 for a rigid mesh.
layout(location = 7) in vec4 ayloSkinWeights;   // How much each moves it; (1, 0, 0, 0) for a rigid mesh.
layout(location = 0) out vec2 ayloUvOut;
layout(location = 1) out vec4 ayloColorOut;
layout(location = 2) flat out uint ayloBlendOut;
layout(location = 3) out vec3 ayloWorldOut;   // The vertex in the world, after vertex().
layout(location = 4) out vec3 ayloLocalOut;   // The vertex in the model's space, after vertex().
layout(location = 5) out vec4 ayloTangentOut;  // In the world; w: the bitangent's sign.
layout(location = 6) out vec4 ayloVertexColorOut;
layout(location = 8) out vec2 ayloUv2Out;
layout(location = 7) out vec3 ayloNormalOut;  // In the world.

// The matrix that moves this vertex from its bind pose: its joints' matrices weighted, or the identity for a rigid
// draw, a vertex of no weight, and a joint past the draw's.
mat4 ayloSkinMatrix() {
    const uvec4 ayloSkin = ayloMeshDraws[ayloPart.draw].skin;
    if (ayloSkin.y == 0u || dot(ayloSkinWeights, vec4(1.0)) <= 0.0) {
        return mat4(1.0);
    }
    mat4 ayloMatrix = mat4(0.0);
    for (int ayloSlot = 0; ayloSlot < 4; ++ayloSlot) {
        const uint ayloJointIndex = ayloSkinJoints[ayloSlot];
        ayloMatrix += ayloSkinWeights[ayloSlot] *
                      (ayloJointIndex < ayloSkin.y ? ayloJoint[ayloSkin.x + ayloJointIndex] : mat4(1.0));
    }
    return ayloMatrix;
}

#pragma aylo_shader

void main() {
    ayloLoadMeshDraw();
    // Skinned first: vertex() and the rest see the vertex where its joints put it, in the model's space.
    const mat4 ayloSkinned = ayloSkinMatrix();
    const mat3 ayloSkinnedAxes = mat3(ayloSkinned);
    VERTEX = (ayloSkinned * vec4(ayloPosition, 1.0)).xyz;
    NORMAL = ayloSkinnedAxes * ayloNormal;
    // The part's texture transform (KHR_texture_transform): scale, rotate, then offset.
    const float ayloCos = cos(ayloPart.uvRotation);
    const float ayloSin = sin(ayloPart.uvRotation);
    UV = (mat2(ayloCos, -ayloSin, ayloSin, ayloCos) * (ayloUv * ayloPart.uvTransform.zw)) + ayloPart.uvTransform.xy;
    UV2 = ayloUv2;
    TANGENT = ayloSkinnedAxes * ayloTangent.xyz;
    BINORMAL = cross(NORMAL, TANGENT) * ayloTangent.w;
    VERTEX_COLOR = ayloVertexColor;
    COLOR = ayloMeshDraws[ayloPart.draw].color * ayloPart.baseColor * ayloVertexColor;
    WORLD_POSITION = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
#pragma aylo_main
    const vec4 ayloWorld = MODEL_MATRIX * vec4(VERTEX, 1.0);
    // From the camera first, then turned and projected: far from the world's origin, its coordinates are big numbers whose
    // small differences a float loses, and surfaces close to each other show through. The subtraction keeps them.
    const vec3 ayloFromCamera = mat3(MODEL_MATRIX) * VERTEX + (MODEL_MATRIX[3].xyz - ayloFrame.cameraPosition.xyz);
    gl_Position = ayloFrame.projection * vec4(mat3(ayloFrame.view) * ayloFromCamera, 1.0);
    ayloWorldOut = ayloWorld.xyz;
    ayloLocalOut = VERTEX;
    ayloUvOut = UV;
    ayloColorOut = vec4(COLOR.rgb * COLOR.a, COLOR.a);
    ayloBlendOut = 0u;
    ayloNormalOut = NORMAL_MATRIX * NORMAL;
    ayloTangentOut = vec4(mat3(MODEL_MATRIX) * TANGENT, ayloTangent.w);
    ayloVertexColorOut = VERTEX_COLOR;
    ayloUv2Out = UV2;
}
