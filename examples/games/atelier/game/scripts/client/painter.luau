-- The mannequins the server sends, drawn: their body playing what the server's animator plays, the stand in the
-- middle of the room, and their two brushes, lying on the floor by the stand, then in the hands, then crossed on the
-- back.
--
-- The body is the rigged model (shared/mannequin.luau), its clips in the same file (made in Blender). Its animator
-- follows the server's (its graph, models/mannequin.animgraph, and the time in each of its layers); it exposes the
-- torso and the two hands, which hold the brushes, and the two feet, which raise dust (client/dust.luau).
local rules = require("@scripts/shared/rules")
local mannequin = require("@scripts/shared/mannequin")
local turn = require("@scripts/shared/turn")
local latest = require("@scripts/client/latest")
local arm = require("@scripts/client/arm")
local surfaces = require("@scripts/shared/surfaces")
local quat = engine.math.quat

local stand = engine.assets.mesh("models/stand.glb")
local painted = engine.assets.material("materials/mannequin.material")

local brushMaterial = engine.assets.material("materials/brush.material")
local blueBrush = engine.assets.mesh("models/brush_blue.glb")
local redBrush = engine.assets.mesh("models/brush_red.glb")

local torso, leftHand, rightHand = "Torso", "Hand.L", "Hand.R"

