-- Jolt alone, without the physics plugin, which steps on the caller's thread: this measures whether it should.
target("PhysicsJobPool")
    set_kind("binary")
    set_default(false)
    add_files("src/**.cpp")
    add_packages("joltphysics")
    -- As Jolt is built, or the pool cannot derive from its classes.
    add_cxxflags("-fno-rtti", {tools = {"clang", "clangxx", "gcc", "gxx"}})
    add_cxxflags("/GR-", {tools = {"cl", "clang_cl"}})
