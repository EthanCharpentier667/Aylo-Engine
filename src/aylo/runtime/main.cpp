/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** main
*/

// aylo-runtime: runs a game in `game/` (or the <directory> given first), with the plugins and backends its project.luau
// names, loaded from their libraries. It runs the client side by default, the headless server side with `--server`, and
// both sides in one window, without a network, with `--standalone`.
// A game exported to be played alone (`aylo-export --standalone`) runs both sides without the flag.
// Every other flag goes to project.luau as `engine.args`. The editor is another program, `aylo-editor`.
//   aylo-runtime [--server | --standalone] [--ticks <n>] [<directory>] [--<flag> <value>]...
//   aylo-runtime --version

#include <algorithm>
#include <cstddef>
#include <exception>
#include <iostream>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "aylo/build/BuildInfo.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "aylo/engine/CommandLine.hpp"
#include "aylo/engine/Engine.hpp"
#include "core/library/LibraryEntry.hpp"
#include "core/system/ExecutablePath.hpp"
#include "core/version/Version.hpp"

namespace {
constexpr int kErrorCode = 84;                          ///< What the program returns when it cannot run the game.
constexpr std::string_view kVersionFlag = "--version";  ///< Prints the version of the engine and stops.

/// @brief Prints what `--version` says: the version, the commit, the toolchain and the library ABI version.
void printVersion() {
    const aylo::core::version::VersionInfo info{
        .version = aylo::build::kEngineVersion,
        .commit = aylo::build::kEngineCommit,
        .toolchain = AYLO_LIBRARY_TOOLCHAIN,
        .libraryAbiVersion = aylo::core::library::kLibraryAbiVersion,
    };

    std::cout << aylo::core::version::describe(info);
}
}  // namespace

int main(const int argc, char** argv) {
    try {
        const std::span rawArgs{argv, static_cast<std::size_t>(argc)};
        std::vector<std::string> args;
        if (!rawArgs.empty()) {  // Some platforms start a program with no argv[0].
            args.assign(rawArgs.begin() + 1, rawArgs.end());
        }
        if (std::ranges::find(args, kVersionFlag) != args.end()) {
            printVersion();
            return 0;
        }
        const aylo::ecs::RunMode mode =
            aylo::engine::takeRunMode(args, aylo::engine::defaultRunMode(aylo::core::system::getExecutableDirectory()));
        const std::optional<std::size_t> ticks = aylo::engine::takeFrameLimit(args);
        aylo::engine::Engine engine{{
            .mode = mode,
            .args = std::move(args),
        }};

        return engine.run(ticks);
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << '\n';
        return kErrorCode;
    }
}
