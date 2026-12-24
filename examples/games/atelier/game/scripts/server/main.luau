-- The server's gameplay: a mannequin for each player, its opening cutscene, walking, and the strikes that paint the
-- room.
local rules = require("@scripts/shared/rules")
local mannequin = require("@scripts/shared/mannequin")
local paint = require("@scripts/server/paint")
local quat = engine.math.quat

local first = true

-- A mannequin for each player who connects. The first one starts on the stand, in the middle of the room, and comes
-- off it; the others start free, beside it.
engine.ecs.system("atelier.SpawnPainters", {
	phase = "Update",
	query = {},
	run = function(ctx)
		for joined in ctx.events.read("net.ClientConnected") do
			local onStand = first
			first = false
			local position = if onStand then vector.create(0, 0, 0) else vector.create(math.random() * 2 - 1, 0, 1.4)
			local painter = ctx.commands:spawn({
				["atelier.Painter"] = {
					position = rules.tbl(position),
					yaw = 0,
					phase = if onStand then rules.onStand else rules.free,
					phaseTime = 0,
					walking = false,
					action = rules.none,
					side = 0,
					actionTime = 0,
					actions = 0,
					-- One who starts beside the stand has its brushes on its back already.
					blueOut = false,
					redOut = false,
					brush = rules.away,
					tip = rules.tbl(position),
				},
				["atelier.PainterState"] = { played = 0, idle = 0 },
				-- The server plays the graph: the clients' animators follow it.
				["aylo.Animator"] = mannequin.animator(),
				-- Where its ragdoll starts from (atelier.Fall); the clients place theirs by atelier.Painter.
				["aylo.Transform3D"] = { position = position },
				["aylo.Ragdoll"] = {},
			})
			ctx.commands:add(painter, "net.Owner", { client = joined.client })
			ctx.commands:add(painter, "net.PlayerInput", {})
		end
	end,
})

-- The mannequin of a player who leaves goes with them.
engine.ecs.system("atelier.RemovePainters", {
	phase = "Update",
	query = { read = { "net.Owner" }, with = { "atelier.Painter" } },
	run = function(ctx)
		local left = {}
		for gone in ctx.events.read("net.ClientDisconnected") do
			left[gone.client] = true
		end
		for painter, owner in ctx.query do
			if left[owner.client] then
				ctx.commands:despawn(painter)
			end
		end
	end,
})

-- The cutscene: on the stand for a while, then the clip AwakenTopple (it comes to life, struggles, falls off with the
-- stand and gets up), then PickUp, where it turns to its brushes, takes them off the floor and puts them on its back;
-- then the player has it. The clips carry the body (atelier.Animate).
engine.ecs.system("atelier.Cutscene", {
	phase = "FixedUpdate",
	query = { write = { "atelier.Painter" } },
	run = function(ctx)
		for _, painter in ctx.query do
			painter.phaseTime += ctx.time.fixedDelta * (if painter.phase == rules.awakening then rules.awakenRate(painter.phaseTime) else 1)
			if painter.phase == rules.onStand and painter.phaseTime >= rules.onStandTime then
				painter.phase = rules.awakening
				painter.phaseTime = 0
			elseif painter.phase == rules.awakening and painter.phaseTime >= rules.awakenTime then
				painter.phase = rules.pickingUp
				painter.phaseTime = 0
			elseif painter.phase == rules.pickingUp and painter.phaseTime >= rules.pickUpTime then
				painter.phase = rules.free
				painter.phaseTime = 0
			end
		end
	end,
})

-- The room, for the bodies of a ragdoll: the floor, and the walls round it.
engine.ecs.system("atelier.SpawnRoomBodies", {
	phase = "Startup",
	query = {},
	run = function(ctx)
		local size, thick = rules.roomHalf * 2, 1
		local function box(position: vector, extent: vector)
			ctx.commands:spawn({
				["aylo.Transform3D"] = { position = position },
				["aylo.Collider3D"] = { shape = "box", size = extent, friction = 0.8 },
			})
		end
		box(vector.create(0, -thick / 2, 0), vector.create(size + 2 * thick, thick, size + 2 * thick))
		local out = rules.roomHalf + thick / 2
		for _, side in { -1, 1 } do
			box(vector.create(side * out, 2, 0), vector.create(thick, 4, size))
			box(vector.create(0, 2, side * out), vector.create(size, 4, thick))
		end
	end,
})

