-- The Atelier: the engine's 3D demo. A closed painter's studio, hand-painted, with a wooden mannequin hung on its stand
-- in the middle. It comes off its rod, then the player walks it around (W A S D or the arrows) and paints the room
-- with its two brushes: left click the blue one, right click the red one.
--   aylo-editor <this folder>                the scene in the editor, both sides in one window
--   aylo-runtime --server <this folder>      the server, no window
--   aylo-runtime <this folder>               a player, in a window (one per player)

engine.settings.scripts.main = "shared/main"
engine.settings.scripts.server = "server/main"
engine.settings.scripts.client = "client/main"

-- The scene the editor opens; the game loads it too (scripts/shared/main.luau).
engine.settings.editor.scene = "scenes/studio.scene"

engine.settings.network.port = engine.args.port or 4243

-- The same plugins on both sides; a server loads no model and draws nothing.
engine.settings.plugins = { "aylo.Input", "aylo.graphics", "aylo.Shader", "aylo.Mesh", "aylo.Animation", "aylo.Physics", "aylo.Ragdoll", "aylo.Capsule" }

-- Only the mannequin falls, off its stand: heavier than in life, a small wooden figure drops hard.
engine.settings.physics.gravity3D = { 0, -32, 0 }

if engine.isClient then
	-- The interface's pointer says where the cursor is (scripts/client/aim.luau).
	engine.settings.plugins = { "aylo.Input", "aylo.graphics", "aylo.Shader", "aylo.Mesh", "aylo.Animation", "aylo.Physics", "aylo.Ragdoll", "aylo.Capsule", "aylo.Ui" }
	engine.settings.network.host = engine.args.host or "127.0.0.1"

	engine.settings.platform = "glfw"
	engine.settings.renderer = "vulkan"
	engine.settings.window.title = "Atelier"
	engine.settings.window.size = { 1280, 720 }
	engine.settings.vulkan.virtualResolution = { 1280, 720 }
end
