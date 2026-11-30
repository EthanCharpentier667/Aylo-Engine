-- What a player sees and hears: the ships and the stars where the server says they are, the score, and a sound for
-- each star caught.

local pickup = engine.assets.sound("sounds/pickup.mp3")

-- The ships follow the positions the server sends.
engine.ecs.system("game.FollowPlayers", {
	phase = "Update",
	side = "client",
	query = { read = { "game.Player" }, write = { "aylo.Transform2D" } },
	run = function(ctx)
		for _, player, transform in ctx.query do
			transform.position = player.position
		end
	end,
})

-- So do the stars.
engine.ecs.system("game.FollowStars", {
	phase = "Update",
	side = "client",
	query = { read = { "game.Star" }, write = { "aylo.Transform2D" } },
	after = { "game.FollowPlayers" }, -- both write transforms: say which goes first
	before = { "game.Spin.onUpdate" }, -- the Behaviour turns the stars: it writes their transform too
	run = function(ctx)
		for _, star, transform in ctx.query do
			transform.position = star.position
		end
	end,
})

-- This player's score, read by game.ShowScore.
local myScore = 0

-- Finds this player's ship, and plays the sound when its score goes up.
engine.ecs.system("game.TrackScore", {
	phase = "Update",
	side = "client",
	query = { read = { "game.Player", "net.Owner" } },
	run = function(ctx)
		local me = engine.net.localClient(ctx)
		for _, player, owner in ctx.query do
			if me.connected and owner.client == me.client then
				if player.score > myScore then
					engine.audio.play(ctx, pickup)
				end
				myScore = player.score
			end
		end
	end,
})

-- Writes the score in the corner of the screen.
engine.ecs.system("game.ShowScore", {
	phase = "Update",
	side = "client",
	query = { write = { "aylo.TextRenderer" }, with = { "game.ScoreText" } },
	after = { "game.TrackScore" },
	run = function(ctx)
		for _, text in ctx.query do
			text.text = `Stars: {myScore}`
		end
	end,
})
