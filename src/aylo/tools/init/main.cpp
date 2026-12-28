/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** main
*/

// aylo-init: makes a new game from a template of the engine, with its name in its project.luau. In the release zip it
// is in `tools/`, and the templates in `templates/`.
//   aylo-init <name> [--template <template>] [--output <folder>] [--templates <directory>]
#include <cstddef>
#include <exception>
#include <filesystem>
#include <format>
#include <iostream>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "aylo/engine/project/NewGame.hpp"
#include "core/layout/Layout.hpp"
#include "core/system/Arguments.hpp"
#include "core/system/ExecutablePath.hpp"

namespace {
namespace project = aylo::engine::project;

constexpr int kErrorCode = 84;  ///< What the program returns when it makes no game.
constexpr std::string_view kDefaultTemplate = "game";

constexpr std::string_view kUsage =
    "usage: aylo-init <name> [--template <template>] [--output <folder>] [--templates <directory>]\n"
    "  <name>       the game's name, the title of its window (in quotes if it has spaces)\n"
    "  --template   the game it starts as (default: game, an empty one)\n"
    "  --output     the folder to make (default: one named after the game, here); it must not exist\n"
    "  --templates  where the templates are (default: the zip's templates/, next to tools/)\n"
    "  --           what follows is the name, even if it starts with --\n";

/// @return @p text, in UTF-8, as a path.
std::filesystem::path toPath(const std::string& text) { return std::u8string{text.begin(), text.end()}; }

/// @return What @p args ask for, or nothing if they are not valid (what is wrong and the usage are printed).
std::optional<project::NewGameRequest> parse(const std::vector<std::string>& args) {
    project::NewGameRequest request{
        .title = {},
        .templateName = std::string{kDefaultTemplate},
        .templates = aylo::core::system::getExecutableDirectory().parent_path() / aylo::core::layout::kTemplatesFolder,
        .output = {}};
    bool named = false;
    bool options = true;
    for (std::size_t index = 0; index < args.size(); ++index) {
        const std::string& arg = args.at(index);
        if (options && arg == "--") {
            options = false;
            continue;
        }
        if (!options || !arg.starts_with("--")) {
            if (named) {
                std::cerr << std::format("a game has one name: put it in quotes if it has spaces\n{}", kUsage);
                return std::nullopt;
            }
            request.title = arg;
            named = true;
            continue;
        }
        if (arg != "--template" && arg != "--output" && arg != "--templates") {
            std::cerr << std::format("unknown option {}\n{}", arg, kUsage);
            return std::nullopt;
        }
        if (index + 1 >= args.size()) {
            std::cerr << std::format("{} needs a value\n{}", arg, kUsage);
            return std::nullopt;
        }
        const std::string& value = args.at(++index);
        if (arg == "--template") {
            request.templateName = value;
        } else if (arg == "--output") {
            request.output = toPath(value);
        } else {
            request.templates = toPath(value);
        }
    }
    if (!named) {
        std::cerr << kUsage;
        return std::nullopt;
    }
    return request;
}
}  // namespace

int main(const int argc, char** argv) {
    try {
        const std::vector<std::string> args =
            aylo::core::system::getArguments(std::span{argv, static_cast<std::size_t>(argc)});
        if (!args.empty() && (args.front() == "--help" || args.front() == "-h")) {
            std::cout << kUsage;
            return 0;
        }
        const std::optional<project::NewGameRequest> request = parse(args);
        if (!request) {
            return kErrorCode;
        }
        const std::u8string folder = project::makeNewGame(*request).generic_u8string();
        std::cout << std::format("Made {}\n", std::string{folder.begin(), folder.end()});
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << '\n';
        return kErrorCode;
    }
}
