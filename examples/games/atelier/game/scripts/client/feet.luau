-- The feet on the floor: while a foot of a walking mannequin carries it, an IK holds that foot where it landed, whatever
-- the body does over it (its speed is not quite the clip's, it turns, it starts and stops), so that no foot slides.
--
-- The clip Walk says when (models/mannequin.animgraph): "plantLeft" as the left foot lands, "liftLeft" as it leaves the
-- floor, the same for the right. In the air a foot follows the clip.
local latest = require("@scripts/client/latest")

local bones = { left = "Foot.L", right = "Foot.R" }
local moments = {
	plantLeft = { foot = "left", plants = true },
	liftLeft = { foot = "left", plants = false },
	plantRight = { foot = "right", plants = true },
	liftRight = { foot = "right", plants = false },
}

-- How fast the IK takes a foot and lets go of it, per second: at once on the floor, more softly into the air.
local takeRate, leaveRate = 40, 14
-- A foot the body leaves too far behind, or turns too much over, is let go before its leg stretches or twists.
local farthest = 0.42 -- metres on the floor, from the body to the foot
local mostTurn = math.rad(50)

-- By mannequin (its entity's bits), each foot: where it is planted (nil in the air), the body's yaw then, and how much
-- the IK holds it.
local feet = {}

local function flat(v: vector): vector
	return vector.create(v.x, 0, v.z)
end

engine.ecs.system("atelier.PlantFeet", {
	phase = "Update",
	side = "client",
	query = { read = { "atelier.Painter" } },
	events = { read = { "aylo.AnimationMarker" } },
	components = { read = { "aylo.GlobalTransform3D" }, write = { "aylo.TwoBoneIK" } },
	calls = { "aylo.animation.bone" },
	after = { "atelier.MovePainters" },
	run = function(ctx)
		local landed = {}
		for marker in ctx.events.read("aylo.AnimationMarker") do
			local moment = moments[marker.name]
			if moment then
				local mine = landed[marker.entity.bits] or {}
				mine[moment.foot] = moment.plants
				landed[marker.entity.bits] = mine
			end
		end

		local alive = {}
		for painter, data in ctx.query do
			data = latest.of(painter, data)
			alive[painter.bits] = true
			local mine = feet[painter.bits]
			if not mine then
				mine = { left = { weight = 0 }, right = { weight = 0 } }
				feet[painter.bits] = mine
			end
			local body = vector.create(data.position.x, data.position.y, data.position.z)
			for side, name in bones do
				local foot = mine[side]
				local bone = engine.animation.bone(ctx, painter, name)
				local global = bone and ctx:get(bone, "aylo.GlobalTransform3D")
				if not bone or not global then
					continue
				end

				local moment = landed[painter.bits] and landed[painter.bits][side]
				if moment then
					foot.at, foot.yaw = global.position, data.yaw
				elseif moment == false or not data.walking then
					foot.at = nil
				end
				if foot.at then
					local turned = math.abs((data.yaw - foot.yaw + math.pi) % (2 * math.pi) - math.pi)
					if turned > mostTurn or vector.magnitude(flat(foot.at - body)) > farthest then
						foot.at = nil
					end
				end

				local goal, rate = if foot.at then 1 else 0, if foot.at then takeRate else leaveRate
				foot.weight += (goal - foot.weight) * (1 - math.exp(-rate * ctx.time.delta))
				if foot.weight < 0.005 then
					foot.weight = 0
				end
				local ik = ctx:get(bone, "aylo.TwoBoneIK")
				if ik then
					ik.weight = foot.weight
					if foot.at then
						ik.target = foot.at
					end
				else
					ctx.commands:add(bone, "aylo.TwoBoneIK", { target = global.position, weight = 0 })
				end
			end
		end
		for bits in feet do
			if not alive[bits] then
				feet[bits] = nil
			end
		end
	end,
})
