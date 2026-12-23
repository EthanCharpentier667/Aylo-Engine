-- Model: reads the 3D model files (glTF, FBX, OBJ) into plain data, with no GPU and no ECS, so both sides can load it:
-- the mesh plugin (client) uploads what it reads, and the server will read skeletons and clips from the same files
-- (docs/animation/design.md, decision A4). The one module that links the readers.
add_requires("cgltf v1.15", {alias = "cgltf"})
add_requires("ufbx v0.23.0", {alias = "ufbx"})
add_requires("mikktspace 2020.03.26", {alias = "mikktspace"})

target("model")
    set_kind("shared")
    set_basename("aylo-model")
    add_files("**.cpp")
    add_headerfiles("**.hpp|detail/**.hpp")
    add_defines("AYLO_MODEL_BUILD", {public = false})
    -- StaticMeshDesc is the vertices and parts a model reads into.
    add_deps("core", "contract-renderer", {public = true})
    -- Headers are included as "aylo/model/...".
    add_includedirs("$(projectdir)/src", {public = true})
    add_packages("glm", {public = true})
    add_defines("GLM_FORCE_XYZW_ONLY", {public = true})
    -- Private: cgltf (glTF) only in detail/GltfLoader.cpp, ufbx (FBX, OBJ) only in detail/UfbxLoader.cpp, mikktspace
    -- (tangents) only in detail/Tangents.cpp.
    add_packages("cgltf", "ufbx", "mikktspace")
