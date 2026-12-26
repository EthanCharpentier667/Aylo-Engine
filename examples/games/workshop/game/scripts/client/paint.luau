-- The paint: the balls in their colour, and the splats they leave, flat on whatever they hit.
local rules = require("@scripts/shared/rules")
local quat = engine.math.quat

local handpainted = engine.assets.shader("shaders/handpainted.glsl")
local colours = {}
for index, colour in { { x = 0.81, y = 0.23, z = 0.17 }, { x = 0.12, y = 0.52, z = 0.78 }, { x = 0.86, y = 0.62, z = 0.22 } } do
	colours[index - 1] = engine.assets.material({
		name = `workshop.paint.{index}`,
		shader = handpainted,
		values = { baseColor = colour, gloss = 0.25, rim = 0.0, bake = 0.2, warmth = 0, strokeScale = 40, groundShade = 0.0 },
	})
end

local models = {
	[0] = engine.assets.mesh("models/splat_0.glb"),
	[1] = engine.assets.mesh("models/splat_1.glb"),
	[2] = engine.assets.mesh("models/splat_2.glb"),
}

-- Its file gives every ball the same model and material; the colour comes with the ball.
engine.ecs.system("workshop.ColourBalls", {
	phase = "Update",
	side = "client",
	query = { read = { "workshop.Ball" }, write = { "aylo.MeshRenderer" } },
	run = function(ctx)
		for _, ball, renderer in ctx.query do
			local colour = colours[ball.colour] or colours[0]
			if renderer.material ~= colour then
				renderer.material = colour
			end
		end
	end,
})

-- The splat models lie on the floor: their top (+Y) turns to the normal of the surface, by the shortest way.
local function orientation(normal: vector, spin: number)
	local around = quat.fromEuler(0, spin, 0)
	local axis = vector.cross(vector.create(0, 1, 0), normal)
	if vector.magnitude(axis) < 0.001 then
		return if normal.y > 0 then around else quat.multiply(quat.fromEuler(math.pi, 0, 0), around)
	end
	return quat.multiply(quat.fromAxisAngle(vector.normalize(axis), math.acos(math.clamp(normal.y, -1, 1))), around)
end

engine.ecs.system("workshop.ShowSplats", {
	phase = "Update",
	side = "client",
	query = { read = { "workshop.Splat" }, without = { "aylo.MeshRenderer" } },
	run = function(ctx)
		for splat, data in ctx.query do
			local normal = rules.vec(data.normal)
			ctx.commands:add(splat, "aylo.Transform3D", {
				position = rules.vec(data.position) + normal * 0.004, -- just off the surface
				rotation = orientation(normal, data.spin),
				scale = vector.create(data.size, data.size, data.size),
			})
			ctx.commands:add(splat, "aylo.MeshRenderer", {
				mesh = models[data.variant] or models[0],
				material = colours[data.colour] or colours[0],
				castShadows = false,
			})
		end
	end,
})
