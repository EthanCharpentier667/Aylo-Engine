-- The strokes of paint the server sends, length by length: a strip each (models/stroke.glb), bent along its curve by
-- shaders/stroke.glsl. A length paints itself in as it arrives, so that the stroke flows behind the bristles; paint in
-- the air runs down when the server lets it go.
local rules = require("@scripts/shared/rules")
local surfaces = require("@scripts/shared/surfaces")
local quat = engine.math.quat

local strip = engine.assets.mesh("models/stroke.glb")
local shader = engine.assets.shader("shaders/stroke.glsl")
local function wet(name: string, colour)
	return engine.assets.material({ name = "atelier.stroke." .. name, shader = shader, values = { baseColor = colour, warmth = 0 } })
end
local materials = {
	[rules.left] = wet("blue", { x = 0.12, y = 0.52, z = 0.78 }),
	[rules.right] = wet("red", { x = 0.81, y = 0.23, z = 0.17 }),
}

local paintInTime = 0.06 -- seconds a length takes to paint itself in

-- The lengths that change: painting themselves in, or falling. By entity bits: { entity, material, age, fall }, and for
-- one that paints itself in, the stroke it is of (`seed`) and how far along it starts (`from`).
local changing = {}

local function set(ctx, one, name: string, x: number, y: number, z: number, w: number)
	ctx.call("aylo.shader.setInstanceValue", { entity = one.entity, material = one.material, name = name, size = 4, x = x, y = y, z = z, w = w })
end

engine.ecs.system("atelier.ShowStrokes", {
	phase = "Update",
	side = "client",
	query = { read = { "atelier.Stroke" }, without = { "aylo.MeshRenderer" } },
	calls = { "aylo.shader.setInstanceValue" },
	run = function(ctx)
		for entity, data in ctx.query do
			local plane = surfaces.plane(data.surface, data.start.z)
			local material = materials[data.colour] or materials[rules.left]
			ctx.commands:add(entity, "aylo.Transform3D", {
				position = rules.vec(data.start) + plane.normal * data.lift,
				rotation = quat.lookRotation(-plane.normal, plane.up),
			})
			ctx.commands:add(entity, "aylo.MeshRenderer", { mesh = strip, material = material, castShadows = data.surface == surfaces.air })
			local one = { entity = entity, material = material, age = 0, fall = 0, seed = data.seed, from = data.run.x }
			changing[entity.bits] = one
			set(ctx, one, "shape", data.middle.x, data.middle.y, data.finish.x, data.finish.y)
			set(ctx, one, "run", data.run.x, data.run.y, data.width.x, data.width.y)
			set(ctx, one, "paint", data.paint.x, data.paint.y, data.seed, 0)
			set(ctx, one, "life", 0.001, 0, 0, 0)
		end
	end,
})

engine.ecs.system("atelier.ChangeStrokes", {
	phase = "Update",
	side = "client",
	query = { read = { "atelier.Stroke" }, with = { "aylo.MeshRenderer" } },
	components = { read = { "atelier.Falls" } },
	calls = { "aylo.shader.setInstanceValue" },
	after = { "atelier.ShowStrokes" },
	run = function(ctx)
		local dt = ctx.time.delta
		-- Only the last length of a stroke still paints itself in: the ones before it are done, or a gap would show
		-- between one that is not and the next.
		local last = {}
		for _, one in changing do
			if one.seed then
				last[one.seed] = math.max(last[one.seed] or 0, one.from)
			end
		end
		local alive = {}
		for entity, data in ctx.query do
			local one, falls = changing[entity.bits], ctx:has(entity, "atelier.Falls")
			if falls and not one then
				one = { entity = entity, material = materials[data.colour] or materials[rules.left], age = 1, fall = 0 }
				changing[entity.bits] = one
			end
			if one then
				alive[entity.bits] = true
				one.age += dt
				if falls then
					one.fall = math.min(1, one.fall + dt / rules.airFall)
				end
				local passed = one.seed and one.from < last[one.seed]
				local painted = if passed then 1 else math.min(1, one.age / paintInTime)
				set(ctx, one, "life", painted, one.fall, 0, 0)
				if painted >= 1 and not falls then
					changing[entity.bits] = nil
				end
			end
		end
		for bits, one in changing do
			if not alive[bits] and one.age > 0 then
				changing[bits] = nil
			end
		end
	end,
})
