-- The two brushes of a mannequin (the nodes BlueBrush and RedBrush of actors/mannequin.actor): on the floor by the stand,
-- then in the hands, then crossed on the back.
local rules = require("@scripts/shared/rules")
local turn = require("@scripts/shared/turn")
local latest = require("@scripts/client/latest")
local arm = require("@scripts/client/arm")
local curve = require("@scripts/shared/curve")
local surfaces = require("@scripts/shared/surfaces")
local quat = engine.math.quat

-- The bones that hold the brushes (actors/mannequin.actor exposes them).
local torso, leftHand, rightHand = "Torso", "Hand.L", "Hand.R"

-- The brushes' models stand along +Y, their middle at the origin, the bristles up. On the back, in the torso's axes (X
-- left, Y up, Z ahead): crossed, the bristles down and each handle up over the shoulder of its hand, which takes it there
-- as a sword from its sheath (blend/anim6.py puts the hands there); one lies over the other.
local ahead = vector.create(0, 0, 1)
local lean = math.rad(20)
local hanging = { blue = vector.create(-math.sin(lean), -math.cos(lean), 0), red = vector.create(math.sin(lean), -math.cos(lean), 0) }
local onBack = {
	[rules.left] = { position = vector.create(0, -0.1, -0.17), rotation = turn.held(hanging.blue, ahead) },
	[rules.right] = { position = vector.create(0, -0.1, -0.24), rotation = turn.held(hanging.red, ahead) },
}

-- In a fist, where the bristles point, in the torso's axes too, given for the left hand (the right one mirrors it): so a
-- brush keeps its bearing while the arm swings.
local pointing = {
	behind = vector.create(0.06, -0.1, -1), -- trailing behind, close to its side, on the way to the back
	ready = vector.create(0.1, 0.45, 1), -- up in front, about to paint again
	ahead = vector.create(0.12, 0.14, 1), -- held up to look at it
	side = vector.create(1, 0.1, 0.1), -- between the two, round the outside of the body
}

-- How far a brush's middle is from the fist that holds it by its end, and from its bristles' tip.
local grip, bristles = 0.754, 0.742

-- At rest a brush points ahead, a little down, ready to paint; it tips up when something stands in front of it, so as not
-- to go through it. Its pitch is in radians: 0 ahead, a quarter turn up, half a turn behind, over the shoulder.
local restPitch = math.rad(-11)
local restOut = 0.1
local whole = grip + bristles

-- Put back, it goes from there in one arc, up and over the shoulder, down to where it hangs on the back: its pitch at
-- times of the action, until the hand lets go of it.
local overShoulder = {
	{ 0, restPitch },
	{ 5 / 24, math.rad(70) },
	{ 10 / 24, math.rad(175) },
	{ rules.sheatheRelease, math.rad(262) },
}

-- Taken off the back, it comes the same way round, in one swing that gathers speed: from where it hung, out behind, up
-- over the shoulder and down ahead, where the arm takes it to the paint (client/arm.luau) without a stop.
local offBack = {
	{ rules.drawGrab, math.rad(262) },
	{ 10 / 24, math.rad(218) },
	{ 13 / 24, math.rad(138) },
	{ rules.drawReady, math.rad(88) },
	{ 19 / 24, math.rad(35) },
}

local function pitched(pitch: number): vector
	return vector.create(restOut, math.sin(pitch), math.cos(pitch))
end

-- What stands in the room, as upright posts: { x, z, radius }.
local function posts()
	local easel = surfaces.easel()
	return {
		{ 0, 0, 0.12 }, -- the stand's rod
		{ easel.x, easel.z, 0.42 },
	}
end

-- How far it is from a point to the first wall or post, along a level direction (of length 1).
local function clearance(from: vector, along: vector): number
	local free = math.huge
	if math.abs(along.x) > 0.001 then
		free = math.min(free, (rules.roomHalf * math.sign(along.x) - from.x) / along.x)
	end
	if math.abs(along.z) > 0.001 then
		free = math.min(free, (rules.roomHalf * math.sign(along.z) - from.z) / along.z)
	end
	for _, post in posts() do
		local dx, dz = post[1] - from.x, post[2] - from.z
		local before = dx * along.x + dz * along.z
		local aside = dx * along.z - dz * along.x
		if before > 0 and math.abs(aside) < post[3] then
			free = math.min(free, before - math.sqrt(post[3] * post[3] - aside * aside))
		end
	end
	return math.max(free, 0)
