-- What the player points at: the surface under the cursor that the brush reaches (the canvas, the floor, a wall), else
-- the air in front of the mannequin. Sent to the server, which paints there (server/paint.luau).
local rules = require("@scripts/shared/rules")
local surfaces = require("@scripts/shared/surfaces")
local latest = require("@scripts/client/latest")
local quat = engine.math.quat

local screen = { 1280, 720 } -- the view (project.luau, vulkan.virtualResolution)

local mine = nil -- the player's mannequin: what the server sent of it
local locked = nil -- while it paints: the surface the stroke began on, and its depth in the air
local last = nil -- the surface and the depth of the last aim

engine.ecs.system("atelier.KnowMine", {
	phase = "Update",
	side = "client",
	query = { read = { "atelier.Painter", "net.Owner" } },
	calls = { "aylo.replication.localClient" },
	run = function(ctx)
		local me = engine.net.localClient(ctx)
		mine = nil
		for painter, data, owner in ctx.query do
			if me.connected and owner.client == me.client then
				mine = latest.of(painter, data)
			end
		end
	end,
})

local function choose(from: vector, direction: vector, position: vector, yaw: number)
	-- Either arm: the click says later which one paints.
	local shoulder = position + vector.create(0, 1.33, 0)
	local depth = math.max(position.z - rules.airDepth, 0.05 - rules.roomHalf)
	local best, bestDistance, bestPoint = nil, math.huge, nil
	for kind = surfaces.floor, surfaces.canvas do
		local plane = surfaces.plane(kind)
		local distance, point = surfaces.meet(plane, from, direction)
		if distance and point then
			if kind == surfaces.canvas then
				-- Only when the cursor is on it, and it is near; then it wins over what is behind it.
				local u, v = surfaces.flatten(plane, point)
				if vector.magnitude(surfaces.point(plane, u, v) - point) > 0.06 or vector.magnitude(point - shoulder) > rules.brushReach then
					continue
				end
			end
			if distance < bestDistance then
				best, bestDistance, bestPoint = kind, distance, point
			end
		end
	end
	local inAir, airPoint = surfaces.meet(surfaces.plane(surfaces.air, depth), from, direction)
	if best and best ~= surfaces.canvas then
		local near = vector.magnitude(bestPoint - shoulder) <= rules.brushReach + 0.1
		if inAir and (bestDistance > inAir + 0.45 or not near) then
			best, bestPoint = surfaces.air, airPoint
		end
	elseif not best and inAir then
		best, bestPoint = surfaces.air, airPoint
	end
	return best, bestPoint, depth
end

engine.ecs.system("atelier.Aim", {
	phase = "Update",
	side = "client",
	query = { read = { "aylo.Transform3D", "aylo.Camera3D" } },
	resources = { read = { "aylo.UiPointer" } },
	calls = { "aylo.net.sendToServer" },
	after = { "atelier.KnowMine", "atelier.MoveCamera", "atelier.TipStand", "atelier.Float" },
	run = function(ctx)
		if not mine or mine.phase ~= rules.free then
			return
		end
		local at = ctx.resources["aylo.UiPointer"].position
		for _, transform, camera in ctx.query do
			local tall = math.tan(math.rad(camera.fieldOfView) / 2)
			local x = (at.x / screen[1] * 2 - 1) * tall * screen[1] / screen[2]
			local y = (1 - at.y / screen[2] * 2) * tall
			local direction = vector.normalize(quat.rotate(transform.rotation, vector.create(x, y, -1)))
			local from = transform.position

			-- A stroke stays on the surface it began on.
			if mine.brush == rules.away then
				locked = nil
			elseif not locked then
				locked = last
			end
			local surface, point, depth
			if locked then
				surface, depth = locked.surface, locked.depth
				local _, met = surfaces.meet(surfaces.plane(surface, depth), from, direction)
				point = met
			else
				surface, point, depth = choose(from, direction, rules.vec(mine.position), mine.yaw)
				if surface then
					last = { surface = surface, depth = depth }
				end
			end
			if surface and point then
				engine.net.sendToServer(ctx, "atelier.Aim", { surface = surface, x = point.x, y = point.y, z = point.z })
			end
			break
		end
	end,
})
