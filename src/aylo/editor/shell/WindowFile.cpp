/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** WindowFile
*/

#include "WindowFile.hpp"

#include <filesystem>
#include <fstream>
#include <glm/ext/vector_int2.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <ios>
#include <optional>
#include <string>
#include <system_error>

#include "aylo/contract/platform/WindowPlacement.hpp"

namespace aylo::editor::shell {

namespace {
constexpr unsigned int kSmallest = 200;    ///< A side below this is not a window anybody works in.
constexpr unsigned int kLargest = 32'768;  ///< Nor is one above this.

/// @return Whether an editor can be used in a window of @p size.
bool isUsable(glm::uvec2 size) noexcept {
    return size.x >= kSmallest && size.y >= kSmallest && size.x <= kLargest && size.y <= kLargest;
}
}  // namespace

contract::platform::WindowPlacement keepPlacement(const contract::platform::WindowPlacement& kept,
                                                  const contract::platform::WindowPlacement& current) noexcept {
    if (!isUsable(current.size)) {
        return kept;
    }
    if (current.maximized) {
        contract::platform::WindowPlacement maximized = kept;
        maximized.maximized = true;
        return maximized;
    }
    return current;
}

std::optional<contract::platform::WindowPlacement> readWindowFile(const std::filesystem::path& file) {
    std::ifstream stream{file};
    contract::platform::WindowPlacement placement;
    std::string key;
    bool sized = false;
    while (stream >> key) {
        if (key == "size") {
            sized = static_cast<bool>(stream >> placement.size.x >> placement.size.y);
        } else if (key == "position") {
            glm::ivec2 position{0};
            if (stream >> position.x >> position.y) {
                placement.position = position;
            }
        } else if (key == "maximized") {
            placement.maximized = true;
        }
    }
    return sized && isUsable(placement.size) ? std::optional{placement} : std::nullopt;
}

void writeWindowFile(const std::filesystem::path& file, const contract::platform::WindowPlacement& placement) {
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
    std::ofstream stream{file, std::ios::trunc};
    stream << "size " << placement.size.x << ' ' << placement.size.y << '\n';
    if (placement.position) {
        stream << "position " << placement.position->x << ' ' << placement.position->y << '\n';
    }
    if (placement.maximized) {
        stream << "maximized\n";
    }
}

}  // namespace aylo::editor::shell
