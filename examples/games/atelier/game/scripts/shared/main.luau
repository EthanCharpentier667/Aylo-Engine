-- What both sides declare alike: the scene, the replicated components and the input actions.

-- The studio (assets/scenes/studio.scene): the room, what lies in it, the plants, the lights and the camera. Each side
-- spawns its part of it: the server the boxes a ragdoll falls on, the clients what is drawn.
engine.ecs.system("atelier.LoadScene", {
	phase = "Startup",
	side = "both",
	run = function(ctx)
		engine.capsule.load(ctx, "scenes/studio.scene")
	end,
})

-- The mannequin a player plays (actors/mannequin.actor). The server writes it, every client draws it.
engine.ecs.component("atelier.Painter", {
	fields = {
		position = "vec3", -- its feet, on the floor
		yaw = "f32", -- radians, 0 facing +Z
		phase = "u32", -- rules.onStand, rules.awakening, rules.pickingUp or rules.free
		phaseTime = "f32", -- seconds since the phase began
		walking = "bool",
		action = "u32", -- what it does with its brushes: rules.none, rules.drawStrike, rules.strike or rules.sheathe
		side = "u32", -- with which: rules.left (the blue brush), rules.right (the red one) or rules.both
		actionTime = "f32", -- seconds since the action began
		actions = "u32", -- how many actions so far: a client sees a new one when it goes up
		blueOut = "bool", -- the blue brush in its left hand, or on its back
		redOut = "bool", -- the red brush in its right hand, or on its back
		brush = "u32", -- the brush that paints: rules.away, rules.near (held up to the surface) or rules.touching (it)
		tip = "vec3", -- where its bristles are, when near or touching
	},
	replication = "everyChange",
})

-- A brush of a mannequin (a node of actors/mannequin.actor), which client/brushes.luau puts in its hand or on its back.
engine.ecs.component("atelier.Brush", { fields = {
	side = "u32", -- rules.left (the blue brush) or rules.right (the red one)
} })

-- What only the server keeps about a mannequin: the last action it handed to the animator, and the time since its last
-- strike.
engine.ecs.component("atelier.PainterState", {
	fields = { played = "u32", idle = "f32" },
	presence = "serverOnly",
})

-- A splat of paint a strike left, on the floor or on a wall. It never moves: sent once.
engine.ecs.component("atelier.Splat", {
	fields = {
		position = "vec3",
		normal = "vec3", -- out of the surface
		spin = "f32", -- radians, around the normal
		size = "f32",
		colour = "u32", -- rules.left (blue) or rules.right (red)
		variant = "u32", -- which of the splat models, 0 to 2
	},
	replication = "spawnOnly",
})

-- A length of a stroke of paint, on a surface (shared/surfaces.luau) or in the air: the server sends one each time a
-- brush has gone a little further, starting where the last one ended (shaders/stroke.glsl draws it).
engine.ecs.component("atelier.Stroke", {
	fields = {
		surface = "u32",
		start = "vec3", -- where it starts
		middle = "vec2", -- the point its curve is pulled to, and its end: from its start, along the surface's axes
		finish = "vec2",
		run = "vec2", -- metres from the start of the stroke, at each end
		width = "vec2", -- its width at each end, metres
		paint = "vec2", -- how much paint the brush has at each end, 0 to 1
		seed = "f32", -- a number of its own for each stroke
		lift = "f32", -- metres off the surface: a later stroke lies over an earlier one
		colour = "u32", -- rules.left (blue) or rules.right (red)
	},
	replication = "spawnOnly",
})
-- On a length in the air that runs down, after it held for a while. On its own, so that a stroke that falls does not send
-- its lengths again.
engine.ecs.component("atelier.Falls", { fields = {}, replication = "spawnOnly" })

-- What the player points at, sent by its client every frame: a surface and a point on it.
engine.net.packet("atelier.Aim", {
	direction = "toServer",
	channel = "unreliable",
	fields = {
		{ name = "surface", type = "u8" },
		{ name = "x", type = "f32" },
		{ name = "y", type = "f32" },
		{ name = "z", type = "f32" },
	},
})

-- The keys a client sends and the server reads.
engine.input.action("move", "vector2", {
	bind = {
		{ up = "W", down = "S", left = "A", right = "D" },
		{ up = "Up", down = "Down", left = "Left", right = "Right" },
	},
})
engine.input.action("strikeLeft", "button", { bind = { "MouseLeft" } })
engine.input.action("strikeRight", "button", { bind = { "MouseRight" } })
