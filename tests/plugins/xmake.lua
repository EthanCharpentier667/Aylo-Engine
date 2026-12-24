target("plugins-tests")
    set_kind("binary")
    set_default(false)
    set_group("tests")
    add_deps("plugin-capsule", "plugin-ui", "plugin-transform", "plugin-input", "plugin-graphics", "plugin-shader", "plugin-sprite", "plugin-shape", "plugin-tilemap", "plugin-text", "plugin-particle", "plugin-mesh", "plugin-animation", "plugin-audio", "plugin-physics", "plugin-physics-debug", "plugin-ragdoll", "plugin-http", "plugin-json", "plugin-persistence", "backend-null", "editor")
    add_files("*.cpp", "../main.cpp")
    -- The skinned test models (data/make_skinned.py), embedded as byte arrays included as "<file>.h".
    add_rules("utils.bin2c", {extensions = {".glb", ".fbx"}})
    add_files("data/*.glb", "data/*.fbx")
    add_packages("gtest")
    -- LocalHttpServer.hpp: a plain HTTP server for the http plugin's tests, so none reaches the internet.
    add_packages("asio")
    -- The headers of Jolt only: the physics tests include plugins/physics/detail/, which includes them. Linking it too
    -- would give the process a second copy of its global state, next to the one in plugin-physics.
    add_packages("joltphysics", {links = {}})
    -- LocalHttpServer.hpp uses Asio's sockets, as the network module does.
    if is_plat("windows") then
        -- Asio includes windows.h: no min and max macros, which break std::max and the engine's headers.
        add_defines("_WIN32_WINNT=0x0A00", "NOMINMAX", "WIN32_LEAN_AND_MEAN")
        add_syslinks("ws2_32", "mswsock")
    end
    add_tests("default")