-- The brushes' models stand along +Y, their middle at the origin, the bristles up. On the back, in the torso's axes (X
-- left, Y up, Z ahead): crossed, the bristles down and each handle up over the shoulder of its hand, which takes it there
-- as a sword from its sheath (blend/anim6.py puts the hands there); one lies over the other.
local ahead = vector.create(0, 0, 1)
local lean = math.rad(20)
local hanging = { blue = vector.create(-math.sin(lean), -math.cos(lean), 0), red = vector.create(math.sin(lean), -math.cos(lean), 0) }
local onBack = {
	blue = { position = vector.create(0, -0.1, -0.17), rotation = turn.held(hanging.blue, ahead) },
	red = { position = vector.create(0, -0.1, -0.24), rotation = turn.held(hanging.red, ahead) },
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

-- A value that goes through keys, { time, value } each, along a smooth curve (Hermite: each key's slope from its
-- neighbours, flat where it turns or holds).
local function slopeAt(keys, i: number): number
	if i == 1 or i == #keys then
		return 0
	end
	local a, b, c = keys[i - 1], keys[i], keys[i + 1]
	if (b[2] - a[2]) * (c[2] - b[2]) <= 0 then
		return 0
	end
	return (c[2] - a[2]) / (c[1] - a[1])
end

local function curveAt(keys, time: number): number
	if time <= keys[1][1] then
		return keys[1][2]
	end
	for i = 1, #keys - 1 do
		local a, b = keys[i], keys[i + 1]
		if time < b[1] then
			local h = b[1] - a[1]
			local s = (time - a[1]) / h
			local m0, m1 = slopeAt(keys, i) * h, slopeAt(keys, i + 1) * h
			local s2, s3 = s * s, s * s * s
			return (2 * s3 - 3 * s2 + 1) * a[2] + (s3 - 2 * s2 + s) * m0 + (-2 * s3 + 3 * s2) * b[2] + (s3 - s2) * m1
		end
	end
	return keys[#keys][2]
end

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
local posts = {
	{ 0, 0, 0.12 }, -- the stand's rod
	{ surfaces.easel.position.x, surfaces.easel.position.z, 0.42 },
}

-- How far it is from a point to the first wall or post, along a level direction (of length 1).
local function clearance(from: vector, along: vector): number
	local free = math.huge
	if math.abs(along.x) > 0.001 then
		free = math.min(free, (rules.roomHalf * math.sign(along.x) - from.x) / along.x)
	end
	if math.abs(along.z) > 0.001 then
		free = math.min(free, (rules.roomHalf * math.sign(along.z) - from.z) / along.z)
	end
	for _, post in posts do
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
	blue = { position = vector.create(0.75, 0.055, 0.85), rotation = quat.multiply(quat.fromEuler(0, math.rad(70), 0), lying) },
	red = { position = vector.create(0.95, 0.098, 0.45), rotation = quat.multiply(quat.fromEuler(0, math.rad(115), 0), lying) },
}

-- Taking the brushes off the floor, the mannequin lifts the hand over the shoulder with the brush pointing behind, then
-- lets it hang there as it will on the back, this long before it lets go of it.
local toBackLead = 8 / 24

-- What each mannequin has on this client, by its entity's bits: its brushes, and where each is.
local shown = {}

-- Where a brush of a mannequin should be now: "floor", "hands" or "back"; and, in the hands, how it points: one of
-- `pointing`, "rest", "over" (over the shoulder, on its way to the back), "drawn" (over it too, off the back), or
-- "toBack", as it lies on the back.
local function placeOf(painter, colour: string): (string, string?)
	local side = if colour == "blue" then rules.left else rules.right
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

-- The stand, from the start: the mannequin hangs on its rod until it comes off.
local standEntity = nil
engine.ecs.system("atelier.SpawnStand", {
	phase = "Startup",
	side = "client",
	query = {},
	run = function(ctx)
		standEntity = ctx.commands:spawn({
			["aylo.Transform3D"] = {},
			["aylo.MeshRenderer"] = { mesh = stand, material = painted },
		})
	end,
})

-- An exit that tips the stand: forward about its base's front edge, by the angle of the exit's `tilt` at the time (back
-- about its back edge, for a negative angle: the base rocks on its rim, it never goes into the floor). The stand gathers
-- speed as it falls: the same curve the clip was made on (blend/anim5.py, curve_at).
local baseRadius = 0.233
engine.ecs.system("atelier.TipStand", {
	phase = "Update",
	side = "client",
	query = { read = { "atelier.Painter" } },
	components = { write = { "aylo.Transform3D" } },
	after = { "atelier.MoveCamera" },
	run = function(ctx)
		local tilt = rules.awaken.tilt
		if not tilt or not standEntity then
			return
		end
		for painter, data in ctx.query do
			data = latest.of(painter, data)
			if data.phase == rules.awakening then -- only the first mannequin, hung on the stand, goes through it
				local transform = ctx:get(standEntity, "aylo.Transform3D")
				if transform then
					local angle = curveAt(tilt, data.phaseTime)
					local rotation = quat.fromEuler(math.rad(angle), 0, 0)
					local pivot = vector.create(0, 0, if angle >= 0 then baseRadius else -baseRadius)
					transform.rotation = rotation
					transform.position = pivot + quat.rotate(rotation, -pivot)
				end
			end
		end
	end,
})

-- A new mannequin: its body, its animator and its two brushes.
engine.ecs.system("atelier.ShowPainters", {
	phase = "Update",
	side = "client",
	query = { read = { "atelier.Painter" }, without = { "aylo.MeshRenderer" } },
	run = function(ctx)
		for painter, data in ctx.query do
			-- Its animator follows the server's from the first snapshot: a client that joins during the cutscene joins it
			-- where it is.
			local animator = mannequin.animator({ torso, leftHand, rightHand, "Foot.L", "Foot.R", "Head" })
			ctx.commands:add(painter, "aylo.Transform3D", {})
			ctx.commands:add(painter, "aylo.MeshRenderer", { mesh = mannequin.body, material = painted })
			ctx.commands:add(painter, "aylo.Animator", animator)
			local brush = function(mesh)
				return ctx.commands:spawn({
					["aylo.Transform3D"] = {},
					["aylo.MeshRenderer"] = { mesh = mesh, material = brushMaterial },
				})
			end
			shown[painter.bits] = {
				blue = brush(blueBrush),
				red = brush(redBrush),
				place = { blue = "", red = "" },
				held = {}, -- how each lies in what holds it
			}
		end
	end,
})

-- Every frame: the body where the server says. What it plays, its animator takes from the server's.
engine.ecs.system("atelier.MovePainters", {
	phase = "Update",
	side = "client",
	query = { read = { "atelier.Painter" }, write = { "aylo.Transform3D" } },
	after = { "atelier.ShowPainters" },
	run = function(ctx)
		for painter, data, transform in ctx.query do
			data = latest.of(painter, data)
			transform.position = rules.vec(data.position)
			transform.rotation = quat.fromEuler(0, data.yaw, 0)
		end
	end,
})

-- The brushes: each where the mannequin's state says, settling there from where it was. On the floor and on the back it
-- lies at a place; in a fist it turns about it, toward where it should point, or toward the paint while the arm paints
-- (client/arm.luau). Moved to another holder, it first keeps its place in the world.
--
-- They are placed in PostUpdate, once this frame's animation and its IK have moved the bones: placed from the frame
-- before, a brush would swing wide of its hand whenever the hand turns fast. They have no parent, for the same reason.
engine.ecs.system("atelier.HoldBrushes", {
	phase = "PostUpdate",
	side = "client",
	query = { read = { "atelier.Painter" } },
	components = { write = { "aylo.Transform3D" } },
	calls = { "aylo.animation.bone" },
	after = { "aylo.Animation.ExposeBones", "aylo.Animation.Sync" },
	before = { "aylo.Transform.Propagate" },
	run = function(ctx)
		local settle = 1 - math.exp(-settleRate * ctx.time.delta)
		for painter, data in ctx.query do
			data = latest.of(painter, data)
			local mine = shown[painter.bits]
			local body = mine and ctx:get(painter, "aylo.Transform3D")
			if not body then
				continue
			end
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
			local reach = arm.of(painter.bits)

			for _, colour in { "blue", "red" } do
				local transform = ctx:get(mine[colour], "aylo.Transform3D")
				local side = if colour == "blue" then rules.left else rules.right
				local place, how = placeOf(data, colour)
				if not transform or (place ~= "floor" and not chest) then
					continue
				end
				local moved = place ~= mine.place[colour]
				local first = mine.place[colour] == ""
				local wasAt, wasTurned = transform.position, transform.rotation

				if place == "floor" then
					transform.position, transform.rotation = onFloor[colour].position, onFloor[colour].rotation
				elseif place == "back" then
					-- In the torso's axes.
					local spot = onBack[colour]
					local held = mine.held[colour]
					if first then
						held = spot
					elseif moved then
						local back = quat.inverse(chest)
						held = { position = quat.rotate(back, wasAt - chestAt), rotation = quat.multiply(back, wasTurned) }
					end
					held = {
						position = held.position + (spot.position - held.position) * settle,
						rotation = quat.slerp(held.rotation, turn.nearest(spot.rotation, held.rotation), settle),
					}
					mine.held[colour] = held
					transform.position = chestAt + quat.rotate(chest, held.position)
					transform.rotation = quat.multiply(chest, held.rotation)
				else
					local handAt, handTurned = boneOf(if side == rules.left then leftHand else rightHand)
					if not handAt then
						continue
					end
					local fistAt = handAt + quat.rotate(handTurned, arm.fist)

					-- Turned in the torso's axes; `off` is how far from its place in the fist it still is.
					local wanted
					if how == "toBack" then
						wanted = onBack[colour].rotation
					else
						local direction = pointing[how]
						if how == "rest" then
							direction = pitched(pitchAtRest(fistAt, chest))
						elseif how == "over" then
							direction = pitched(curveAt(overShoulder, data.actionTime))
						elseif how == "drawn" then
							direction = pitched(curveAt(offBack, data.actionTime))
						end
						wanted = turn.held(vector.create(direction.x * (if side == rules.left then 1 else -1), direction.y, direction.z), ahead)
					end
					local held = mine.held[colour]
					if first then
						held = { rotation = wanted, off = vector.create(0, 0, 0) }
					elseif moved then -- the fist closes on it where it is
						held = {
							rotation = quat.multiply(quat.inverse(chest), wasTurned),
							off = wasAt - (fistAt + quat.rotate(wasTurned, vector.create(0, grip, 0))),
						}
					end
					local reaches = reach and reach.side == side and reach.tip and reach.weight > 0
					if held.reached and not reaches then -- the arm let go of the paint: it goes on from where it was
						held.rotation = held.reached
						held.reached = nil
					end
					held.rotation = quat.slerp(held.rotation, turn.nearest(wanted, held.rotation), settle)
					held.off *= 1 - settle
					mine.held[colour] = held

					local world = quat.multiply(chest, held.rotation)
					local from = grip -- how far its middle is from the fist
					if reaches then
						-- From the fist to the paint; the brush slides in the fist when the paint is near.
						local to = reach.tip - fistAt
						local far = vector.magnitude(to)
						if far > 0.2 then
							local aimed = turn.nearest(turn.held(to, rules.forward(data.yaw)), world)
							world = quat.slerp(world, aimed, reach.weight)
							from = grip + (math.clamp(far, 0.7, whole) - whole) * reach.weight
							held.reached = quat.multiply(quat.inverse(chest), world)
						end
					end
					transform.position = fistAt + quat.rotate(world, vector.create(0, from, 0)) + held.off
					transform.rotation = world
				end
				mine.place[colour] = place
			end
		end
	end,
})

-- The brushes of a mannequin that is gone go with it.
engine.ecs.system("atelier.HidePainters", {
	phase = "Update",
	side = "client",
	query = { with = { "atelier.Painter" } },
	run = function(ctx)
		local alive = {}
		for painter in ctx.query do
			alive[painter.bits] = true
		end
		for bits, mine in shown do
			if not alive[bits] then
				ctx.commands:despawn(mine.blue)
				ctx.commands:despawn(mine.red)
				shown[bits] = nil
				latest.forget(bits)
			end
		end
	end,
})

