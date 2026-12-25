-- The workshop's numbers, and the layers of its colliders (the files of assets/ write the layers as numbers).
local rules = {}

-- What a collider is (its layer). A zone only looks at the last two (mask = 6): the floor is always there.
rules.layers = { level = 1, things = 2, players = 4 }

rules.walkSpeed = 2 -- metres per second; the clip's pace is in models/mannequin.animgraph
rules.turnSpeed = 12 -- how fast it turns toward where it walks
rules.gravity = -20 -- metres per second squared: more than the world's, a jump feels better heavy
rules.jumpSpeed = 5.2 -- metres per second
rules.airborneAfter = 0.2 -- seconds off the ground before it falls: a step down of the stairs takes 0.14
rules.stepHeight = 0.28 -- the stairs are 0.2 high
rules.weight = 300 -- newtons, on what it stands on: the planks of the bridge bend
rules.push = 220 -- newtons, on what it walks into

rules.throwDelay = 0.22 -- seconds into the clip StrikeRight, when the arm is out
rules.throwSpeed = 8.5 -- metres per second, ahead
rules.throwLift = 2.2 -- metres per second, up
rules.ballLife = 12 -- seconds
rules.maxBalls = 16 -- the oldest go past this
rules.maxSplats = 150
rules.colours = 3 -- red, blue, ochre (client/paint.luau)

-- The mannequin faces +Z when its yaw is 0.
function rules.forward(yaw: number): vector
	return vector.create(math.sin(yaw), 0, math.cos(yaw))
end

-- A vec3 field (a table) as a vector, and back.
function rules.vec(t): vector
	return vector.create(t.x, t.y, t.z)
end

function rules.tbl(v: vector)
	return { x = v.x, y = v.y, z = v.z }
end

return rules
