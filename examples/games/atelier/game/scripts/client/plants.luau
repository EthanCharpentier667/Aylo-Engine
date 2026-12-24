-- The plants that make the atelier warm: a big one in each back corner, a hanging pothos from each beam, small pots on
-- the window sill and by the easel, and pots of flowers in the atelier's red and blue. Their models' parts: Pot and Soil
-- (terracotta and earth), Stem, Leaf, then Rope for the hanging one and Flower for the flowering one, in that order
-- in their files. Regenerating a model with its parts in another order means changing its list below.
local quat = engine.math.quat

local big = engine.assets.mesh("models/plant_big.glb")
local hanging = engine.assets.mesh("models/plant_hanging.glb")
local small = engine.assets.mesh("models/plant_small.glb")
local flowering = engine.assets.mesh("models/plant_flowers.glb")

local terracotta = engine.assets.material("materials/terracotta.material")
local soil = engine.assets.material("materials/soil.material")
local stem = engine.assets.material("materials/stem.material")
local leaf = engine.assets.material("materials/leaf.material")
local rope = engine.assets.material("materials/rope.material")

-- The blossoms, painted by hand in the colour of each pot (sRGB).
local function blossoms(name, r, g, b)
	return engine.assets.material({
		name = "atelier.flower." .. name,
		shader = engine.assets.shader("shaders/handpainted.glsl"),
		values = { baseColor = { x = r, y = g, z = b }, rim = 0.5, dabs = 0.3, warmth = 0.3, strokeScale = 60, groundShade = 0 },
	})
end
local red = blossoms("red", 0.9, 0.28, 0.22)
local blue = blossoms("blue", 0.25, 0.5, 0.9)

-- One material per part, in the order of each file.
local common = { terracotta, soil, stem, leaf } -- Pot, Soil, Stem, Leaf
local withRope = { terracotta, soil, stem, leaf, rope }
local withRed = { terracotta, soil, stem, leaf, red }
local withBlue = { terracotta, soil, stem, leaf, blue }

local function place(x, y, z, yaw, scale)
	return {
		position = vector.create(x, y, z),
		rotation = quat.fromEuler(0, math.rad(yaw), 0),
		scale = vector.create(scale, scale, scale),
	}
end

-- The beams' undersides are 3.86 m up, across the room at z = 1.6 and z = -1.6; a hanging plant's hook is 0.95 m over
-- its origin. The window sill's top is 1 m up, its front at z = -4.3.
local plants = {
	{ mesh = big, materials = common, transform = place(3.5, 0, -3.6, 20, 1.15) },
	{ mesh = big, materials = common, transform = place(-3.75, 0, -3.5, 140, 0.95) },
	{ mesh = hanging, materials = withRope, transform = place(2.3, 2.91, -1.6, 0, 1) },
	{ mesh = hanging, materials = withRope, transform = place(-1.2, 2.91, 1.6, 70, 0.9) },
	{ mesh = small, materials = common, transform = place(-2.35, 1.0, -4.42, 0, 1) },
	{ mesh = small, materials = common, transform = place(-1.3, 1.0, -4.42, 110, 0.85) },
	{ mesh = small, materials = common, transform = place(-2.55, 0, -0.75, 30, 1.6) },
	{ mesh = flowering, materials = withRed, transform = place(-1.75, 1.0, -4.4, 40, 0.9) },
	{ mesh = flowering, materials = withRed, transform = place(-2.3, 0, 0.1, 0, 1.4) },
	{ mesh = flowering, materials = withBlue, transform = place(2.75, 0, -3.1, 200, 1.3) },
}

engine.ecs.system("atelier.SpawnPlants", {
	phase = "Startup",
	side = "client",
	query = {},
	run = function(ctx)
		for _, plant in plants do
			ctx.commands:spawn({
				["aylo.Transform3D"] = plant.transform,
				["aylo.MeshRenderer"] = { mesh = plant.mesh, material = terracotta, materials = plant.materials },
			})
		end
	end,
})
