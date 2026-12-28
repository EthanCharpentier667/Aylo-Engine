/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Arguments
*/

#include "Arguments.hpp"

#include <span>
#include <string>
#include <vector>

#ifdef _WIN32
#include <filesystem>
#include <memory>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
// After windows.h, which it needs.
#include <shellapi.h>
#endif

namespace aylo::core::system {

std::vector<std::string> getArguments(std::span<char* const> argv) {
#ifdef _WIN32
    int count = 0;
    const std::unique_ptr<LPWSTR[], decltype(&LocalFree)> wide{CommandLineToArgvW(GetCommandLineW(), &count),
                                                               &LocalFree};
    if (wide) {
        std::vector<std::string> arguments;
        for (int index = 1; index < count; ++index) {
            const std::u8string text = std::filesystem::path{wide[index]}.u8string();
            arguments.emplace_back(text.begin(), text.end());
        }
        return arguments;
    }
#endif
    if (argv.empty()) {
        return {};  // some systems start a program with no name
    }
    return {argv.begin() + 1, argv.end()};
}

}  // namespace aylo::core::system
