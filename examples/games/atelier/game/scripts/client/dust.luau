-- Dust and light. Motes of warm light rise around the mannequin when it comes to life; specks of old dust shake off it;
-- puffs of dust and grains rise where it meets the stand's base and the floor, where it picks up its brushes, and under
-- its feet as it walks: at the markers of its clips (models/mannequin.animgraph). Each
-- is a small sphere (models/dust.glb) that grows, drifts and fades: the particles plugin draws in 2D only.
local rules = require("@scripts/shared/rules")
local latest = require("@scripts/client/latest")

local sphere = engine.assets.mesh("models/dust.glb")
local dustMaterial = engine.assets.material("materials/dust.material")
local moteMaterial = engine.assets.material("materials/mote.material")

local dustColour = vector.create(0.82, 0.74, 0.64) -- pale, so it shows on the warm floor
local moteColour = vector.create(1.0, 0.72, 0.38)
local speckColour = vector.create(0.85, 0.68, 0.46) -- dust in the light: drawn added, like the motes
local grainColour = vector.create(0.88, 0.8, 0.68)

-- What floats now: its entity and how it moves.
local floating = {}

local function spawn(ctx, kind: string, at: vector, velocity: vector, size: number, grow: number, life: number)
	local entity = ctx.commands:spawn({
		["aylo.Transform3D"] = { position = at, scale = vector.create(size, size, size) },
		["aylo.MeshRenderer"] = {
			mesh = sphere,
			material = if kind == "dust" or kind == "grain" then dustMaterial else moteMaterial,
			color = { x = 0, y = 0, z = 0, w = 0 },
			castShadows = false,
			receiveShadows = false,
		},
	})
	table.insert(floating, {
		entity = entity,
		kind = kind,
		from = at,
		velocity = velocity,
		size = size,
		grow = grow,
		life = life,
		age = 0,
		phase = math.random() * 2 * math.pi,
	})
end

-- Puffs of dust where something meets a surface at `at` (its height kept), `count` of them, spreading out.
local function puff(ctx, at: vector, count: number, spread: number, strength: number?)
	local push = strength or 1
	for _ = 1, count do
		local angle = math.random() * 2 * math.pi
		local out = vector.create(math.cos(angle), 0, math.sin(angle))
		local from = vector.create(at.x, at.y + 0.03, at.z) + out * (math.random() * spread)
		local velocity = out * (0.15 + math.random() * 0.25) * push + vector.create(0, 0.05 + math.random() * 0.1, 0)
		local size = (0.05 + math.random() * 0.04) * math.sqrt(push)
		spawn(ctx, "dust", from, velocity, size, (0.14 + math.random() * 0.1) * push, 1.6 + math.random())
	end
end

-- Motes of light around `at`, rising slowly.
local function motes(ctx, at: vector, count: number, radius: number)
	for _ = 1, count do
		local angle = math.random() * 2 * math.pi
		local from = at
			+ vector.create(math.cos(angle) * radius * math.random(), (math.random() - 0.5) * 0.8, math.sin(angle) * radius * math.random())
		local velocity = vector.create((math.random() - 0.5) * 0.08, 0.06 + math.random() * 0.1, (math.random() - 0.5) * 0.08)
		spawn(ctx, "mote", from, velocity, 0.009 + math.random() * 0.01, 0, 2.5 + math.random() * 1.5)
	end
end

-- Specks of dust shaken off a body around `at`: thrown out, then falling slowly through the light.
local function specks(ctx, at: vector, count: number)
	for _ = 1, count do
		local angle = math.random() * 2 * math.pi
		local out = vector.create(math.cos(angle), 0, math.sin(angle))
		local from = at + out * (0.12 + math.random() * 0.12) + vector.create(0, (math.random() - 0.5) * 0.9, 0)
		local velocity = out * (0.2 + math.random() * 0.3) + vector.create(0, math.random() * 0.15, 0)
		spawn(ctx, "speck", from, velocity, 0.009 + math.random() * 0.009, 0, 2.2 + math.random() * 1.4)
	end
end

-- Grains of dust kicked up where something hits the floor at `at`: thrown up and out, falling back.
local function grains(ctx, at: vector, count: number, spread: number)
	for _ = 1, count do
		local angle = math.random() * 2 * math.pi
		local out = vector.create(math.cos(angle), 0, math.sin(angle))
		local from = vector.create(at.x, at.y + 0.02, at.z) + out * (math.random() * spread)
		local velocity = out * (0.3 + math.random() * 0.6) + vector.create(0, 0.5 + math.random() * 0.8, 0)
		spawn(ctx, "grain", from, velocity, 0.012 + math.random() * 0.012, 0, 1.2 + math.random() * 0.8)
	end
