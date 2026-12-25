-- The server: everything that happens. The physics step here; the clients show the result.
require("@scripts/server/players")
require("@scripts/server/walk")
require("@scripts/server/throw")
require("@scripts/server/zones")
require("@scripts/server/bodies")
local level = require("@scripts/shared/level")

-- R puts every crate, domino and plank back: the scene is spawned again from its file.
engine.ecs.system("workshop.Reset", {
	phase = "FixedUpdate",
	query = { with = { "net.PlayerInput" } },
	after = { "net.applyInputs" },
	run = function(ctx)
		for player in ctx.query do
			if engine.input.read(ctx, player, "reset").pressed then
				engine.capsule.reload(ctx, level.root())
				return
			end
		end
	end,
})
