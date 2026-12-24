-- What lies about the atelier: the easel with our canvas (a red and blue "A" daubed on it), and pots of paint, one of
-- them knocked over, its paint spreading on the floor.
local surfaces = require("@scripts/shared/surfaces")
local quat = engine.math.quat

local handpainted = engine.assets.shader("shaders/handpainted.glsl")
local label = engine.assets.shader("shaders/label.glsl")

local easel = engine.assets.mesh("models/easel.glb")
local pot = engine.assets.mesh("models/paint_pot.glb")
local puddle = engine.assets.mesh("models/paint_puddle.glb")

local wood = engine.assets.material("materials/easel.material")
local tin = engine.assets.material("materials/tin.material")
local canvas = engine.assets.material("materials/canvas.material")
local canvasSide = engine.assets.material("materials/canvas_side.material")

-- One material per paint colour, painted by hand (shaders/handpainted.glsl) from the colour (sRGB): the paint shines,
-- wet. Each pot's label shows a band of its paint. The paint inside a standing pot faces the sun straight on: it has
-- no highlight and no gloss, which would wash it out to white.
local colours = {
	blue = { x = 0.12, y = 0.52, z = 0.78 },
	red = { x = 0.81, y = 0.23, z = 0.17 },
	ochre = { x = 0.78, y = 0.52, z = 0.16 },
}
local paints = {}
local potPaints = {}
local labels = {}
for name, colour in colours do
	paints[name] = engine.assets.material({
		name = "atelier.paint." .. name,
		shader = handpainted,
		values = { baseColor = colour, gloss = 0.08, rim = 0.0, bake = 0.0, warmth = 0, strokeScale = 40, groundShade = 0.0 },
	})
	potPaints[name] = engine.assets.material({
		name = "atelier.potPaint." .. name,
		shader = handpainted,
		values = { baseColor = { x = colour.x * 0.85, y = colour.y * 0.85, z = colour.z * 0.85 }, gloss = 0.0, highlight = 0.0, rim = 0.0, bake = 0.0, warmth = 0, strokeScale = 40, groundShade = 0.0 },
	})
	labels[name] = engine.assets.material({
		name = "atelier.label." .. name,
		shader = label,
		values = { paintColor = colour },
	})
end

-- The pots are big ones, 25 cm across (the model is 17).
local potScale = 1.5
local potSize = vector.create(potScale, potScale, potScale)

-- Where the pot lying on its side points its mouth: toward the front right, so the spill shows.
local spillYaw = quat.fromEuler(0, math.rad(35), 0)
local spillFrom = vector.create(1.05, 0, -0.55)
local spillDirection = quat.rotate(spillYaw, vector.create(1, 0, 0))

-- Each prop: its model, the material of each of its parts in the order of the file (named as Blender names the
-- part's material), and its place. Regenerating a model with its parts in another order means changing its list.
local props = {
	{
		mesh = easel,
		materials = { wood, canvas, canvasSide }, -- Wood, Canvas, CanvasSide
		transform = surfaces.easel,
	},
	{
		mesh = pot,
		materials = { tin, labels.red, potPaints.red, tin }, -- Tin, Label, Paint, the handle's Tin
		transform = { position = vector.create(-1.3, 0, -0.85), rotation = quat.fromEuler(0, math.rad(40), 0), scale = potSize },
	},
	{
		mesh = pot,
		materials = { tin, labels.ochre, potPaints.ochre, tin }, -- Tin, Label, Paint, the handle's Tin
		transform = { position = vector.create(-1.1, 0, -1.15), rotation = quat.fromEuler(0, math.rad(-70), 0), scale = potSize },
	},
	{
		-- On its side: its up (+Y) turned to +X, then the whole pot turned to the front right.
		mesh = pot,
		materials = { tin, labels.blue, paints.blue, tin }, -- Tin, Label, Paint, the handle's Tin
		transform = {
			position = spillFrom + vector.create(0, 0.088 * potScale, 0),
			rotation = quat.multiply(spillYaw, quat.fromEuler(0, 0, math.rad(-90))),
			scale = potSize,
		},
	},
	{
		-- The paint, from the pot's mouth (15.8 cm from its bottom in the model), a few millimetres over the floor.
		mesh = puddle,
		materials = { paints.blue }, -- Paint
		transform = {
			position = spillFrom + spillDirection * (0.158 * potScale) + vector.create(0, 0.003, 0),
			rotation = spillYaw,
			scale = potSize,
		},
	},
}

engine.ecs.system("atelier.SpawnProps", {
	phase = "Startup",
	side = "client",
	query = {},
	run = function(ctx)
		for _, prop in props do
			ctx.commands:spawn({
				["aylo.Transform3D"] = prop.transform,
				["aylo.MeshRenderer"] = { mesh = prop.mesh, material = wood, materials = prop.materials },
			})
		end
	end,
})
