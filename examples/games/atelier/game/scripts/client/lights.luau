-- The light of the atelier: a low sun through the window of the back wall, laying a patch of light cut by the window's
-- frame across the floor; then, as in the study, a warm softbox on the right, a soft cool fill on the left, and a
-- warm ambient so the shadows stay coloured rather than black.
local quat = engine.math.quat
local sun = require("@scripts/client/sun")

local target = vector.create(0, 1.0, 0)

local function aimedAt(position)
	return { position = position, rotation = quat.lookRotation(target - position) }
end

engine.ecs.system("atelier.SpawnLights", {
	phase = "Startup",
	side = "client",
	query = {},
	run = function(ctx)
		-- The sun, low in the afternoon (client/sun.luau): its patch reaches the mannequin's stand.
		ctx.commands:spawn({
			["aylo.Transform3D"] = { rotation = quat.lookRotation(sun.direction) },
			["aylo.Light3D"] = {
				kind = "directional",
				color = vector.create(1.0, 0.84, 0.62),
				intensity = 14,
				castShadows = true,
				shadowSoftness = 2,
			},
		})
		-- The key: a warm window-sized softbox, high on the right, casting the mannequin's shadow.
		ctx.commands:spawn({
			["aylo.Transform3D"] = aimedAt(vector.create(2.6, 3.0, 1.8)),
			["aylo.Light3D"] = {
				kind = "area",
				color = vector.create(1.0, 0.606, 0.376),
				power = 260,
				size = { x = 1.4, y = 1.4 },
				castShadows = true,
				shadowSoftness = 1.5,
			},
		})
		-- The fill: cool, low on the left.
		ctx.commands:spawn({
			["aylo.Transform3D"] = aimedAt(vector.create(-3.2, 1.4, 1.0)),
			["aylo.Light3D"] = {
				kind = "area",
				color = vector.create(0.55, 0.6, 1.0),
				power = 140,
				size = { x = 1.2, y = 1.2 },
			},
		})
		-- A warm rim from behind, to lift the mannequin off the wall.
		ctx.commands:spawn({
			["aylo.Transform3D"] = { position = vector.create(-1.2, 2.8, -2.6) },
			["aylo.Light3D"] = { kind = "point", color = vector.create(1.0, 0.75, 0.5), power = 180 },
		})
		-- The bounce: the sun's patch on the floor lights the ceiling back, warm and soft, from a box facing up.
		ctx.commands:spawn({
			["aylo.Transform3D"] = {
				position = vector.create(0, 2.6, 0.3),
				rotation = quat.lookRotation(vector.create(0.05, 1, 0.1)),
			},
			["aylo.Light3D"] = {
				kind = "area",
				color = vector.create(1.0, 0.72, 0.48),
				power = 110,
				size = { x = 3.0, y = 3.0 },
			},
		})
		ctx.commands:spawn({
			["aylo.Environment3D"] = {
				ambient = vector.create(0.08, 0.06, 0.045),
				shadowResolution = 2048,
				-- One shadow map of the sun for the whole room, wall to wall. Split in cascades, the map near the
				-- camera is too short to hold the roof: the sun went through it, in a straight band on the floor.
				shadowCascades = 1,
				shadowDistance = 16,
				-- A sky seen through the window, which does not light the room: the lights above do.
				skyGradient = true,
				skyTop = vector.create(0.4, 0.55, 0.9),
				skyHorizon = vector.create(1.0, 0.66, 0.36),
				skyBottom = vector.create(0.55, 0.5, 0.42),
				skyIntensity = 0.9,
				lightingFromSky = false,
			},
		})
	end,
})