end

-- The bone's place in the world, and the floor under it; nil before the bone has one.
local function boneAt(ctx, painter, name: string): (vector?, vector?)
	local bone = engine.animation.bone(ctx, painter, name)
	local global = bone and ctx:get(bone, "aylo.GlobalTransform3D")
	if not global then
		return nil, nil
	end
	local at = global.position
	return at, vector.create(at.x, 0, at.z)
end

local function under(ctx, painter, name: string, fallback: vector): vector
	local _, floor = boneAt(ctx, painter, name)
	return floor or fallback
end

-- Where the mannequin is, in the room: `start` the stand (where the cutscene began), `body` the mannequin now, and
-- `forward` where it faces.
type Where = { start: vector, body: vector, forward: vector }

-- What raises dust or light, by the names of the clips' markers.
local raise = {
	aura = function(ctx, painter, where: Where) -- the camera shakes: old dust lifts off it, all over, in the light
		for _ = 1, 26 do
			local angle = math.random() * 2 * math.pi
			local out = vector.create(math.cos(angle), 0, math.sin(angle))
			local from = where.start + vector.create(0, 0.3 + math.random() * 1.5, 0) + out * (0.1 + math.random() * 0.2)
			local velocity = out * (0.03 + math.random() * 0.06) + vector.create(0, 0.02 + math.random() * 0.05, 0)
			spawn(ctx, "speck", from, velocity, 0.008 + math.random() * 0.008, 0, 3 + math.random() * 2)
		end
		puff(ctx, where.start + vector.create(0, 0.138, 0), 4, 0.2, 0.4)
	end,
	hands = function(ctx, painter, where: Where) -- its hands slap the floor
		for _, name in { "Hand.L", "Hand.R" } do
			local _, at = boneAt(ctx, painter, name)
			if at then
				puff(ctx, at, 4, 0.06, 0.7)
				grains(ctx, at, 6, 0.06)
			end
		end
	end,
	knees = function(ctx, painter, where: Where) -- its knees hit the floor: behind its chest, which hangs over its hands
		local at = under(ctx, painter, "Torso", where.body) - where.forward * 0.4
		puff(ctx, at, 8, 0.15, 1.0)
		grains(ctx, at, 12, 0.15)
	end,
	life = function(ctx, painter, where: Where) -- it comes to life
		motes(ctx, where.start + vector.create(0, 1.3, 0), 18, 0.5)
	end,
	rod = function(ctx, painter, where: Where) -- off the rod's tip
		motes(ctx, where.start + vector.create(0, 0.98, 0) + where.forward * 0.05, 16, 0.25)
		specks(ctx, where.start + vector.create(0, 0.95, 0), 10)
	end,
	base = function(ctx, painter, where: Where) -- its feet on the stand's base
		puff(ctx, where.start + vector.create(0, 0.138, 0), 8, 0.2, 0.9)
		grains(ctx, where.start + vector.create(0, 0.14, 0), 16, 0.2)
	end,
	shake = function(ctx, painter, where: Where) -- a jerk on the rod shakes dust off it and off the base
		specks(ctx, boneAt(ctx, painter, "Torso") or where.start + vector.create(0, 1.2, 0), 20)
		puff(ctx, where.start + vector.create(0, 0.138, 0), 5, 0.22, 0.7)
	end,
	foot = function(ctx, painter, where: Where) -- a foot lands (the feet are not exposed: under the torso, ahead)
		local at = under(ctx, painter, "Torso", where.body) + where.forward * 0.1
		puff(ctx, at, 5, 0.1, 0.8)
		grains(ctx, at, 10, 0.1)
	end,
	knee = function(ctx, painter, where: Where)
		local at = under(ctx, painter, "Torso", where.body)
		puff(ctx, at, 12, 0.3, 1.2)
		grains(ctx, at, 16, 0.25)
	end,
	rightHand = function(ctx, painter, where: Where)
		local _, at = boneAt(ctx, painter, "Hand.R")
		if at then
			puff(ctx, at, 6, 0.08)
			grains(ctx, at, 8, 0.06)
		end
	end,
	slam = function(ctx, painter, where: Where) -- the stand's base comes back down on the floor
		puff(ctx, where.start, 14, 0.3, 1.3)
		grains(ctx, where.start, 34, 0.28)
	end,
	grabBlue = function(ctx, painter)
		local _, at = boneAt(ctx, painter, "Hand.L")
		if at then
			puff(ctx, at, 6, 0.12, 0.7)
			grains(ctx, at, 8, 0.1)
		end
	end,
	grabRed = function(ctx, painter)
		local _, at = boneAt(ctx, painter, "Hand.R")
		if at then
			puff(ctx, at, 6, 0.12, 0.7)
			grains(ctx, at, 8, 0.1)
		end
	end,
}

