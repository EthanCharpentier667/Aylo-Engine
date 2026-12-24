-- Painting. The server moves the bristles of the brush a mannequin paints with and leaves strokes behind them, on the
-- surface its player points at (shared/surfaces.luau) or, when none is near enough, in the air in front of it.
--
-- A short click is one wide sweep through the point aimed at, a different one each time; held down, the brush follows the
-- cursor until the button is up. A stroke stays on the surface it began on. It is a chain of short curves
-- (atelier.Stroke): each goes from halfway between two points the bristles went through to halfway to the next, pulled to
-- the point between them, so that the chain is smooth.
local rules = require("@scripts/shared/rules")
local surfaces = require("@scripts/shared/surfaces")

local paint = {}

local aims = {} -- what each client points at: { surface, point }
local arms = {} -- by mannequin (its entity's bits): the stroke it is making
local lengths = {} -- the lengths of stroke on the surfaces, in the order they were made, to remove the oldest
local hanging = {} -- the strokes in the air: { lengths, places, colour, age, dropped }
local splats = {}
local made = 0 -- strokes so far

local widths = { [rules.left] = 0.27, [rules.right] = 0.17 } -- the blue brush is wide and flat, the red one round
local canvasScale = 0.32 -- everything is smaller on the canvas
local step = 0.11 -- metres between two points of a stroke
local driesOver = 5.5 -- metres until a brush has little paint left
local driest = 0.42
local followRate, fastest = 20, 5.5 -- how the brush follows the cursor: per second, and metres per second
local liftTime = 0.16 -- the brush leaves the surface before it goes back to the side

-- The sweeps of short clicks, one after the other: where each starts and ends around the point aimed at (metres, right
-- and up, for the left arm; the right arm's are mirrored), and how much it bows.
local sweeps = {
	{ from = { -0.62, 0.5 }, to = { 0.55, -0.42 }, bow = 0.16 },
	{ from = { 0.68, 0.06 }, to = { -0.62, -0.08 }, bow = 0.2 },
	{ from = { -0.5, -0.46 }, to = { 0.55, 0.45 }, bow = -0.18 },
	{ from = { 0.05, 0.62 }, to = { -0.08, -0.55 }, bow = 0.14 },
	{ from = { 0.58, 0.44 }, to = { -0.55, -0.4 }, bow = -0.2 },
}
local nextSweep = 0

local function finite(value: number): boolean
	return value == value and math.abs(value) < 100
end

engine.ecs.system("atelier.ForgetAims", {
	phase = "Update",
	query = {},
	events = { read = { "net.ClientDisconnected" } },
	run = function(ctx)
		for gone in ctx.events.read("net.ClientDisconnected") do
			aims[gone.client] = nil
		end
	end,
})

-- A packet is there for one frame of the server, which can pass without a FixedUpdate: Update sees them all.
engine.ecs.system("atelier.TakeAim", {
	phase = "Update",
	query = {},
	events = { read = { "net.PacketReceived" } },
	run = function(ctx)
		for _, packet in engine.net.received(ctx) do
			if packet.name == "atelier.Aim" then
				local v = packet.values
				if v.surface >= surfaces.air and v.surface <= surfaces.canvas and finite(v.x) and finite(v.y) and finite(v.z) then
					aims[packet.sender] = { surface = v.surface, point = vector.create(v.x, v.y, v.z) }
				end
			end
		end
	end,
})

-- Whose mannequin is whose, to know its player's aim.
local owners = {}
engine.ecs.system("atelier.KnowOwners", {
	phase = "FixedUpdate",
	query = { read = { "net.Owner" }, with = { "atelier.Painter" } },
	run = function(ctx)
		owners = {}
		for painter, owner in ctx.query do
			owners[painter.bits] = owner.client
		end
		for bits in arms do
			if not owners[bits] then
				arms[bits] = nil
			end
		end
	end,
})

-- The surface and the point a mannequin aims at, as near as its brush reaches: always something.
local function aimed(bits, data)
	local position = rules.vec(data.position)
	local shoulder = surfaces.shoulder(position, data.yaw, data.side)
	local aim = aims[owners[bits]]
	local point = if aim then aim.point else position + rules.forward(data.yaw) * rules.airDepth + vector.create(0, 1.3, 0)
	if aim and aim.surface ~= surfaces.air then
		local plane = surfaces.plane(aim.surface)
		local reached = surfaces.reach(plane, point, shoulder)
		if reached then
			return aim.surface, plane, reached
		end
	end
	local plane = surfaces.plane(surfaces.air, math.max(position.z - rules.airDepth, 0.05 - rules.roomHalf))
	return surfaces.air, plane, surfaces.reach(plane, point, shoulder) or point
end

-- Which way a mannequin that paints faces, or nil.
function paint.heading(painter, data): number?
	if data.action ~= rules.strike and data.action ~= rules.drawStrike then
		return nil
	end
	local arm = arms[painter.bits]
	local at
	if arm and arm.plane then
		at = arm.tip
	else
		local _, _, point = aimed(painter.bits, data)
		at = point
	end
	local toward = at - rules.vec(data.position)
	if math.abs(toward.x) + math.abs(toward.z) < 0.2 then
		return nil
	end
	return math.atan2(toward.x, toward.z)
end

local function splat(ctx, at: vector, normal: vector, colour: number, size: number)
	table.insert(splats, ctx.commands:spawn({
		["atelier.Splat"] = {
			position = rules.tbl(at + normal * (0.002 + (#splats % 4) * 0.0015)), -- splats on splats do not flicker
			normal = rules.tbl(normal),
			spin = math.random() * 2 * math.pi,
			size = size,
			colour = colour,
			variant = math.random(0, 2),
		},
	}))
	if #splats > rules.maxSplats then
		ctx.commands:despawn(table.remove(splats, 1))
	end
end

-- One more length of a stroke, from its last end to `finish`, pulled to `middle` (both { u, v } on the surface).
local function add(ctx, arm, middle, finish, last: boolean)
	local from = arm.finish
	local length = math.sqrt((finish[1] - from[1]) ^ 2 + (finish[2] - from[2]) ^ 2)
	local function paintAt(metres: number): number
		return math.max(1 - metres / arm.dries, driest)
	end
	-- It starts and ends a little narrower: the brush comes down, and goes.
	local function widthAt(metres: number): number
		return arm.width * (0.62 + 0.38 * math.min(1, metres / (arm.width * 1.2)))
	end
	local run = arm.run + length
	arm.count += 1
	local entity = ctx.commands:spawn({
		["atelier.Stroke"] = {
			surface = arm.surface,
			start = rules.tbl(surfaces.point(arm.plane, from[1], from[2])),
			middle = { x = middle[1] - from[1], y = middle[2] - from[2] },
			finish = { x = finish[1] - from[1], y = finish[2] - from[2] },
			run = { x = arm.run, y = run },
			width = { x = widthAt(arm.run), y = widthAt(run) * (if last then 0.8 else 1) },
			paint = { x = paintAt(arm.run), y = if last then 0.12 else paintAt(run) },
			seed = arm.seed,
			lift = 0.004 + arm.layer * 0.002 + math.min(arm.count, 60) * 0.00003, -- no step between two lengths: it would show
			colour = arm.colour,
		},
	})
	arm.run = run
	arm.finish = finish
	if arm.surface == surfaces.air then
		if not arm.hanging then
			arm.hanging = { lengths = {}, places = {}, colour = arm.colour, age = 0, dropped = false }
			table.insert(hanging, arm.hanging)
		end
		arm.hanging.age = 0 -- it holds until a while after its last length
		table.insert(arm.hanging.lengths, entity)
		table.insert(arm.hanging.places, surfaces.point(arm.plane, finish[1], finish[2]))
	else
		table.insert(lengths, entity)
		if #lengths > rules.maxStrokes then
			ctx.commands:despawn(table.remove(lengths, 1))
		end
	end
end

-- The bristles went to a point of the surface.
local function extend(ctx, arm, tip: vector)
	local u, v = surfaces.flatten(arm.plane, tip)
	local last = arm.last
	if (u - last[1]) ^ 2 + (v - last[2]) ^ 2 < arm.step * arm.step then
		return
	end
	local here = { u, v }
	add(ctx, arm, last, { (last[1] + u) / 2, (last[2] + v) / 2 }, false)
	arm.last = here
end

-- The bristles leave the surface: the end of the stroke, dry.
local function finishStroke(ctx, arm)
	local u, v = surfaces.flatten(arm.plane, arm.tip)
	add(ctx, arm, arm.last, { u + (u - arm.finish[1]) * 0.35, v + (v - arm.finish[2]) * 0.35 }, true)
	if arm.surface ~= surfaces.air and arm.surface ~= surfaces.canvas and not arm.free then
		-- A sweep throws a few drops past its end.
		local along = arm.tip - arm.before
		if vector.magnitude(along) > 0.01 then
			along = vector.normalize(along)
			for i = 1, math.random(2, 3) do
				local aside = vector.cross(arm.plane.normal, along) * (math.random() - 0.5) * 0.5
				local at = arm.tip + along * (0.2 + 0.18 * i) + aside
				local du, dv = surfaces.flatten(arm.plane, at)
				splat(ctx, surfaces.point(arm.plane, du, dv), arm.plane.normal, arm.colour, 0.2 + math.random() * 0.25)
			end
		end
	end
end

local function sweepAt(arm, t: number): vector
	local path, scale, mirror = arm.sweep, arm.scale, if arm.colour == rules.left then 1 else -1
	local eased = t * t * (3 - 2 * t)
	local du, dv = path.to[1] - path.from[1], path.to[2] - path.from[2]
	local bow = path.bow * 4 * eased * (1 - eased)
	local u = path.from[1] + du * eased - dv * bow
	local v = path.from[2] + dv * eased + du * bow
	return surfaces.point(arm.plane, arm.centre[1] + u * scale * mirror, arm.centre[2] + v * scale)
end

-- One tick of the arm that paints, for a mannequin in the action drawStrike or strike; true once it is over.
function paint.update(ctx, painter, data, held: boolean, dt: number): boolean
	local bits = painter.bits
	local arm = arms[bits]
	local ready = if data.action == rules.drawStrike then rules.drawReady else rules.strikeReady
	if not arm or data.actionTime <= dt * 1.5 then
		arm = { stage = "raise" }
		arms[bits] = arm
	end
	local shoulder = surfaces.shoulder(rules.vec(data.position), data.yaw, data.side)

	if arm.stage == "raise" then
		if data.actionTime < ready then
			return false
		end
		arm.surface, arm.plane, arm.tip = aimed(bits, data)
		arm.colour = data.side
		arm.free = held
		arm.scale = if arm.surface == surfaces.canvas then canvasScale else 1
		arm.width = widths[data.side] * arm.scale
		arm.step = step * arm.scale
		arm.dries = driesOver * arm.scale
		arm.centre = { surfaces.flatten(arm.plane, arm.tip) }
		if not held then
			nextSweep = nextSweep % #sweeps + 1
			arm.sweep = sweeps[nextSweep]
			arm.tip = surfaces.reach(arm.plane, sweepAt(arm, 0), shoulder) or arm.tip
		end
		arm.stage, arm.time = "near", 0
	end

	arm.time += dt
	if arm.stage == "near" then
		-- Up to the surface, bristles just off it.
		data.brush = rules.near
		data.tip = rules.tbl(arm.tip + arm.plane.normal * 0.2)
		if arm.time >= 0.13 then
			local u, v = surfaces.flatten(arm.plane, arm.tip)
			arm.last, arm.finish = { u, v }, { u, v }
			arm.run, arm.seed, arm.before = 0, math.random(), arm.tip
			arm.count, arm.layer = 0, made % 10
			made += 1
			arm.stage, arm.time = "paint", 0
		end
	elseif arm.stage == "paint" then
		local wanted
		if arm.free then
			local aim = aims[owners[bits]]
			wanted = if aim then aim.point else arm.tip
		else
			wanted = sweepAt(arm, math.min(1, arm.time / rules.sweepTime))
		end
		local reached = surfaces.reach(arm.plane, wanted, shoulder)
		if reached then
			local move = reached - arm.tip
			if arm.free then
				move *= 1 - math.exp(-followRate * dt)
				local far = vector.magnitude(move)
				if far > fastest * dt then
					move *= fastest * dt / far
				end
			end
			arm.before = arm.tip
			arm.tip += move
			extend(ctx, arm, arm.tip)
		end
		data.brush = rules.touching
		data.tip = rules.tbl(arm.tip)
		if not reached or (arm.free and not held) or (not arm.free and arm.time >= rules.sweepTime) then
			finishStroke(ctx, arm)
			arm.stage, arm.time = "lift", 0
		end
	elseif arm.stage == "lift" then
		data.brush = rules.near
		local on = arm.tip - arm.before
		data.tip = rules.tbl(arm.tip + arm.plane.normal * 0.3 * math.min(1, arm.time / 0.1) + on * math.min(3, arm.time / dt * 0.5))
		if arm.time >= liftTime then
			data.brush = rules.away
			arms[bits] = nil
			return true
		end
	end
	return false
end

-- The paint in the air: it holds, runs down, and splashes on the floor under it.
engine.ecs.system("atelier.DropPaint", {
	phase = "FixedUpdate",
	query = {},
	after = { "atelier.Brushes" },
	run = function(ctx)
		for i = #hanging, 1, -1 do
			local one = hanging[i]
			local before = one.age
			one.age += ctx.time.fixedDelta
			if one.age >= rules.airHold and before < rules.airHold then
				for _, entity in one.lengths do
					ctx.commands:add(entity, "atelier.Falls", {})
				end
			end
			if not one.dropped and one.age >= rules.airHold + rules.airFall * 0.6 then
				one.dropped = true
				local every = math.max(1, #one.places // 7)
				for at = 1, #one.places, every do
					local place = one.places[at]
					local floor = vector.create(place.x + (math.random() - 0.5) * 0.12, 0, place.z + (math.random() - 0.5) * 0.25)
					splat(ctx, floor, vector.create(0, 1, 0), one.colour, 0.3 + math.random() * 0.45)
				end
			end
			if one.age >= rules.airHold + rules.airFall then
				for _, entity in one.lengths do
					ctx.commands:despawn(entity)
				end
				table.remove(hanging, i)
			end
		end
	end,
})

return paint