-- The fall off the stand: limp, the physics' (its bodies are in models/mannequin.animgraph), between the two moments of
-- rules.fall. The clip goes on under it and says where it gets up: the bones go back to it from where they lie. Out of
-- the fall, its ragdoll waits where it stands.
engine.ecs.system("atelier.Fall", {
	phase = "FixedUpdate",
	query = { read = { "atelier.Painter" }, write = { "aylo.Ragdoll", "aylo.Transform3D" } },
	after = { "atelier.Cutscene", "atelier.Brushes", "aylo.Physics.SyncBodies" },
	before = { "aylo.Physics.SyncToPhysics" },
	run = function(ctx)
		for _, painter, ragdoll, transform in ctx.query do
			local falls = painter.phase == rules.awakening
				and painter.phaseTime >= rules.fall.from
				and painter.phaseTime < rules.fall.to
			if falls and not ragdoll.active then
				ragdoll.velocity = rules.vec(rules.fall.velocity)
				ragdoll.blend = rules.fall.blend
			end
			ragdoll.active = falls
			if not falls then
				transform.position = rules.vec(painter.position)
				transform.rotation = quat.fromEuler(0, painter.yaw, 0)
			end
		end
	end,
})

-- Keeps a point on the floor inside the room and off the stand's rod.
local function keepInside(position: vector): vector
	local limit = rules.roomHalf - rules.wallMargin
	local x = math.clamp(position.x, -limit, limit)
	local z = math.clamp(position.z, -limit, rules.roomHalf - rules.frontMargin)
	local distance = math.sqrt(x * x + z * z)
	if distance < rules.standRadius then
		local scale = if distance > 0.001 then rules.standRadius / distance else 0
		x, z = x * scale, if distance > 0.001 then z * scale else rules.standRadius
	end
	return vector.create(x, 0, z)
end

local function wrap(angle: number): number
	return (angle + math.pi) % (2 * math.pi) - math.pi
end

local function turnToward(data, yaw: number, dt: number)
	data.yaw = wrap(data.yaw + wrap(yaw - data.yaw) * math.min(1, rules.turnSpeed * dt))
end

