-- Star Catcher: the game the manual's Quickstart builds, step by step (manual/pages/quickstart.md).
-- Every player steers a ship around the screen and catches the stars the server scatters; each star is a point.
--   aylo-runtime --server <this folder>      the server, no window
--   aylo-runtime <this folder>               a player, in a window (one per player)
--   aylo-editor <this folder>                both sides in one window, to edit the scene and play

engine.settings.scripts.main = "shared/main"
engine.settings.scripts.server = "server/main"
engine.settings.scripts.client = "client/main"

engine.settings.network.port = engine.args.port or 4242

-- The scene the editor opens.
engine.settings.editor.scene = "scenes/main.scene"

-- The same plugins on both sides: the capsule files name their components, and every side reads every capsule file.
engine.settings.plugins = { "aylo.Capsule", "aylo.Input", "aylo.graphics", "aylo.Shape", "aylo.Text", "aylo.audio" }

if engine.isClient then
	engine.settings.network.host = engine.args.host or "127.0.0.1"

	engine.settings.platform = "glfw"
	engine.settings.renderer = "vulkan"
	engine.settings.window.title = "Star Catcher"
	engine.settings.window.size = { 800, 600 }
	engine.settings.vulkan.virtualResolution = { 800, 600 }

	engine.settings.audio.backend = "miniaudio"
end
