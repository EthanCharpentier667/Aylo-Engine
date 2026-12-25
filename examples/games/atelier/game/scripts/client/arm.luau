-- The arm that paints. While the bristles of a brush are at a surface (the server says where: atelier.Painter's `tip`),
-- the arm leaves its clip: an IK brings the hand where it holds the brush best, the chest and the head turn toward the
-- paint. client/painter.luau lays the brush from the hand to the bristles.
local rules = require("@scripts/shared/rules")
local surfaces = require("@scripts/shared/surfaces")
local latest = require("@scripts/client/latest")
local quat = engine.math.quat

local arm = {}

-- The bones it moves (actors/mannequin.actor exposes them).
local hands = { [rules.left] = "Hand.L", [rules.right] = "Hand.R" }
arm.fist = vector.create(0, 0.07, 0) -- the middle of the fist, in the hand's axes

local longest = 1.46 -- metres from the fist to the bristles, the brush held by its end; nearer, it slides in the fist
local armLength = 0.69
local tipRate = 26 -- per second
-- How fast the arm goes to the paint and comes back from it: it starts gently and ends gently, whatever the frame rate (a
-- critically damped spring).
local raiseRate, lowerRate = 34, 15

-- By mannequin (its entity's bits): the side that paints, how much the arm follows the brush, and the bristles.
local reaching = {}

-- What a mannequin's arm does: { side, weight, tip }, or nil.
function arm.of(bits)
	return reaching[bits]
end

-- Where the hand goes for the bristles to be at `tip`.
local function handFor(tip: vector, position: vector, yaw: number, side: number): vector
	local out = rules.leftOf(yaw) * (if side == rules.left then 1 else -1)
	local shoulder = surfaces.shoulder(position, yaw, side)
	local ahead = rules.forward(yaw)
	-- In front of the shoulder, a little low and out; and it goes along with the bristles.
	local natural = shoulder + ahead * 0.3 + out * 0.14 - vector.create(0, 0.22, 0)
	natural += (tip - (shoulder + ahead * 1.4)) * 0.2
	local to = tip - natural
	local distance = vector.magnitude(to)
	local hand = if distance > longest then tip - to * (longest / distance) else natural
	local from = hand - shoulder
	local far = vector.magnitude(from)
	return if far > armLength then shoulder + from * (armLength / far) else hand
end

engine.ecs.system("atelier.ReachWithBrush", {
	phase = "Update",
	side = "client",
	query = { read = { "atelier.Painter" } },
	components = { read = { "aylo.GlobalTransform3D" }, write = { "aylo.TwoBoneIK", "aylo.LookAt" } },
	calls = { "aylo.animation.bone" },
	after = { "atelier.MovePainters", "atelier.PlantFeet" },
	run = function(ctx)
		local dt = ctx.time.delta
		for painter, data in ctx.query do
			data = latest.of(painter, data)
			local mine = reaching[painter.bits]
			if data.brush ~= rules.away and (not mine or mine.side ~= data.side) then
				if mine then -- the other arm: this one lets go at once
					local other = engine.animation.bone(ctx, painter, hands[mine.side])
					local ik = other and ctx:get(other, "aylo.TwoBoneIK")
					if ik then
						ik.weight = 0
					end
				end
				mine = { side = data.side, weight = 0, speed = 0, tip = nil }
				reaching[painter.bits] = mine
			end
			if not mine then
				continue
			end

			local at = data.brush ~= rules.away
			local goal, rate = if at then 1 else 0, if at then raiseRate else lowerRate
			local away = mine.weight - goal
			local pull = (mine.speed + rate * away) * dt
			local fades = math.exp(-rate * dt)
			mine.speed = (mine.speed - rate * pull) * fades
			mine.weight = math.clamp(goal + (away + pull) * fades, 0, 1)
			if at then
				local tip = rules.vec(data.tip)
				mine.tip = if mine.tip then mine.tip + (tip - mine.tip) * (1 - math.exp(-tipRate * dt)) else tip
			elseif mine.weight < 0.01 then
				mine.weight, mine.speed = 0, 0
			end

			local position = rules.vec(data.position)
			local out = rules.leftOf(data.yaw) * (if mine.side == rules.left then 1 else -1)
			local hand = engine.animation.bone(ctx, painter, hands[mine.side])
			local global = hand and ctx:get(hand, "aylo.GlobalTransform3D")
			if hand and global and mine.tip then
				local wrist = handFor(mine.tip, position, data.yaw, mine.side) - quat.rotate(global.rotation, arm.fist)
				local pole = position + vector.create(0, 0.85, 0) + out * 0.75 - rules.forward(data.yaw) * 0.25
				local ik = ctx:get(hand, "aylo.TwoBoneIK")
				if ik then
					ik.target, ik.pole, ik.usePole, ik.weight = wrist, pole, true, mine.weight
				else
					ctx.commands:add(hand, "aylo.TwoBoneIK", { target = wrist, pole = pole, usePole = true, weight = mine.weight })
				end
			end
			if mine.tip then
				-- The chest turns (it does not bend: its target is at its height), the head looks at the paint.
				for name, look in { Torso = { height = position.y + 1.07, weight = 0.55, angle = 45 }, Head = { weight = 0.8, angle = 55 } } do
					local bone = engine.animation.bone(ctx, painter, name)
					if bone then
						local target = if look.height then vector.create(mine.tip.x, look.height, mine.tip.z) else mine.tip
						local turned = ctx:get(bone, "aylo.LookAt")
						if turned then
							turned.target, turned.weight = target, look.weight * mine.weight
						else
							ctx.commands:add(bone, "aylo.LookAt", { target = target, weight = 0, maxAngle = math.rad(look.angle) })
						end
					end
				end
			end
			if mine.weight == 0 and not at then
				reaching[painter.bits] = nil
			end
		end
	end,
})

return arm
