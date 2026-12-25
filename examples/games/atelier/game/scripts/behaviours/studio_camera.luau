-- The camera of the scene. Through the cutscene it takes a few slow shots, keyed to the clips: wide on the stand,
-- closing in gently while the mannequin wakes; down with it as it gets off the stand, with a shake when it lands; one shot,
-- nearer, while it looks at itself; then it watches it take its brushes and ends behind it, where it follows this player's
-- mannequin from behind and above, staying inside the room.
local rules = require("@scripts/shared/rules")
local painters = require("@scripts/client/painters")
local quat = engine.math.quat

local StudioCamera = engine.behaviour("atelier.StudioCamera", {
	fields = {
		offset = "vec3", -- where it follows from: metres from the mannequin's feet, in the room's axes
		lookHeight = "f32", -- what it looks at: metres over the mannequin's feet
		smoothing = "f32", -- how fast it follows: higher is tighter
	},
	defaults = { offset = { x = 0, y = 1.9, z = 3 }, lookHeight = 1, smoothing = 4 },
	side = "client",
	after = { "atelier.WatchPainters" },
})

-- The shots of the cutscene: at a time (seconds from the start of OnStand), where the camera is and what it looks at,
-- in the axes of the stand (at the origin, the mannequin facing +Z, its brushes ahead to its left). Between them the
-- camera glides along one smooth curve, at the speed the times give, without stopping at each.
local o, exit = rules.onStandTime, rules.awaken
local shots = {
	{ 0.0, vector.create(2.2, 1.9, 3.6), vector.create(0, 1.15, 0) }, -- the room, the mannequin hung in it
	{ o + 80 / 24, vector.create(1.3, 1.5, 2.4), vector.create(0, 1.15, 0) }, -- closing in, slowly, as it wakes
	{ o + exit.off, vector.create(1.4, 1.15, 2.7), vector.create(0, 0.75, 0.6) }, -- it goes over with the stand
	{ o + exit.down, vector.create(1.3, 0.95, 2.75), vector.create(0, 0.45, 1.1) }, -- down on all fours
	{ o + exit.standing, vector.create(1.2, 1.3, 2.8), vector.create(-0.12, 1.0, 1.22) }, -- on its feet
	{ o + exit.looking, vector.create(0.7, 1.45, 2.7), vector.create(-0.12, 1.25, 1.22) }, -- it looks at itself
	{ o + exit.length, vector.create(0.8, 1.45, 2.75), vector.create(0, 1.05, 1.1) },
	{ o + exit.length + 1.9, vector.create(1.9, 1.25, 2.7), vector.create(0.3, 0.5, 0.8) }, -- it takes its brushes
	-- behind it, where the player takes it
	{ o + exit.length + rules.pickUpTime, vector.create(0.35, 1.9, 4.03), vector.create(0.35, 1.0, 1.03) },
}

-- How fast the path goes through each shot: from the one before to the one after it, still at the ends.
local speeds = {}
for i, shot in shots do
	if i == 1 or i == #shots then
		speeds[i] = { vector.create(0, 0, 0), vector.create(0, 0, 0) }
	else
		local before, after = shots[i - 1], shots[i + 1]
		local span = after[1] - before[1]
		speeds[i] = { (after[2] - before[2]) / span, (after[3] - before[3]) / span }
	end
end

-- Where the cutscene's camera is at a time, and what it looks at.
local function shotAt(time: number): (vector, vector)
	if time <= shots[1][1] then
		return shots[1][2], shots[1][3]
	end
	for i = 1, #shots - 1 do
		local from, to = shots[i], shots[i + 1]
		if time < to[1] then
			local h = to[1] - from[1]
			local s = (time - from[1]) / h
			local s2, s3 = s * s, s * s * s
			local a, b, c, d = 2 * s3 - 3 * s2 + 1, s3 - 2 * s2 + s, -2 * s3 + 3 * s2, s3 - s2
			local function at(k: number): vector
				return a * from[k] + b * h * speeds[i][k - 1] + c * to[k] + d * h * speeds[i + 1][k - 1]
			end
			return at(2), at(3)
		end
	end
	return shots[#shots][2], shots[#shots][3]
end

-- Seconds since the cutscene began, by the phase and the time in it.
local function cutsceneTime(phase: number, phaseTime: number): number
	if phase == rules.onStand then
		return phaseTime
	elseif phase == rules.awakening then
		return rules.onStandTime + phaseTime
	end
	return rules.onStandTime + rules.awakenTime + phaseTime
end

-- How far the camera is shaken at a time of the cutscene, as an offset: each of the exit's jolts dies away fast.
local function shakeAt(time: number): vector
	local t = time - rules.onStandTime
	local amount = 0
	for _, jolt in exit.jolts do
		if t >= jolt[1] then
			amount += jolt[2] * math.exp(-(t - jolt[1]) * 9)
		end
	end
	if amount < 0.0005 then
		return vector.create(0, 0, 0)
	end
	return vector.create(
		math.sin(time * 41.3) + 0.6 * math.sin(time * 23.1 + 1.3),
		math.sin(time * 37.7 + 2.1) + 0.6 * math.sin(time * 19.9 + 0.4),
		math.sin(time * 33.9 + 4.2) * 0.5
	) * amount
end

function StudioCamera:onUpdate(dt)
	local mine = painters.mine()
	local position, target
	local follow = 1 - math.exp(-self.smoothing * dt)
	if not mine then
		position, target = shots[1][2], shots[1][3]
	elseif mine.phase ~= rules.free then
		-- On the path, in the axes of the stand: the cutscene is the first mannequin's, hung on it.
		local time = cutsceneTime(mine.phase, mine.phaseTime)
		local at, looking = shotAt(time)
		local shake = shakeAt(time)
		position = at + shake
		target = looking + shake * 0.5
		follow = 1 - math.exp(-20 * dt) -- the path is smooth already: only the server's ticks to hide
	else
		local limit = rules.roomHalf - 0.3
		local wanted = mine.position + rules.vec(self.offset)
		position = vector.create(math.clamp(wanted.x, -limit, limit), wanted.y, math.clamp(wanted.z, -limit, limit))
		target = mine.position + vector.create(0, self.lookHeight, 0)
	end
	-- Glide there, rather than jump: the same speed whatever the frame rate.
	local transform = self:getComponent("aylo.Transform3D")
	local from = transform.position
	local at = from + (position - from) * follow
	transform.position = at
	transform.rotation = quat.slerp(transform.rotation, quat.lookRotation(target - at), follow)
end

return StudioCamera
