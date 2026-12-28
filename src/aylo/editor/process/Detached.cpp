/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Detached
*/

#include "Detached.hpp"

#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <filesystem>

#include "editor/process/CommandLine.hpp"
#else
#include <algorithm>
#include <chrono>
#include <iterator>

#include "editor/process/ChildProcess.hpp"
#endif

namespace aylo::editor::process {

#ifdef _WIN32

bool launchDetached(const Command& command) {
    std::wstring line = std::filesystem::path{std::u8string{u8"\""} + command.program.u8string() + u8"\""}.wstring();
    for (const std::string& argument : command.args) {
        const std::string quoted = ' ' + quoteForWindows(argument);
        line += std::filesystem::path{std::u8string{quoted.begin(), quoted.end()}}.wstring();
    }
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION info{};
    // No console: a `.cmd` would show one for as long as it runs.
    if (CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | CREATE_NEW_PROCESS_GROUP,
                       nullptr, nullptr, &startup, &info) == 0) {
        return false;
    }
    CloseHandle(info.hThread);
    CloseHandle(info.hProcess);
    return true;
}

#else

bool launchDetached(const Command& command) {
    // The shell gives the program to the system and ends at once: nobody has to wait for the program. The words are the
    // shell's arguments, never its text, so none is read as a command.
    ProcessSpec spec{.program = "/bin/sh", .args = {"-c", R"("$@" </dev/null >/dev/null 2>&1 &)", "sh"}};
    spec.args.push_back(command.program.string());
    std::ranges::copy(command.args, std::back_inserter(spec.args));
    auto shell = ChildProcess::spawn(spec);
    return shell && shell->waitFor(std::chrono::seconds{2}) && shell->exitCode() == 0;
}

#endif

}  // namespace aylo::editor::process
