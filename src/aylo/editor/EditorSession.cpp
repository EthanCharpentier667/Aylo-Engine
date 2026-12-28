/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** EditorSession
*/

#include "EditorSession.hpp"

#include <exception>
#include <iostream>
#include <memory>

#include "editor/console/ConsoleLog.hpp"
#include "editor/console/OutputCapture.hpp"
#include "editor/process/ClientLauncher.hpp"
#include "editor/server/ServerSupervisor.hpp"

namespace aylo::editor {

EditorSession::EditorSession(const bool captureOutput) {
    if (captureOutput) {
        try {
            console = std::make_shared<console::ConsoleLog>();
            capture = std::make_unique<console::OutputCapture>(console);
        } catch (const std::exception& error) {
            console.reset();
            std::cerr << "[editor] warning: the Console shows nothing: " << error.what() << '\n';
        }
    }
    // The server and the clients write to the Console too; they are stopped when the session goes (see the members).
    supervisor = std::make_unique<server::ServerSupervisor>(console);
    clients = std::make_unique<process::ClientLauncher>(console);
}

EditorSession::~EditorSession() {
    try {
        if (kept) {
            keptWriter.flush(*kept);  // what changed since the last write, less than a second ago
        }
    } catch (const std::exception& error) {
        std::cerr << "[editor] warning: what was open is not kept: " << error.what() << '\n';
    }
}

}  // namespace aylo::editor