end

-- The pitch at rest of a brush held at `fist` by one whose chest is turned as `chest`.
local function pitchAtRest(fist: vector, chest): number
	local along = quat.rotate(chest, ahead)
	along = vector.create(along.x, 0, along.z)
	if vector.magnitude(along) < 0.1 then
		return restPitch
	end
	local free = clearance(fist, vector.normalize(along)) - 0.05
	if free < whole then
		return math.acos(math.clamp(free / whole, 0, 1))
	end
	return restPitch * math.min(1, (free - whole) / 0.3)
end

-- How fast a brush turns to where it should point, and goes to where it lies: most of the way in a tenth of a second.
-- A brush that changes holder starts from where it was, so it never jumps.
local settleRate = 16

-- The brushes on the floor by the stand, where the mannequin finds them once off it (flat side down), in the room's
-- axes: PickUp's hands close on their handles there.
local lying = quat.fromEuler(math.rad(90), 0, 0)
local onFloor = {
	[rules.left] = { position = vector.create(0.75, 0.055, 0.85), rotation = quat.multiply(quat.fromEuler(0, math.rad(70), 0), lying) },
	[rules.right] = { position = vector.create(0.95, 0.098, 0.45), rotation = quat.multiply(quat.fromEuler(0, math.rad(115), 0), lying) },
}

-- Taking the brushes off the floor, the mannequin lifts the hand over the shoulder with the brush pointing behind, then
-- lets it hang there as it will on the back, this long before it lets go of it.
local toBackLead = 8 / 24

-- Where a brush of a mannequin should be now: "floor", "hands" or "back"; and, in the hands, how it points: one of
-- `pointing`, "rest", "over" (over the shoulder, on its way to the back), "drawn" (over it too, off the back), or
-- "toBack", as it lies on the back.
local function placeOf(painter, side: number): (string, string?)
	local colour = if side == rules.left then "blue" else "red"
	if painter.phase == rules.onStand or painter.phase == rules.awakening then
		return "floor"
	elseif painter.phase == rules.pickingUp then
		if painter.phaseTime < rules.pickUpGrab[colour] then
			return "floor"
		elseif painter.phaseTime >= rules.pickUpRelease[colour] then
			return "back"
		end
		local left = rules.pickUpRelease[colour] - painter.phaseTime
		return "hands", if left < toBackLead then "toBack" elseif left < 12 / 24 then "behind" elseif left < 17 / 24 then "side" else "ahead"
	end
	local out = if colour == "blue" then painter.blueOut else painter.redOut
	if not out then
		return "back"
	end
	local mine = painter.side == side or painter.side == rules.both
	if mine and painter.action == rules.sheathe then
		return "hands", "over"
	elseif mine and painter.action == rules.drawStrike then
		return "hands", "drawn"
	elseif mine and painter.action == rules.strike then
		return "hands", "ready"
	end
	return "hands", "rest"
end

-- How each brush is held, by its entity's bits: its place, where it is in the world (`at`, `turned`), and how it lies in
-- what holds it (`held`).
local holds = {}

