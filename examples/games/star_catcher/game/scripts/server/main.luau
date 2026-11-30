-- The server's gameplay: a ship for each player, moved by their keys, and stars to catch.

local SCREEN = { x = 800, y = 600 }
local SHIP_SPEED = 250 -- world units per second
local SHIP_RADIUS = 16
local STAR_RADIUS = 10
local MAX_STARS = 5
local STAR_DELAY = 1.5 -- seconds between two stars

-- A ship for each player who connects, in the middle of the screen.
engine.ecs.system("game.SpawnPlayers", {
	phase = "Update",
	query = {},
	run = function(ctx)
		for joined in ctx.events.read("net.ClientConnected") do
			local ship = engine.capsule.spawn(ctx, "actors/ship.actor", {
				["game.Player"] = { position = { x = SCREEN.x / 2, y = SCREEN.y / 2 } },
			})
			ctx.commands:add(ship, "net.Owner", { client = joined.client })
			ctx.commands:add(ship, "net.PlayerInput", {})
			print(`player {joined.client} joined`)
		end
	end,
})

-- The ship of a player who leaves goes with them.
engine.ecs.system("game.RemovePlayers", {
	phase = "Update",
	query = { read = { "net.Owner" }, with = { "game.Player" } },
	run = function(ctx)
		local left = {}
		for gone in ctx.events.read("net.ClientDisconnected") do
			left[gone.client] = true
		end
		for ship, owner in ctx.query do
			if left[owner.client] then
				ctx.commands:despawn(ship)
			end
		end
	end,
})

-- The ships of this tick, for game.CatchStars (step 5).
local ships = {}

-- Each ship moves where its player steers it, and stays on the screen.
engine.ecs.system("game.MovePlayers", {
	phase = "FixedUpdate",
	query = { write = { "game.Player" }, with = { "net.PlayerInput" } },
	after = { "net.applyInputs" },
	run = function(ctx)
		table.clear(ships)
		for ship, player in ctx.query do
			local move = engine.input.read(ctx, ship, "move").vector
			local step = SHIP_SPEED * ctx.time.fixedDelta
			player.position = {
				-- Up is +1 in the input, and Y goes down on the screen.
				x = math.clamp(player.position.x + move.x * step, SHIP_RADIUS, SCREEN.x - SHIP_RADIUS),
				y = math.clamp(player.position.y - move.y * step, SHIP_RADIUS, SCREEN.y - SHIP_RADIUS),
			}
			table.insert(ships, ship)
		end
	end,
})

local untilNextStar = STAR_DELAY

-- A new star every STAR_DELAY seconds, somewhere on the screen, while there are fewer than MAX_STARS.
engine.ecs.system("game.SpawnStars", {
	phase = "FixedUpdate",
	query = { with = { "game.Star" } },
	run = function(ctx)
		untilNextStar -= ctx.time.fixedDelta
		if untilNextStar > 0 then
			return
		end
		untilNextStar = STAR_DELAY
		local count = 0
		for _ in ctx.query do
			count += 1
		end
		if count < MAX_STARS then
			local position = { x = math.random(40, SCREEN.x - 40), y = math.random(80, SCREEN.y - 40) }
			engine.capsule.spawn(ctx, "actors/star.actor", { ["game.Star"] = { position = position } })
		end
	end,
})

-- A ship that touches a star catches it: the star goes, and its player scores a point.
engine.ecs.system("game.CatchStars", {
	phase = "FixedUpdate",
	query = { read = { "game.Star" } },
	after = { "game.MovePlayers" },
	run = function(ctx)
		for star, starData in ctx.query do
			for _, ship in ships do
				local player = ctx:get(ship, "game.Player")
				local dx = player.position.x - starData.position.x
				local dy = player.position.y - starData.position.y
				if dx * dx + dy * dy < (SHIP_RADIUS + STAR_RADIUS) ^ 2 then
					player.score += 1
					ctx.commands:despawn(star)
					break -- one ship per star
				end
			end
		end
	end,
})
