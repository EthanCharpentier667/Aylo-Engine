-- Plugins: the engine as ECS plugins, one shared library per plugin (aylo-plugin-<name>). Each one keeps its own code
-- and declares its own components, resources and events. It links the plugins whose code it uses, and names the ones
-- it requires in getDependencies(): no plugin adds another.

-- Keep debug_renderer at its default: that option does not reach Jolt's CMake (the library is always built with
-- JPH_DEBUG_RENDERER), and a define that differs from the library's makes JPH::RegisterTypes() abort.
-- 32-bit object layers: each body's layer holds a static flag, its collision categories and its mask (1 + 15 + 15 bits,
-- see physics/detail/Layers). This option does reach Jolt's CMake, and the package adds the matching define for us.
-- cross_platform_deterministic is off: what it gives and costs is measured (docs/physics/design.md, "Determinism between
-- platforms"), with this option, which .github/workflows/physics-measures.yml sets.
option("physics-determinism", {default = "off", showmenu = true, values = {"off", "jolt", "strict"},
                               description = "To measure: \"jolt\" builds Jolt with CROSS_PLATFORM_DETERMINISTIC, "
                                             .. "\"strict\" also the physics plugin without fused operations"})
add_requires("joltphysics 5.6.x",
             {alias = "joltphysics",
              configs = {object_layer_bits = "32",
                         cross_platform_deterministic = (get_config("physics-determinism") or "off") ~= "off"}})
add_requires("nlohmann_json 3.12.x", {alias = "nlohmann_json"})
add_requires("yoga 3.2.x", {alias = "yoga"})
includes("graphics/ktx.lua")
add_requires("ktx-read v4.4.2", {alias = "ktx-read"})
-- HTTPS for the http plugin: Schannel on Windows, OpenSSL 3 elsewhere (the package picks it). Never the system's, nor
-- its OpenSSL: xmake builds both, static, as the system's (apt's libcurl4 and libssl3, Homebrew's openssl@4) are shared
-- libraries the release does not hold (docs/release/self-contained.md).
add_requires("libcurl 8.x", {alias = "libcurl", system = false})
add_requireconfs("libcurl.openssl3", "libcurl.openssl", {system = false, override = true})

-- Starts the target of the plugin `name` and what every plugin shares. `deps`: the libraries its public headers use.
local function plugin(name, deps)
    target("plugin-" .. name)
        set_kind("shared")
        set_basename("aylo-plugin-" .. name)
        add_defines("AYLO_PLUGIN_" .. name:upper():gsub("-", "_") .. "_BUILD", {public = false})
        add_deps("core", "ecs", {public = true})
        for _, dep in ipairs(deps) do
            add_deps(dep, {public = true})
        end
        -- Headers are included as "plugins/...".
        add_includedirs("..", {public = true})
        add_packages("glm", {public = true})
        -- Plain x/y/z/w members instead of unions (cppcoreguidelines-pro-type-union-access).
        add_defines("GLM_FORCE_XYZW_ONLY", {public = true})
        add_rules("aylo.plugin_library")
        -- Embeds the plugin's setup forms (<Name>Forms.luau) as byte arrays, included as "<file>.luau.h".
        add_rules("utils.bin2c", {extensions = {".luau", ".glsl"}})
end

plugin("capsule", {})
    add_files("capsule/**.cpp")
    add_files("capsule/CapsuleForms.luau")
    add_headerfiles("capsule/**.hpp", "capsule/**.tpp")

plugin("transform", {})
    add_files("transform/**.cpp")
    add_files("transform/TransformForms.luau")
    add_headerfiles("transform/**.hpp", "transform/**.tpp")

plugin("input", {"contract-platform"})
    add_files("input/**.cpp")
    add_files("input/InputForms.luau")
    add_headerfiles("input/**.hpp", "input/**.tpp")

plugin("graphics", {"contract-renderer", "plugin-input", "plugin-transform"})
    add_files("graphics/**.cpp")
    add_files("graphics/TextureForms.luau")
    add_headerfiles("graphics/**.hpp", "graphics/**.tpp")
    -- Decodes image files into texture pixels (graphics/ImageDecoding.cpp). Private.
    add_packages("stb")
    -- Reads and transcodes KTX2 textures. Private: only graphics/Ktx2Decoding.cpp includes it.
    add_packages("ktx-read")

plugin("shader", {"plugin-graphics"})
    add_files("shader/**.cpp")
    add_files("shader/ShaderForms.luau")
    add_headerfiles("shader/**.hpp", "shader/**.tpp")
    -- The shaders' compiler (glslang, required by the root xmake.lua). Private: only shader/detail/ShaderCompiler.cpp
    -- includes it.
    add_packages("glslang")
    -- Reads and writes the material files. Private: only shader/MaterialFile.cpp includes it.
    add_packages("nlohmann_json")
    -- The shaders ABI of the renderer contract (contract/renderer/shaders/*.glsl), the prelude of the game's shaders,
    -- embedded as byte arrays that shader/detail/ShaderAssembler.cpp includes as "<file>.glsl.h".
    add_files("../contract/renderer/shaders/*.glsl")
    -- The shaders the engine gives games ("@aylo/<name>.glsl", shader/BuiltinShaders.cpp), embedded the same way.
    add_files("shader/builtin/*.glsl")

plugin("shape", {"plugin-graphics", "plugin-transform"})
    add_files("shape/**.cpp")
    add_headerfiles("shape/**.hpp", "shape/**.tpp")

plugin("sprite", {"plugin-graphics", "plugin-shader", "plugin-transform"})
    add_files("sprite/**.cpp")
    add_files("sprite/SpriteForms.luau")
    add_headerfiles("sprite/**.hpp", "sprite/**.tpp")
    -- Reads Aseprite and TexturePacker atlases, and packs images with stb_rect_pack. Private: only sprite/detail/
    -- includes them.
    add_packages("nlohmann_json", "stb")

plugin("tilemap", {"plugin-graphics", "plugin-transform"})
    add_files("tilemap/**.cpp")
    add_files("tilemap/TilemapForms.luau")
    add_headerfiles("tilemap/**.hpp", "tilemap/**.tpp")
    -- Reads Tiled maps. Private: only tilemap/detail/ includes it.
    add_packages("nlohmann_json")

plugin("text", {"plugin-graphics", "plugin-shader", "plugin-transform"})
    add_files("text/**.cpp")
    add_files("text/TextForms.luau")
    add_headerfiles("text/**.hpp", "text/**.tpp")
    -- Reads msdf-atlas-gen fonts. Private: only text/detail/ includes it.
    add_packages("nlohmann_json")

plugin("particle", {"plugin-graphics", "plugin-shader", "plugin-transform"})
    add_files("particle/**.cpp")
    add_files("particle/ParticleForms.luau")
    add_headerfiles("particle/**.hpp", "particle/**.tpp")
    -- Reads and writes the effect files. Private: only particle/ParticleFile.cpp includes it.
    add_packages("nlohmann_json")

-- The model files are read by the `model` library (src/aylo/model/), which both sides can load.
plugin("mesh", {"plugin-graphics", "plugin-shader", "plugin-transform", "plugin-animation", "model"})
    add_files("mesh/**.cpp")
    add_files("mesh/MeshForms.luau")
    add_headerfiles("mesh/**.hpp")

-- Skeletons, clips and, later, the animators: both sides, no renderer (docs/animation/design.md).
plugin("animation", {"plugin-transform", "model"})
    add_files("animation/**.cpp")
    add_files("animation/AnimationForms.luau")
    add_headerfiles("animation/**.hpp")

plugin("audio", {"contract-audiodevice", "plugin-transform"})
    add_files("audio/**.cpp")
    add_files("audio/AudioForms.luau")
    add_headerfiles("audio/**.hpp", "audio/**.tpp")
    add_packages("nlohmann_json")  -- the import files of the sounds

plugin("physics", {"plugin-transform", "model"})
    add_files("physics/**.cpp|debug/**.cpp")
    add_files("physics/PhysicsForms.luau")
    add_headerfiles("physics/**.hpp|debug/**.hpp", "physics/**.tpp")
    -- The physics engine. Private: only physics .cpp files and physics/detail/ include Jolt.
    add_packages("joltphysics")
    if get_config("physics-determinism") == "strict" and not is_plat("windows") then
        add_cxflags("-ffp-contract=off")  -- MSVC does not fuse unless asked to
    end
    -- Reads the images of the height fields. Private: only physics/ColliderAssets.cpp includes it.
    add_packages("stb")

plugin("physics-debug", {"plugin-physics", "plugin-graphics", "plugin-input", "plugin-shape", "plugin-transform"})
    add_files("physics/debug/**.cpp")
    add_headerfiles("physics/debug/**.hpp")

-- Between the animation and the physics, which do not know each other: the bones moved by bodies.
plugin("ragdoll", {"plugin-animation", "plugin-physics", "plugin-transform", "model"})
    add_files("ragdoll/**.cpp")
    add_headerfiles("ragdoll/**.hpp")

plugin("ui", {"plugin-graphics", "plugin-input", "plugin-text"})
    add_files("ui/**.cpp")
    add_files("ui/UiForms.luau")
    add_headerfiles("ui/**.hpp", "ui/**.tpp")
    -- Computes the layout. Private: only ui/detail/UiLayout.cpp includes it.
    add_packages("yoga")

plugin("http", {})
    add_files("http/**.cpp")
    add_files("http/HttpForms.luau")
    add_headerfiles("http/**.hpp|detail/**.hpp")
    -- The HTTPS client. Private: only http/detail/ includes curl.
    add_packages("libcurl")
    -- curl includes windows.h: without these, its min and max macros break std::max and the engine's headers.
    if is_plat("windows") then
        add_defines("NOMINMAX", "WIN32_LEAN_AND_MEAN")
    end

plugin("json", {})
    add_files("json/**.cpp")
    add_files("json/JsonForms.luau")
    add_headerfiles("json/**.hpp")
    -- Encodes and decodes JSON for scripts (aylo.json.encode / decode). Private: only json/detail/ includes it.
    add_packages("nlohmann_json")

plugin("persistence", {})
    add_files("persistence/**.cpp")
    add_files("persistence/PersistenceForms.luau")
    add_headerfiles("persistence/**.hpp")

-- Every plugin library, for what loads them without linking them: the executables build after it.
target("plugin-libraries")
    set_kind("phony")
    add_deps("plugin-audio", "plugin-capsule", "plugin-graphics", "plugin-http", "plugin-input", "plugin-json", "plugin-mesh", "plugin-particle",
             "plugin-persistence", "plugin-physics", "plugin-physics-debug", "plugin-ragdoll", "plugin-shader", "plugin-shape", "plugin-sprite", "plugin-text",
             "plugin-tilemap", "plugin-transform", "plugin-ui")
