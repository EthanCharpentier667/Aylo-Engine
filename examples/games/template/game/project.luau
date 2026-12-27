-- Your game: its window, the plugins it uses, its network. This file runs before anything else.
-- Run it with the programs of the engine, `<game>` being this folder:
--   editor/aylo-editor <game>                 the editor: build the scene, press Play
--   runtime/aylo-runtime --standalone <game>  the game in one window, with no network
--   runtime/aylo-runtime --server <game>      the server, no window
--   runtime/aylo-runtime <game>               a player, who joins the server
--   runtime/aylo-runtime <game> --headless    a player without a window, to test the network

-- The scene the editor opens; the game loads it too (scripts/main.luau).
engine.settings.editor.scene = "scenes/main.scene"

-- The scripts run from `scripts/main.luau`. For a game with a server and a client side, name an entry per side:
--   engine.settings.scripts.server = "server/main"   engine.settings.scripts.client = "client/main"

-- What the scenes can hold: every object of the editor's Create menu needs one of these. Both sides read the scene
-- files, so both list the same ones; a server draws and plays nothing. Remove those you do not use: they are not
-- shipped then.
engine.settings.plugins = {
	"aylo.Capsule",
	"aylo.Input",
	"aylo.graphics",
	"aylo.Mesh",
	"aylo.Animation",
	"aylo.Physics",
	"aylo.Shape",
	"aylo.Sprite",
	"aylo.SpriteDraw",
	"aylo.Text",
	"aylo.Ui",
	"aylo.Particle",
	"aylo.audio",
}

engine.settings.network.port = engine.args.port or 4242

if engine.isClient then
	engine.settings.network.host = engine.args.host or "127.0.0.1"

	if engine.args.headless then
		-- No window, nothing drawn, nothing heard. The plugins stay: a client declares what its server declares.
		engine.settings.platform = "null"
		engine.settings.renderer = "null"
		engine.settings.audio.backend = "null"
	else
		engine.settings.platform = "glfw"
		engine.settings.renderer = "vulkan"
		engine.settings.audio.backend = "miniaudio"
		engine.settings.window.title = "My game"
		engine.settings.window.size = { 1280, 720 }
	end
end
