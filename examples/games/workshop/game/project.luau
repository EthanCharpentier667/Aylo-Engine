-- The Workshop: the engine's 3D physics demo, more a place to play in than a game. The Atelier's wooden mannequin walks
-- through a workshop where everything falls, swings or slides: crates, dominoes, a rope bridge, a lift, a gate that opens
-- while something stands on its plate, lamps on their cords, and balls of paint to throw at it all.
--   aylo-editor <this folder>                  the scene in the editor, both sides in one window
--   aylo-runtime --standalone <this folder>    alone, in one program
--   aylo-runtime --server <this folder>        the server, no window
--   aylo-runtime <this folder>                 a player, in a window (one per player)

engine.settings.scripts.main = "shared/main"
engine.settings.scripts.server = "server/main"
engine.settings.scripts.client = "client/main"

-- The scene the editor opens; the game loads it too (scripts/shared/main.luau).
engine.settings.editor.scene = "scenes/workshop.scene"

engine.settings.network.port = engine.args.port or 4244

-- The same plugins on both sides; a server loads no model to draw, only the level's solid one.
engine.settings.plugins = { "aylo.Input", "aylo.graphics", "aylo.Shader", "aylo.Mesh", "aylo.Animation", "aylo.Physics", "aylo.Capsule" }

if engine.isClient then
	-- F3 draws the colliders, the speeds and the joints.
	engine.settings.plugins = { "aylo.Input", "aylo.graphics", "aylo.Shader", "aylo.Mesh", "aylo.Animation", "aylo.Physics", "aylo.PhysicsDebug", "aylo.Capsule" }
	engine.settings.physicsDebug.enabled = false
	engine.settings.physicsDebug.drawAll = true
	engine.settings.network.host = engine.args.host or "127.0.0.1"

	engine.settings.platform = "glfw"
	engine.settings.renderer = "vulkan"
	engine.settings.window.title = "Workshop"
	engine.settings.window.size = { 1280, 720 }
	engine.settings.vulkan.virtualResolution = { 1280, 720 }
end
