/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** EditorSession
*/

#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "aylo/contract/platform/WindowPlacement.hpp"
#include "editor/Export.hpp"
#include "editor/console/ConsoleLog.hpp"
#include "editor/console/OutputCapture.hpp"
#include "editor/console/ScriptPrompt.hpp"
#include "editor/gui/Toasts.hpp"
#include "editor/play/OnlinePlay.hpp"
#include "editor/process/ClientLauncher.hpp"
#include "editor/project/ProjectPanelState.hpp"
#include "editor/scene/KeptEditor.hpp"
#include "editor/scene/KeptEditorFile.hpp"
#include "editor/server/ServerPanelState.hpp"
#include "editor/server/ServerSupervisor.hpp"
#include "editor/shipping/GameExport.hpp"

namespace aylo::editor {
struct EditorState;

/// @brief What the editor keeps from one App to the next.
///
/// @details The editor lives in an App, and a rebuild (a reload, or Play online switching between standalone and a
/// client) replaces the App, so the EditorState goes with it. What must survive is here: the child server and the
/// detached clients (a rebuild must not kill them), the Console, its capture and its input line's history, what the
/// Server panel remembers, the steps of Play online, and what was being edited (the scene, the actor tabs, the unsaved
/// capsules, the selection, the Scene camera). The program creates one session and gives it to every
/// EditorPlugin it builds (EditorOptions::session); without one, each plugin makes its own.
struct AYLO_EDITOR_API EditorSession {
    /// @param captureOutput Whether the Console shows the program's output (console::OutputCapture).
    explicit EditorSession(bool captureOutput);
    ~EditorSession();
    EditorSession(const EditorSession& other) = delete;
    EditorSession& operator=(const EditorSession& other) = delete;
    EditorSession(EditorSession&& other) = delete;
    EditorSession& operator=(EditorSession&& other) = delete;

    std::shared_ptr<console::ConsoleLog> console;          ///< The program's output; null if it could not be captured.
    std::unique_ptr<console::OutputCapture> capture;       ///< Fills the console; destroyed before it.
    console::ScriptPrompt prompt;                          ///< The Console's input line: runs Luau, with its history.
    std::unique_ptr<server::ServerSupervisor> supervisor;  ///< The server run as a child process (Server panel).
    std::unique_ptr<process::ClientLauncher> clients;      ///< The detached clients; both stop their processes on exit.
    server::ServerPanelState serverPanel;                  ///< What the Server panel remembers between frames.
    play::OnlinePlay online;                               ///< Play online: standalone, or a client of the server.
    std::string reopenScene;  ///< The scene to open again once the editor is standalone again; consumed by the build.
    shipping::Exporter exporter;             ///< Exports the game (File > Export...); set by the program, may be empty.
    shipping::ExportPanelState exportPanel;  ///< What the Export panel remembers.
    project::ProjectPanelState projectPanel;  ///< What the Project settings window remembers.
    gui::Toasts toasts;                       ///< The messages over the panels, which a reload does not take away.
    /// What to do once the game has reloaded with the plugins it needs (panels::addPlugins()); empty: nothing.
    std::function<void(EditorState&)> afterReload;
    /// What was being edited, kept at the end of each frame spent editing; the next App's editor opens it again.
    std::optional<scene::KeptEditor> kept;
    scene::KeptEditorWriter keptWriter;  ///< Writes it for the next run of the editor.
    /// Where the editor's window is, for the window of the next App; none before the first one opened.
    std::optional<contract::platform::WindowPlacement> window;
};

}  // namespace aylo::editor
