-- The mannequins the server sends, on this client: each where the server says, and what the scene needs to know of them.
-- What a mannequin looks like is in actors/mannequin.actor.
local rules = require("@scripts/shared/rules")
local latest = require("@scripts/client/latest")
local quat = engine.math.quat

local painters = {}

-- Every frame: the body where the server says. What it plays, its animator takes from the server's.
engine.ecs.system("atelier.MovePainters", {
	phase = "Update",
	side = "client",
	query = { read = { "atelier.Painter" }, write = { "aylo.Transform3D" } },
	run = function(ctx)
		for painter, data, transform in ctx.query do
			data = latest.of(painter, data)
			transform.position = rules.vec(data.position)
			transform.rotation = quat.fromEuler(0, data.yaw, 0)
		end
	end,
})

local mine = nil
local falling = nil

-- What this player's mannequin is doing: { position, phase, phaseTime }; nil until the server sent it.
function painters.mine()
	return mine
end

-- The time in the clip of the exit of the mannequin that comes off the stand; nil out of it.
function painters.falling(): number?
	return falling
end

engine.ecs.system("atelier.WatchPainters", {
	phase = "Update",
	side = "client",
	query = { read = { "atelier.Painter", "net.Owner" } },
	after = { "atelier.MovePainters" },
	run = function(ctx)
		local me = engine.net.localClient(ctx)
		mine, falling = nil, nil
		local alive = {}
		for painter, data, owner in ctx.query do
			alive[painter.bits] = true
			data = latest.of(painter, data)
			if me.connected and owner.client == me.client then
				mine = { position = rules.vec(data.position), phase = data.phase, phaseTime = data.phaseTime }
			end
			if data.phase == rules.awakening then
				falling = data.phaseTime
			end
		end
		latest.keep(alive)
	end,
})

return painters
