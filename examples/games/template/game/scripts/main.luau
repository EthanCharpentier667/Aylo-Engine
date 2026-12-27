-- The entry of the game (`scripts/main.luau`, the default of `scripts.main`): the server and every client run it, and
-- it can `require` other files. A bigger game gives each side its own entry (see templates/star_catcher).

-- Loads the scene, on both sides: the server spawns the nodes it owns, each client those it shows.
engine.ecs.system("game.LoadScene", {
	phase = "Startup",
	side = "both",
	run = function(ctx)
		engine.capsule.load(ctx, "scenes/main.scene")
	end,
})

-- Says on the server's output when a player joins or leaves.
engine.ecs.system("game.LogPlayers", {
	phase = "Update",
	side = "server",
	query = {},
	events = { read = { "net.ClientConnected", "net.ClientDisconnected" } },
	run = function(ctx)
		for joined in ctx.events.read("net.ClientConnected") do
			print("client connected: " .. tostring(joined.client))
		end
		for left in ctx.events.read("net.ClientDisconnected") do
			print("client disconnected: " .. tostring(left.client))
		end
	end,
})