-- Each brush goes where the mannequin's state says, settling there from where it was. On the floor and on the back it
-- lies at a place; in a fist it turns about it, toward where it should point, or toward the paint while the arm paints
-- (client/arm.luau). Moved to another holder, it first keeps its place in the world.
--
-- They are placed in PostUpdate, once this frame's animation and its IK have moved the bones: placed from the frame
-- before, a brush would swing wide of its hand whenever the hand turns fast. A Behaviour has no hook there: this is a
-- system.
engine.ecs.system("atelier.HoldBrushes", {
	phase = "PostUpdate",
	side = "client",
	query = { read = { "atelier.Brush" }, write = { "aylo.Transform3D" } },
	after = { "aylo.Animation.ExposeBones", "aylo.Animation.Sync" },
	before = { "aylo.Transform.Propagate" },
	run = function(ctx)
		local settle = 1 - math.exp(-settleRate * ctx.time.delta)
		local kept = {}
		for brush, data, transform in ctx.query do
			local painter = ctx:getParent(brush)
			local state = painter and ctx:get(painter, "atelier.Painter")
			local body = painter and ctx:get(painter, "aylo.Transform3D")
			if not state or not body then
				continue
			end
			state = latest.of(painter, state)
			local mine = holds[brush.bits] or { place = "" }
			kept[brush.bits] = mine

			-- A bone in the world, this frame. The bones' entities exist from the frame after the model is read: until
			-- then a brush for them waits.
			local function boneOf(name: string)
				local entity = engine.animation.bone(ctx, painter, name)
				local bone = entity and ctx:get(entity, "aylo.Transform3D")
				if not bone then
					return nil, nil
				end
				return body.position + quat.rotate(body.rotation, bone.position), quat.multiply(body.rotation, bone.rotation)
			end
			local chestAt, chest = boneOf(torso)
			local side = data.side
			local place, how = placeOf(state, side)
			if place ~= "floor" and not chest then
				continue
			end
			local moved = place ~= mine.place
			local first = mine.place == ""

			if place == "floor" then
				mine.at, mine.turned = onFloor[side].position, onFloor[side].rotation
			elseif place == "back" then
				-- In the torso's axes.
				local spot = onBack[side]
				local held = mine.held
				if first then
					held = spot
				elseif moved then
					local back = quat.inverse(chest)
					held = { position = quat.rotate(back, mine.at - chestAt), rotation = quat.multiply(back, mine.turned) }
				end
				held = {
					position = held.position + (spot.position - held.position) * settle,
					rotation = quat.slerp(held.rotation, turn.nearest(spot.rotation, held.rotation), settle),
				}
				mine.held = held
				mine.at = chestAt + quat.rotate(chest, held.position)
				mine.turned = quat.multiply(chest, held.rotation)
			else
				local handAt, handTurned = boneOf(if side == rules.left then leftHand else rightHand)
				if not handAt then
					continue
				end
				local fistAt = handAt + quat.rotate(handTurned, arm.fist)

				-- Turned in the torso's axes; `off` is how far from its place in the fist it still is.
				local wanted
				if how == "toBack" then
					wanted = onBack[side].rotation
				else
					local direction = pointing[how]
					if how == "rest" then
						direction = pitched(pitchAtRest(fistAt, chest))
					elseif how == "over" then
						direction = pitched(curve.at(overShoulder, state.actionTime))
					elseif how == "drawn" then
						direction = pitched(curve.at(offBack, state.actionTime))
					end
					wanted = turn.held(vector.create(direction.x * (if side == rules.left then 1 else -1), direction.y, direction.z), ahead)
				end
				local held = mine.held
				if first then
					held = { rotation = wanted, off = vector.create(0, 0, 0) }
				elseif moved then -- the fist closes on it where it is
					held = {
						rotation = quat.multiply(quat.inverse(chest), mine.turned),
						off = mine.at - (fistAt + quat.rotate(mine.turned, vector.create(0, grip, 0))),
					}
				end
				local reach = arm.of(painter.bits)
				local reaches = reach and reach.side == side and reach.tip and reach.weight > 0
				if held.reached and not reaches then -- the arm let go of the paint: it goes on from where it was
					held.rotation = held.reached
					held.reached = nil
				end
				held.rotation = quat.slerp(held.rotation, turn.nearest(wanted, held.rotation), settle)
				held.off *= 1 - settle
				mine.held = held

				local world = quat.multiply(chest, held.rotation)
				local from = grip -- how far its middle is from the fist
				if reaches then
					-- From the fist to the paint; the brush slides in the fist when the paint is near.
					local to = reach.tip - fistAt
					local far = vector.magnitude(to)
					if far > 0.2 then
						local aimed = turn.nearest(turn.held(to, rules.forward(state.yaw)), world)
						world = quat.slerp(world, aimed, reach.weight)
						from = grip + (math.clamp(far, 0.7, whole) - whole) * reach.weight
						held.reached = quat.multiply(quat.inverse(chest), world)
					end
				end
				mine.at = fistAt + quat.rotate(world, vector.create(0, from, 0)) + held.off
				mine.turned = world
			end
			mine.place = place

			-- The brush is a child of the mannequin: its transform is in the mannequin's axes.
			local back = quat.inverse(body.rotation)
			transform.position = quat.rotate(back, mine.at - body.position)
			transform.rotation = quat.multiply(back, mine.turned)
		end
		holds = kept
	end,
})
