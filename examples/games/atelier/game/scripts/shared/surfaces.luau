-- What the brushes can paint: the floor, the walls the camera sees, the canvas on the easel, and the air in front of the
-- mannequin. Both sides use it: a client finds what is under the cursor, the server keeps the brush on it.
--
-- A surface is a plane: a point `at` on it, its axes `right` and `up`, its `normal` toward the painter, and the limits of
-- the paint along the axes from `at`.
local rules = require("@scripts/shared/rules")
local quat = engine.math.quat

local surfaces = {}

surfaces.air, surfaces.floor, surfaces.back, surfaces.left, surfaces.right, surfaces.canvas = 1, 2, 3, 4, 5, 6

local half, edge = rules.roomHalf, 0.12
local x, y, z = vector.create(1, 0, 0), vector.create(0, 1, 0), vector.create(0, 0, 1)

local planes = {
	[surfaces.floor] = { at = vector.create(0, 0, 0), right = x, up = -z, normal = y, limits = { half - edge, half - edge } },
	[surfaces.back] = { at = vector.create(0, 1.6, -half), right = x, up = y, normal = z, limits = { half - edge, 1.45 } },
	[surfaces.left] = { at = vector.create(-half, 1.6, 0), right = -z, up = y, normal = x, limits = { half - edge, 1.45 } },
	[surfaces.right] = { at = vector.create(half, 1.6, 0), right = z, up = y, normal = -x, limits = { half - edge, 1.45 } },
}

-- The canvas on the easel (the node of models/easel.glb), where the scene puts the easel (behaviours/easel.luau).
local easelAt = vector.create(0, 0, 0)

function surfaces.placeEasel(position: vector, rotation)
	local lean = quat.multiply(rotation, { x = -0.0645926, y = 0, z = 0, w = 0.9979118 })
	easelAt = position
	planes[surfaces.canvas] = {
		at = position + quat.rotate(rotation, vector.create(0, 0.79, -0.0277)) + quat.rotate(lean, vector.create(0, 0.41, 0.0155)),
		right = quat.rotate(lean, x),
		up = quat.rotate(lean, y),
		normal = quat.rotate(lean, z),
		limits = { 0.26, 0.36 },
	}
end
surfaces.placeEasel(easelAt, quat.fromEuler(0, 0, 0)) -- until the scene is there

-- Where the easel stands, on the floor.
function surfaces.easel(): vector
	return easelAt
end

-- A surface; the air's is the upright plane at `depth` (its z), facing the camera.
function surfaces.plane(kind: number, depth: number?)
	if kind == surfaces.air then
		return { at = vector.create(0, 1.6, depth or 0), right = x, up = y, normal = z, limits = { half - 0.3, 1.45 } }
	end
	return planes[kind]
end

-- Where a point is on a surface, along its axes, kept within its limits; and back.
function surfaces.flatten(plane, point: vector): (number, number)
	local from = point - plane.at
	local limits = plane.limits
	return math.clamp(vector.dot(from, plane.right), -limits[1], limits[1]), math.clamp(vector.dot(from, plane.up), -limits[2], limits[2])
end

function surfaces.point(plane, u: number, v: number): vector
	return plane.at + plane.right * u + plane.up * v
end

-- How far along a ray it meets a surface, and where; nil when it goes away from it.
function surfaces.meet(plane, from: vector, direction: vector): (number?, vector?)
	local toward = -vector.dot(direction, plane.normal)
	if toward < 0.001 then
		return nil, nil
	end
	local distance = vector.dot(from - plane.at, plane.normal) / toward
	if distance <= 0 then
		return nil, nil
	end
	return distance, from + direction * distance
end

-- The shoulder of an arm (rules.left or rules.right) of a mannequin.
function surfaces.shoulder(position: vector, yaw: number, side: number): vector
	return position + vector.create(0, 1.33, 0) + rules.leftOf(yaw) * (if side == rules.left then 0.16 else -0.16)
end

-- The nearest point of a surface a brush reaches from a shoulder; nil when the surface is out of reach.
function surfaces.reach(plane, point: vector, shoulder: vector): vector?
	local u, v = surfaces.flatten(plane, point)
	local away = math.abs(vector.dot(shoulder - plane.at, plane.normal))
	if away > rules.brushReach - 0.05 then
		return nil
	end
	local target = surfaces.point(plane, u, v)
	local foot = shoulder - plane.normal * vector.dot(shoulder - plane.at, plane.normal)
	local radius = math.sqrt(rules.brushReach * rules.brushReach - away * away)
	local from = target - foot
	local distance = vector.magnitude(from)
	return if distance > radius then foot + from * (radius / distance) else target
end

return surfaces
