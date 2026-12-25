-- The Atelier's rules, the same on both sides: the room's size, the mannequin's speeds and the length of its moves.
-- The times match the clips of assets/models/mannequin_rigged.glb (made in Blender, 24 frames a second).
local rules = {}

-- The room: 9 by 9 metres around the origin. The mannequin keeps this far from the walls, and from the stand's rod.
rules.roomHalf = 4.5
rules.wallMargin = 0.35
-- The camera stands on the front side (+Z), inside the room: the mannequin stays this far from that wall, which is never
-- seen, so that the camera keeps its distance.
rules.frontMargin = 2.3
rules.standRadius = 0.45

-- The phases of the mannequin: the opening cutscene, then the player has it.
rules.onStand = 0 -- hung on its stand, lifeless (clip OnStand)
rules.awakening = 1 -- it wakes, struggles off the rod, falls, gets up and looks at itself (clip Awaken)
rules.pickingUp = 2 -- it takes its two brushes off the floor and puts them on its back (clip PickUp)
rules.free = 3

rules.onStandTime = 1.5 -- seconds on the stand before it wakes up

-- Off the stand (clip AwakenTopple): still for a long while (the camera shakes, dust rises round it), it stirs,
-- struggles a little, tips the stand over with it; its feet hit the floor and its weight carries it onto its hands and
-- knees while the stand swings back and slams down; it gets up on one knee, then to its feet, and looks at itself. The
-- clip carries the body (root motion): it ends ahead of the stand, a little to its right. Its moments, in seconds:
-- `jolts` shake the camera (and how much), `tilt` tips the stand (degrees forward about its base's front edge, back
-- about its back edge below 0). The dust it raises is in the clip's markers (models/mannequin.animgraph).
local f = 1 / 24
rules.awaken = {
	length = 312 * f,
	off = 132 * f, -- its feet hit the floor
	down = 156 * f, -- on all fours
	standing = 212 * f, -- on its feet
	looking = 238 * f, -- it looks at its hands
	jolts = {
		{ 40 * f, 0.006 },
		{ 45 * f, 0.005 },
		{ 84 * f, 0.005 },
		{ 94 * f, 0.006 },
		{ 104 * f, 0.007 },
		{ 113 * f, 0.01 },
		{ 132 * f, 0.02 },
		{ 139 * f, 0.06 }, -- it slams on the floor
		{ 143 * f, 0.035 },
		{ 146 * f, 0.01 },
	},
	-- As the clip was made for it (STAND_TILT3 of the Blender script): faster and faster over, held on the floor,
	-- faster and faster back, a slam and two small rocks. Drawn on a smooth curve (behaviours/stand.luau).
	tilt = {
		{ 0, 0 }, { 80 * f, 0 }, { 84 * f, 2 }, { 89 * f, -2 }, { 94 * f, 3 }, { 99 * f, -3 }, { 104 * f, 3 },
		{ 109 * f, -4 }, { 113 * f, -1 }, { 117 * f, 3 }, { 121 * f, 11 }, { 125 * f, 23 }, { 128 * f, 35 },
		{ 130 * f, 43 }, { 132 * f, 50 }, { 135 * f, 50 }, { 138 * f, 41 }, { 141 * f, 20 }, { 143 * f, -7 },
		{ 146 * f, 3 }, { 149 * f, -1.5 }, { 153 * f, 0 },
	},
}
rules.awakenTime = rules.awaken.length

-- Between two moments of the clip, the physics have the body (server/main.luau, atelier.Fall): it falls limp from the
-- stand and ends flat on the floor, where the clip waits for it (blend/anim8.py), then pushes itself up. The clip runs on
-- under the fall, slowly once the stand has settled, so that it lies there for a moment; and it gets up with effort.
-- `rates` make the fall: the stand hangs on its edge, tipping slowly, then goes all at once.
rules.fall = {
	from = 131 * f,
	to = 156 * f,
	blend = 0.5, -- seconds from where it lies to the clip
	velocity = { x = 0, y = -4, z = 2.2 }, -- metres per second, as the stand throws it
	-- At a time of the clip, how fast it runs; in between, from one to the next.
	rates = {
		{ 105 * f, 1 }, { 111 * f, 0.5 }, { 121 * f, 0.5 }, { 125 * f, 1.2 }, { 128 * f, 1.9 }, { 148 * f, 1.9 },
		{ 150 * f, 0.35 }, { 160 * f, 0.35 }, { 165 * f, 0.65 }, { 175 * f, 0.65 }, { 180 * f, 1 },
	},
}

