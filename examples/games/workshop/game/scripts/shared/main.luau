-- What both sides declare alike: the scene, the components its files name, what is replicated and the input actions.
local level = require("@scripts/shared/level")

-- The workshop (assets/scenes/workshop.scene). Each side spawns its part of it: both the level, which is drawn and
-- walked on; the server what moves; the clients the lights, the plants and the camera.
engine.ecs.system("workshop.LoadScene", {
	phase = "Startup",
	side = "both",
	run = function(ctx)
		level.loaded(engine.capsule.load(ctx, "scenes/workshop.scene"))
	end,
})

-- Where a body is. On what the physics or a player moves: the server writes it from the body's aylo.Transform3D
-- (server/bodies.luau), each client writes it to its own (client/bodies.luau). A body at rest is not sent again. Its
-- rotation is all zeros until the server wrote it once.
engine.ecs.component("workshop.Body", {
	fields = { position = "vec3", rotation = "vec4" },
	replication = "everyChange",
	interpolate = true,
})

-- A mannequin (actors/player.actor), on the server: what its player asked for and how it moves.
engine.ecs.component("workshop.Player", {
	fields = {
		yaw = "f32", -- radians, 0 facing +Z
		fall = "f32", -- metres per second, up
		grounded = "bool",
		air = "f32", -- seconds since it left the ground; 0 on it
		throwing = "f32", -- seconds until the ball leaves its hand; 0 when it holds none
	},
	presence = "serverOnly",
})

-- A ball of paint (props/ball.actor). Its colour never changes: sent once.
engine.ecs.component("workshop.Ball", { fields = { colour = "u32" }, replication = "spawnOnly" })
-- What only the server knows of it: whether it still has its paint, and when it goes.
engine.ecs.component("workshop.BallState", {
	fields = { dry = "bool", age = "f32" },
	presence = "serverOnly",
})

-- A splat of paint a ball left on the level. It never moves: sent once.
engine.ecs.component("workshop.Splat", {
	fields = {
		position = "vec3",
		normal = "vec3", -- out of the surface
		spin = "f32", -- radians, around the normal
		size = "f32",
		colour = "u32",
		variant = "u32", -- which of the splat models, 0 to 2
	},
	replication = "spawnOnly",
})

-- On what a ball leaves its paint: what never moves.
engine.ecs.component("workshop.Paintable", { fields = {} })

-- A place that knows what is in it, on a collider that is a sensor (server/zones.luau).
engine.ecs.component("workshop.Zone", { fields = { inside = { "entity" } }, presence = "serverOnly" })

-- The keys a client sends and the server reads.
engine.input.action("move", "vector2", {
	bind = {
		{ up = "W", down = "S", left = "A", right = "D" },
		{ up = "Up", down = "Down", left = "Left", right = "Right" },
	},
})
engine.input.action("jump", "button", { bind = { "Space" } })
engine.input.action("throw", "button", { bind = { "MouseLeft", "F" } })
engine.input.action("reset", "button", { bind = { "R" } })
