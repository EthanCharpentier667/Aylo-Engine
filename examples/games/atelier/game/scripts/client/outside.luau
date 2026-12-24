-- What the window shows and lets in: the landscape outside, painted and blurred as if out of focus, and the warm
-- sunbeam crossing the room down to the floor.
local sun = require("@scripts/client/sun")

local landscape = engine.assets.mesh("models/landscape.glb")
local sunbeam = engine.assets.mesh("models/sunbeam.glb")

local landscapeLook = engine.assets.material({
	name = "atelier.landscape",
	shader = engine.assets.shader("shaders/landscape.glsl"),
})
local beamLook = engine.assets.material({
	name = "atelier.sunbeam",
	shader = engine.assets.shader("shaders/sunbeam.glsl"),
	values = { beamDir = { x = sun.direction.x, y = sun.direction.y, z = sun.direction.z } },
})

engine.ecs.system("atelier.SpawnOutside", {
	phase = "Startup",
	side = "client",
	query = {},
	run = function(ctx)
		-- Both models are placed in the room's own axes, at the origin. The landscape stands outside, in the way of the
		-- sun: it must not cast a shadow over the window.
		ctx.commands:spawn({
			["aylo.Transform3D"] = {},
			["aylo.MeshRenderer"] = {
				mesh = landscape,
				material = landscapeLook,
				castShadows = false,
				receiveShadows = false,
			},
		})
		ctx.commands:spawn({
			["aylo.Transform3D"] = {},
			["aylo.MeshRenderer"] = { mesh = sunbeam, material = beamLook, castShadows = false, receiveShadows = false },
		})
	end,
})
