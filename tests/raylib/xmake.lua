target("raylib-tests")
    set_kind("binary")
    set_default(false)
    set_group("tests")
    -- What the raylib renderer computes without OpenGL; drawing needs a window, which CI has not.
    add_deps("backend-raylib", "contract-renderer")
    add_files("*.cpp", "../main.cpp")
    add_packages("gtest")
    add_tests("default")