-- Walking: the keys move the mannequin as the camera sees the room (up goes toward the back wall, -Z), and it turns
-- toward where it goes. It walks on while it strikes: its arms play the strike over its legs (the graph's layer).
engine.ecs.system("atelier.Walk", {
	phase = "FixedUpdate",
	query = { write = { "atelier.Painter" }, with = { "net.PlayerInput" } },
	after = { "net.applyInputs", "atelier.Cutscene" },
	run = function(ctx)
		local dt = ctx.time.fixedDelta
		for painter, data in ctx.query do
			data.walking = false
			if data.phase ~= rules.free then
				continue
			end
			local aim = paint.heading(painter, data)
			local move = engine.input.read(ctx, painter, "move").vector
			local direction = vector.create(move.x, 0, -move.y)
			local length = vector.magnitude(direction)
			if length < 0.2 then
				if aim then
					turnToward(data, aim, dt)
				end
				continue
			end
			direction /= math.max(length, 1)
			data.position = rules.tbl(keepInside(rules.vec(data.position) + direction * rules.walkSpeed * dt))
			local wanted = math.atan2(direction.x, direction.z)
			if aim then -- painting as it walks, it keeps facing what it paints, give or take what its waist turns
				wanted = aim + math.clamp(wrap(wanted - aim), -math.rad(70), math.rad(70))
			end
			turnToward(data, wanted, dt)
			data.walking = true
		end
	end,
})

-- Starts an action on a side.
local function start(data, action: number, side: number)
	data.action = action
	data.side = side
	data.actionTime = 0
	data.actions += 1
end

-- The brushes: a click on a side takes that brush off the back first, if it is there, then paints with it (server/
-- paint.luau): a sweep for a short click, whatever the cursor draws while it is held down. After a while without
-- painting, standing still, the mannequin puts the brushes it holds back on its back (Sheathe). The grab and the release
-- wait for the clip's markers (atelier.BrushMoments).
engine.ecs.system("atelier.Brushes", {
	phase = "FixedUpdate",
	query = { write = { "atelier.Painter", "atelier.PainterState" }, with = { "net.PlayerInput" } },
	after = { "net.applyInputs", "atelier.Walk" },
	run = function(ctx)
		local dt = ctx.time.fixedDelta
		for painter, data, state in ctx.query do
			if data.phase ~= rules.free then
				continue
			end
			local left = engine.input.read(ctx, painter, "strikeLeft")
			local right = engine.input.read(ctx, painter, "strikeRight")

			local over = false
			if data.action ~= rules.none then
				data.actionTime += dt
				if data.action == rules.sheathe then
					over = data.actionTime >= rules.sheatheTime
				else
					over = paint.update(ctx, painter, data, (if data.side == rules.left then left else right).held, dt)
				end
			end
			if over then
				data.action = rules.none
				data.side = 0
				data.actionTime = 0
			end

			local clicked = if left.pressed then rules.left elseif right.pressed then rules.right else 0
			if data.action == rules.none and clicked ~= 0 then
				local inHand = if clicked == rules.left then data.blueOut else data.redOut
				start(data, if inHand then rules.strike else rules.drawStrike, clicked)
				state.idle = 0
			end

			if data.action == rules.none and (data.blueOut or data.redOut) then
				state.idle = if data.walking then 0 else state.idle + dt
				if state.idle >= rules.brushesBackAfter then
					state.idle = 0
					local side = if data.blueOut and data.redOut
						then rules.both
						elseif data.blueOut then rules.left
						else rules.right
					start(data, rules.sheathe, side)
				end
			end
		end
	end,
})

-- The graph's trigger of each action on each side.
local sideName = { [rules.left] = "Left", [rules.right] = "Right", [rules.both] = "Both" }
local actionName = { [rules.drawStrike] = "drawStrike", [rules.strike] = "strike", [rules.sheathe] = "sheathe" }

-- The animator plays what the mannequin does: the phase of the cutscene, walking or not, each new action (its arms, over
-- the legs). The cutscene's clips carry the body: their root motion moves the mannequin, in its own axes.
engine.ecs.system("atelier.Animate", {
	phase = "Update",
	query = { write = { "atelier.Painter", "atelier.PainterState", "aylo.Animator" } },
	components = { read = { "aylo.RootMotion" } },
	run = function(ctx)
		for painter, data, state, animator in ctx.query do
			engine.animation.set(animator, "phase", data.phase)
			animator.speed = if data.phase == rules.awakening then rules.awakenRate(data.phaseTime) else 1
			engine.animation.set(animator, "walking", data.walking)
			if data.actions ~= state.played then
				state.played = data.actions
				if data.action ~= rules.none then
					engine.animation.trigger(animator, actionName[data.action] .. sideName[data.side])
				end
			end
			local motion = ctx:get(painter, "aylo.RootMotion")
			if motion and data.phase ~= rules.free then
				local turn = quat.fromEuler(0, data.yaw, 0)
				data.position = rules.tbl(rules.vec(data.position) + quat.rotate(turn, motion.translation))
				data.yaw = (data.yaw + motion.yaw + math.pi) % (2 * math.pi) - math.pi
			end
		end
	end,
})

-- The moments of the brushes' clips (their markers, on the server): the hand closes on the brush over
-- the shoulder, the hands let go of the brushes on the back.
engine.ecs.system("atelier.BrushMoments", {
	phase = "Update",
	query = {},
	events = { read = { "aylo.AnimationMarker" } },
	components = { write = { "atelier.Painter" } },
	after = { "atelier.Animate" },
	run = function(ctx)
		for marker in ctx.events.read("aylo.AnimationMarker") do
			local data = ctx:get(marker.entity, "atelier.Painter")
			if not data or data.action == rules.none then
				continue
			end
			local blue = data.side ~= rules.right
			local red = data.side ~= rules.left
			if marker.name == "grab" then
				data.blueOut = data.blueOut or blue
				data.redOut = data.redOut or red
			elseif marker.name == "release" then
				data.blueOut = data.blueOut and not blue
				data.redOut = data.redOut and not red
			end
		end
	end,
})
