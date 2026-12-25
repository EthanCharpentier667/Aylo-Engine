-- libktx, reading only: xmake-repo's ktx builds the whole KTX-Software with CMake, encoders included, on astc-encoder,
-- which does not build on every machine (no Linux arm64; on macOS, both architectures at once, which Homebrew's clang
-- cannot). A game only reads textures: this package compiles the reader, the Basis Universal transcoder and the zstd
-- decoder that come with the sources, and nothing else. In particular not the ETC decoder (external/etcdec), whose
-- license is not permissive.
package("ktx-read")
    set_homepage("https://github.com/KhronosGroup/KTX-Software")
    set_description("Reads and transcodes KTX2 textures (libktx without its encoders)")
    set_license("Apache-2.0")

    add_urls("https://github.com/KhronosGroup/KTX-Software/archive/refs/tags/$(version).tar.gz")
    add_versions("v4.4.2", "9412cb45045a503005acd47d98f9e8b47154634a50b4df21e17a1dfa8971d323")

    add_defines("KHRONOS_STATIC", "KTX_FEATURE_KTX1", "KTX_FEATURE_KTX2")

    on_install(function (package)
        io.writefile("xmake.lua", [[
            add_rules("mode.debug", "mode.release")
            target("ktx-read")
                set_kind("static")
                set_languages("c11", "cxx17")
                set_warnings("none")
                add_files("lib/basis_transcode.cpp", "lib/miniz_wrapper.cpp", "lib/checkheader.c", "lib/filestream.c",
                          "lib/glformat_str.c", "lib/hashlist.c", "lib/info.c", "lib/memstream.c", "lib/strings.c", "lib/swap.c",
                          "lib/texture.c", "lib/texture1.c", "lib/texture2.c", "lib/vkformat_check.c", "lib/vkformat_check_variant.c",
                          "lib/vkformat_str.c", "lib/vkformat_typesize.c")
                add_files("external/dfdutils/colourspaces.c", "external/dfdutils/createdfd.c",
                          "external/dfdutils/interpretdfd.c", "external/dfdutils/printdfd.c",
                          "external/dfdutils/queries.c", "external/dfdutils/vk2dfd.c")
                add_files("external/basisu/transcoder/basisu_transcoder.cpp", "external/basisu/zstd/zstddeclib.c")
                add_includedirs("include", "external", "external/basisu/zstd", "utils", "other_include")
                add_defines("LIBKTX", "KHRONOS_STATIC", "KTX_FEATURE_KTX1", "KTX_FEATURE_KTX2", "KTX_OMIT_VULKAN=1",
                            "SUPPORT_SOFTWARE_ETC_UNPACK=0", "BASISD_SUPPORT_FXT1=0", "BASISD_SUPPORT_ATC=0",
                            "BASISD_SUPPORT_PVRTC1=0", "BASISD_SUPPORT_PVRTC2=0", "BASISU_NO_ITERATOR_DEBUG_LEVEL")
                add_headerfiles("include/(ktx.h)", "include/(KHR/khr_df.h)")
        ]])
        import("package.tools.xmake").install(package)
    end)

    on_test(function (package)
        assert(package:has_cfuncs("ktxTexture2_CreateFromMemory", {includes = "ktx.h"}))
    end)
package_end()