-- A foot down while it walks: a little dust, and a few grains.
local function step(ctx, painter, name: string)
	local _, at = boneAt(ctx, painter, name)
	if at then
		puff(ctx, at, 2, 0.04, 0.35)
		grains(ctx, at, 2, 0.04)
	end
end
raise.stepLeft = function(ctx, painter)
	step(ctx, painter, "Foot.L")
end
raise.stepRight = function(ctx, painter)
	step(ctx, painter, "Foot.R")
end

-- The clips' markers raise the dust (models/mannequin.animgraph names them, on the client's side): each names one of
-- `raise`, at the mannequin it happens to.
engine.ecs.system("atelier.RaiseDust", {
	phase = "Update",
	side = "client",
	query = {},
	events = { read = { "aylo.AnimationMarker" } },
	components = { read = { "atelier.Painter", "aylo.GlobalTransform3D" } },
	calls = { "aylo.animation.bone" },
	run = function(ctx)
		for marker in ctx.events.read("aylo.AnimationMarker") do
			local data = ctx:get(marker.entity, "atelier.Painter")
			local raiseIt = raise[marker.name]
			if data and raiseIt then
				data = latest.of(marker.entity, data)
				local where = {
					start = vector.create(0, 0, 0), -- the stand, in the middle of the room
					body = rules.vec(data.position),
					forward = rules.forward(data.yaw),
				}
				raiseIt(ctx, marker.entity, where)
			end
		end
	end,
})

-- Everything that floats: it drifts and slows, the dust grows, the motes waver, the specks fall; all fade in, then out.
engine.ecs.system("atelier.Float", {
	phase = "Update",
	side = "client",
	query = {},
	components = { write = { "aylo.Transform3D", "aylo.MeshRenderer" } },
	after = { "atelier.MoveCamera", "atelier.TipStand" },
	run = function(ctx)
		local dt = ctx.time.delta
		local i = 1
		while i <= #floating do
			local one = floating[i]
			one.age += dt
			if one.age >= one.life then
				ctx.commands:despawn(one.entity)
				table.remove(floating, i)
				continue
			end
			i += 1
			local transform = ctx:get(one.entity, "aylo.Transform3D")
			local renderer = ctx:get(one.entity, "aylo.MeshRenderer")
			if not transform or not renderer then
				continue
			end
			local t = one.age / one.life
			-- Slowing down: the distance an exponential decay of the speed covers.
			local travelled = (1 - math.exp(-1.6 * one.age)) / 1.6
			local position = one.from + one.velocity * travelled
			local alpha, colour
			if one.kind == "mote" then
				position += vector.create(math.sin(one.age * 1.7 + one.phase), 0, math.cos(one.age * 1.3 + one.phase)) * 0.04
				position += vector.create(0, one.velocity.y * one.age * 0.5, 0) -- motes keep rising
				alpha = math.min(1, one.age / 0.4) * (1 - t) * (0.6 + 0.4 * math.sin(one.age * 9 + one.phase))
				colour = moteColour
				transform.scale = vector.create(one.size, one.size, one.size)
			elseif one.kind == "grain" then
				-- Thrown, falling under gravity, resting on the floor.
				position = one.from + one.velocity * one.age + vector.create(0, -1.8 * one.age * one.age, 0)
				position = vector.create(position.x, math.max(position.y, 0.008), position.z)
				alpha = math.min(1, one.age / 0.05) * (1 - t * t)
				colour = grainColour
				transform.scale = vector.create(one.size, one.size, one.size)
			elseif one.kind == "speck" then
				-- Falling slowly, as dust does, swaying.
				position += vector.create(math.sin(one.age * 2.3 + one.phase) * 0.03, -0.12 * one.age, 0)
				position = vector.create(position.x, math.max(position.y, 0.01), position.z)
				alpha = math.min(1, one.age / 0.1) * (1 - t)
				colour = speckColour
				transform.scale = vector.create(one.size, one.size, one.size)
			else
				alpha = math.min(1, one.age / 0.15) * (1 - t) * (1 - t)
				colour = dustColour
				transform.scale = vector.create(1, 1, 1) * (one.size + one.grow * math.sqrt(t))
			end
			renderer.color = { x = colour.x, y = colour.y, z = colour.z, w = alpha }
			transform.position = position
		end
	end,
})
