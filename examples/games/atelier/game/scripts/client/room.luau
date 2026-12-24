-- The atelier itself: one model (assets/models/room.glb, 9 by 9 metres, 4.2 high, its faces turned inward) whose
-- parts, in the file's order: Floor, Wall, Ceiling, Trim (skirting boards, beams) and Frame (the window in the back
-- wall). Regenerating the model with its parts in another order means changing the list below.
local room = engine.assets.mesh("models/room.glb")

local wall = engine.assets.material("materials/wall.material")

-- One material per part, in the order of the file (as assets/models/room.glb lists them).
local materials = {
	engine.assets.material("materials/floor.material"), -- Floor
	wall, -- Wall
	engine.assets.material("materials/ceiling.material"), -- Ceiling
	engine.assets.material("materials/trim.material"), -- Trim
	engine.assets.material("materials/frame.material"), -- Frame
}

engine.ecs.system("atelier.SpawnRoom", {
	phase = "Startup",
	side = "client",
	query = {},
	run = function(ctx)
		ctx.commands:spawn({
			["aylo.Transform3D"] = {},
			["aylo.MeshRenderer"] = { mesh = room, material = wall, materials = materials },
		})
	end,
})