-- How fast the clip of the exit runs at a time of it.
function rules.awakenRate(time: number): number
	local rates = rules.fall.rates
	if time <= rates[1][1] then
		return rates[1][2]
	end
	for i = 2, #rates do
		local from, to = rates[i - 1], rates[i]
		if time < to[1] then
			return from[2] + (to[2] - from[2]) * (time - from[1]) / (to[1] - from[1])
		end
	end
	return rates[#rates][2]
end
-- Picking up the brushes (clip PickUp): it turns around to them, crouches, takes them and puts them on its back; the
-- clip carries the body too, and ends facing the stand. The hands close on the brushes and let go of them on the back
-- at these times (as the clip's markers, for the dust): a client moves the brushes by them.
rules.pickUpTime = 124 * f
rules.pickUpGrab = { blue = 44 * f, red = 48 * f }
rules.pickUpRelease = { blue = 90 * f, red = 108 * f }

rules.walkSpeed = 1.1 -- metres per second, what the clip Walk covers
rules.turnSpeed = 10 -- how fast it turns toward where it walks

-- What it is doing with its brushes, when free: an action, on a side.
rules.none = 0
rules.drawStrike = 1 -- takes the brush of the side off its back and paints with it (DrawStrikeLeft, DrawStrikeRight)
rules.strike = 2 -- paints with the brush in hand (StrikeLeft, StrikeRight)
rules.sheathe = 3 -- puts the brushes back on its back (SheatheLeft, SheatheRight, SheatheBoth)

rules.left = 1 -- the blue brush, in the left hand, on the left click
rules.right = 2 -- the red brush, in the right hand, on the right click
rules.both = 3

-- The brushes' clips, in seconds: the server acts on their markers (the hand closes on the brush, the hands let go:
-- models/mannequin.animgraph), a client moves the brushes by these times, the same. From `ready` on, the arm leaves the
-- clip and follows the brush (client/arm.luau), as long as the player paints (server/paint.luau).
rules.drawGrab = 7 / 24 -- the hand closes on the brush's handle, over the shoulder
rules.drawReady = 15 / 24 -- the brush has come over the shoulder
rules.strikeReady = 4 / 24
rules.sheatheTime = 28 / 24
rules.sheatheRelease = 16 / 24 -- the hands let go of the brushes on the back
rules.brushesBackAfter = 2.5 -- seconds without a strike, standing still, before it puts its brushes back

-- The brush that paints: away from any surface, held up near one, or touching it.
rules.away, rules.near, rules.touching = 0, 1, 2

rules.brushReach = 2.0 -- metres from the shoulder to the farthest point the bristles reach
rules.airDepth = 1.45 -- how far ahead the paint hangs in the air, when no surface is near enough
rules.airHold = 3.5 -- seconds it hangs there, then it runs down
rules.airFall = 1.3 -- seconds it takes to
rules.sweepTime = 0.28 -- how long the stroke of a short click lasts; held down, the brush follows the cursor

rules.maxStrokes = 700 -- lengths of stroke: the oldest ones go past this
rules.maxSplats = 400 -- the oldest ones go past this

-- The mannequin faces +Z when its yaw is 0; its left is +X.
function rules.forward(yaw: number): vector
	return vector.create(math.sin(yaw), 0, math.cos(yaw))
end

function rules.leftOf(yaw: number): vector
	return vector.create(math.cos(yaw), 0, -math.sin(yaw))
end

-- A vec3 field (a table) as a vector, and back.
function rules.vec(t): vector
	return vector.create(t.x, t.y, t.z)
end

function rules.tbl(v: vector)
	return { x = v.x, y = v.y, z = v.z }
end

return rules
