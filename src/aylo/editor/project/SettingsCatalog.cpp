/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** SettingsCatalog
*/

#include "SettingsCatalog.hpp"

#include <algorithm>
#include <array>
#include <span>
#include <string_view>
#include <utility>

namespace aylo::editor::project {
namespace {
constexpr std::array kSettings{
    SettingInfo{.path = "editor.scene",
                .page = SettingsPage::kGame,
                .label = "First scene",
                .kind = SettingKind::kScene,
                .fallback = "\"\"",
                .help = "The scene the editor opens the first time. The game loads its own: scripts/main.luau"},
    SettingInfo{.path = "graphics.clearColor",
                .page = SettingsPage::kGame,
                .label = "Background",
                .kind = SettingKind::kColor,
                .fallback = "{ 0, 0, 0 }",
                .help = "The color each picture starts from, where nothing is drawn",
                .plugin = "aylo.graphics"},
    SettingInfo{.path = "window.title",
                .page = SettingsPage::kWindow,
                .label = "Title",
                .kind = SettingKind::kText,
                .fallback = "\"AYLO\"",
                .help = "The title of the game's window"},
    SettingInfo{.path = "window.size",
                .page = SettingsPage::kWindow,
                .label = "Size",
                .kind = SettingKind::kNumbers,
                .fallback = "{ 1280, 720 }",
                .help = "The width and the height of the window when the game starts",
                .least = 1,
                .most = 16384},
    SettingInfo{.path = "window.resizable",
                .page = SettingsPage::kWindow,
                .label = "Resizable",
                .kind = SettingKind::kSwitch,
                .fallback = "true",
                .help = "Whether the player can change the size of the window"},
    SettingInfo{.path = "window.fullscreen",
                .page = SettingsPage::kWindow,
                .label = "Full screen",
                .kind = SettingKind::kSwitch,
                .fallback = "false",
                .help = "Whether the game starts on the whole screen. The editor stays in its window"},
    SettingInfo{.path = "window.captureCursor",
                .page = SettingsPage::kWindow,
                .label = "Capture the cursor",
                .kind = SettingKind::kSwitch,
                .fallback = "false",
                .help = "Whether the mouse is the game's from the start, to look around in the first person"},
    SettingInfo{.path = "network.port",
                .page = SettingsPage::kNetwork,
                .label = "Port",
                .kind = SettingKind::kInteger,
                .fallback = "4242",
                .help = "The port the server listens on, and the players join",
                .least = 1,
                .most = 65535},
    SettingInfo{.path = "network.host",
                .page = SettingsPage::kNetwork,
                .label = "Server",
                .kind = SettingKind::kText,
                .fallback = "\"127.0.0.1\"",
                .help = "The address of the server a player joins",
                .isRequired = true},
    SettingInfo{.path = "network.autoConnect",
                .page = SettingsPage::kNetwork,
                .label = "Join at start",
                .kind = SettingKind::kSwitch,
                .fallback = "true",
                .help = "Off: a player joins when a script calls engine.net.connect, from a menu for example"},
    SettingInfo{.path = "physics.gravity3D",
                .page = SettingsPage::kPhysics,
                .label = "Gravity in 3D",
                .kind = SettingKind::kNumbers,
                .fallback = "{ 0, -9.81, 0 }",
                .help = "In metres per second squared, Y up",
                .plugin = "aylo.Physics"},
    SettingInfo{.path = "physics.gravity",
                .page = SettingsPage::kPhysics,
                .label = "Gravity in 2D",
                .kind = SettingKind::kNumbers,
                .fallback = "{ 0, 0 }",
                .help = "In world units per second squared, Y down",
                .plugin = "aylo.Physics"},
    SettingInfo{.path = "physicsDebug.enabled",
                .page = SettingsPage::kPhysics,
                .label = "Outline the colliders",
                .kind = SettingKind::kSwitch,
                .fallback = "true",
                .help = "Whether the game starts with its colliders outlined; F3 shows and hides them",
                .plugin = "aylo.PhysicsDebug"},
    SettingInfo{.path = "physicsDebug.drawAll",
                .page = SettingsPage::kPhysics,
                .label = "Outline all of them",
                .kind = SettingKind::kSwitch,
                .fallback = "false",
                .help = "Not only those of the entities that ask for it",
                .plugin = "aylo.PhysicsDebug"},
    SettingInfo{.path = "audio.volume.master",
                .page = SettingsPage::kAudio,
                .label = "Volume",
                .kind = SettingKind::kNumber,
                .fallback = "1",
                .help = "Of everything, when the game starts",
                .most = 1,
                .plugin = "aylo.audio"},
    SettingInfo{.path = "audio.volume.music",
                .page = SettingsPage::kAudio,
                .label = "Music",
                .kind = SettingKind::kNumber,
                .fallback = "1",
                .help = "The volume of the music",
                .most = 1,
                .plugin = "aylo.audio"},
    SettingInfo{.path = "audio.volume.effects",
                .page = SettingsPage::kAudio,
                .label = "Effects",
                .kind = SettingKind::kNumber,
                .fallback = "1",
                .help = "The volume of the other sounds",
                .most = 1,
                .plugin = "aylo.audio"},
    SettingInfo{.path = "audio.maxVoices",
                .page = SettingsPage::kAudio,
                .label = "Sounds at once",
                .kind = SettingKind::kInteger,
                .fallback = "64",
                .help = "How many sounds play together before the oldest stops",
                .least = 1,
                .most = 1024,
                .plugin = "aylo.audio"},
    SettingInfo{.path = "editor.textEditor",
                .page = SettingsPage::kEditor,
                .label = "Text editor",
                .kind = SettingKind::kTextEditor,
                .fallback = "\"\"",
                .help = "What opens the scripts and the other texts of the game"},
};

constexpr auto kPlugins = std::to_array<std::pair<std::string_view, std::string_view>>({
    {"aylo.Animation", "Plays the animations of the models, and the animation graphs"},
    {"aylo.audio", "Sounds, music and who hears them"},
    {"aylo.Capsule", "Scenes, actors and capsules"},
    {"aylo.graphics", "The window and the renderer, the cameras, the lights and the textures"},
    {"aylo.Http", "HTTPS requests, from the server, to the hosts the game names"},
    {"aylo.Input", "The keyboard, the mouse and the gamepads"},
    {"aylo.Json", "Reads and writes JSON in the scripts"},
    {"aylo.Mesh", "3D models and their materials"},
    {"aylo.Particle", "Particle effects"},
    {"aylo.Persistence", "Saves: what the game keeps from one run to the next"},
    {"aylo.Physics", "2D and 3D physics: bodies, colliders, characters"},
    {"aylo.PhysicsDebug", "Outlines the colliders and the velocities in the game"},
    {"aylo.Ragdoll", "Lets the physics move the bones of a character"},
    {"aylo.Shader", "Shaders and materials"},
    {"aylo.Shape", "2D shapes, filled or outlined"},
    {"aylo.Sprite", "Atlases and 2D animations"},
    {"aylo.SpriteDraw", "Draws the images and the sprites"},
    {"aylo.Text", "Text, drawn with the fonts of the game"},
    {"aylo.Tilemap", "Maps made with Tiled, and parallax backgrounds"},
    {"aylo.Ui", "The interface: buttons, sliders, text fields, layout"},
});

/// The plugin of each game, and the editor's own.
constexpr std::array<std::string_view, 2> kImplicit{"aylo.Transform", "aylo.Editor"};
}  // namespace

std::string_view nameOf(SettingsPage page) noexcept {
    switch (page) {
        case SettingsPage::kPlugins:
            return "Plugins";
        case SettingsPage::kGame:
            return "Game";
        case SettingsPage::kWindow:
            return "Window";
        case SettingsPage::kNetwork:
            return "Network";
        case SettingsPage::kPhysics:
            return "Physics";
        case SettingsPage::kAudio:
            return "Audio";
        case SettingsPage::kEditor:
            return "Editor";
    }
    return "";
}

std::span<const SettingInfo> getSettings() noexcept { return kSettings; }

std::string_view describePlugin(std::string_view name) noexcept {
    const std::span<const std::pair<std::string_view, std::string_view>> plugins{kPlugins};
    const auto found = std::ranges::find(plugins, name, &std::pair<std::string_view, std::string_view>::first);
    return found == plugins.end() ? std::string_view{} : found->second;
}

bool isImplicitPlugin(std::string_view name) noexcept {
    const std::span<const std::string_view> implicit{kImplicit};
    return std::ranges::find(implicit, name) != implicit.end();
}

}  // namespace aylo::editor::project
