-- The splats of paint the server sends: one of three splat models, lying on the floor or flat on a wall, in the
-- colour of the brush, wet and glossy.
local rules = require("@scripts/shared/rules")
local quat = engine.math.quat

local models = {
	[0] = engine.assets.mesh("models/splat_0.glb"),
	[1] = engine.assets.mesh("models/splat_1.glb"),
	[2] = engine.assets.mesh("models/splat_2.glb"),
}

local handpainted = engine.assets.shader("shaders/handpainted.glsl")
local function wet(name: string, colour)
	return engine.assets.material({
		name = "atelier.splat." .. name,
		shader = handpainted,
		values = { baseColor = colour, gloss = 0.25, rim = 0.0, bake = 0.2, warmth = 0, strokeScale = 40, groundShade = 0.0 },
	})
end
local materials = {
	[rules.left] = wet("blue", { x = 0.12, y = 0.52, z = 0.78 }),
	[rules.right] = wet("red", { x = 0.81, y = 0.23, z = 0.17 }),
}

-- The models lie on the floor (their top is +Y): a wall's splat is turned up to face out of the wall.
local function orientation(normal: vector, spin: number)
	local around = quat.fromEuler(0, spin, 0)
	if normal.y > 0.5 then
		return around
	end
	local facing = quat.fromEuler(0, math.atan2(normal.x, normal.z), 0)
	return quat.multiply(facing, quat.multiply(quat.fromEuler(math.rad(90), 0, 0), around))
end

engine.ecs.system("atelier.ShowSplats", {
	phase = "Update",
	side = "client",
	query = { read = { "atelier.Splat" }, without = { "aylo.MeshRenderer" } },
	run = function(ctx)
		for splat, data in ctx.query do
			ctx.commands:add(splat, "aylo.Transform3D", {
				position = rules.vec(data.position),
				rotation = orientation(rules.vec(data.normal), data.spin),
				scale = vector.create(data.size, data.size, data.size),
			})
			ctx.commands:add(splat, "aylo.MeshRenderer", {
				mesh = models[data.variant] or models[0],
				material = materials[data.colour] or materials[rules.left],
				castShadows = false,
			})
		end
	end,
})
