-- What both sides declare alike: the replicated components, the input actions, and the scene they both load.

-- A player's ship: where it is and how many stars it caught. The server writes it, every client gets it.
engine.ecs.component("game.Player", {
	fields = { position = "vec2", score = "u32" },
	replication = "everyChange",
})

-- A star to catch. It never moves, so it is sent once, when it appears.
engine.ecs.component("game.Star", {
	fields = { position = "vec2" },
	replication = "spawnOnly",
})

-- The text that shows this player's score (a node of scenes/main.scene).
engine.ecs.component("game.ScoreText", { fields = {}, presence = "clientOnly" })

-- The keys a client sends and the server reads.
engine.input.action("move", "vector2", {
	bind = {
		{ up = "W", down = "S", left = "A", right = "D" },
		{ up = "Up", down = "Down", left = "Left", right = "Right" },
	},
})

-- Startup, on both sides: the scene (assets/scenes/main.scene).
engine.ecs.system("game.LoadScene", {
	phase = "Startup",
	side = "both",
	run = function(ctx)
		engine.capsule.load(ctx, "scenes/main.scene")
	end,
})
