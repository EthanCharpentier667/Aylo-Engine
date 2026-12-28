-- aylo-init: makes a new game from a template of the engine (docs/release/package.md).
target("aylo-init")
    set_kind("binary")
    set_default(false)
    add_deps("engine")
    add_files("main.cpp")
    -- In the release zip it is in `tools/`, next to `runtime/`, which holds the libraries it links. On Windows the
    -- packaging copies the DLLs next to it, as there is no rpath there.
    if not is_plat("windows") then
        add_rpathdirs("@loader_path/../runtime/lib", "@loader_path/../runtime/plugins")
    end
