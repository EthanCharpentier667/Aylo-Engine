-- Rotations of a brush: its model stands along +Y, the bristles up, its flat side facing +Z.
local quat = engine.math.quat

local turn = {}

-- The bristles along `direction`, the flat side toward `facing` as much as it can.
function turn.along(direction: vector, facing: vector)
	local y = vector.normalize(direction)
	local z = facing - y * vector.dot(facing, y)
	if vector.magnitude(z) < 0.05 then
		z = vector.create(0.31, 0.2, 0.93) - y * vector.dot(vector.create(0.31, 0.2, 0.93), y)
	end
	return quat.lookRotation(-vector.normalize(z), y)
end

-- The bristles along `direction` for one who faces `ahead`, the flat side up when they point ahead or behind: brought
-- from one direction to another, the brush swings without ever spinning about itself.
function turn.held(direction: vector, ahead: vector)
	local y = vector.normalize(direction)
	local forward = vector.dot(y, ahead)
	return turn.along(y, vector.create(0, 1, 0) * math.max(math.abs(forward), 0.05) - ahead * (y.y * (if forward >= 0 then 1 else -1)))
end

-- The flat side of a brush is the same on both faces: a rotation, or the one half a turn about the brush away, whichever
-- is nearer to `current`.
local half = quat.fromEuler(0, math.pi, 0)
function turn.nearest(rotation, current)
	local other = quat.multiply(rotation, half)
	local function near(q): number
		return math.abs(q.x * current.x + q.y * current.y + q.z * current.z + q.w * current.w)
	end
	return if near(other) > near(rotation) then other else rotation
end

return turn
