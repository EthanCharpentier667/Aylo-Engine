-- Walking: a kinematic capsule moved by engine.physics.moveAndSlide3D. It says what the mannequin stands on, and that is
-- enough for the rest: the lift carries it, the bridge bends under it.
local rules = require("@scripts/shared/rules")
local quat = engine.math.quat

local up = vector.create(0, 1, 0)

local function wrap(angle: number): number
	return (angle + math.pi) % (2 * math.pi) - math.pi
end

-- What the ground does while the mannequin is on it, by mannequin: the body it stood on at the last tick.
local grounds = {}

engine.ecs.system("workshop.Walk", {
	phase = "FixedUpdate",
	query = { write = { "workshop.Player", "aylo.Transform3D", "aylo.Animator" }, read = { "aylo.Collider3D" }, with = { "net.PlayerInput" } },
	after = { "net.applyInputs", "aylo.Physics.SyncBodies" },
	before = { "aylo.Physics.SyncToPhysics" },
	run = function(ctx)
		local dt = ctx.time.fixedDelta
		for player, collider, data, transform, animator in ctx.query do
			-- Up on the keys goes toward the back wall (-Z), as the camera sees the room.
			local move = engine.input.read(ctx, player, "move").vector
			local wish = vector.create(move.x, 0, -move.y)
			wish /= math.max(vector.magnitude(wish), 1)
			local walking = vector.magnitude(wish) > 0.2

			local jumped = data.grounded and engine.input.read(ctx, player, "jump").pressed
			if data.grounded then
				data.fall = if jumped then rules.jumpSpeed else 0
			end
			data.fall += rules.gravity * dt

			-- What it stands on carries it: the lift, a crate that slides. What moves has an aylo.Velocity3D in its file, for
			-- the physics to write its speed in; the level has none.
			local ground = grounds[player.bits]
			local carrier = ground and ctx:get(ground, "aylo.Velocity3D")
			local carried = if carrier and data.fall <= 0 then rules.vec(carrier.linear) else vector.create(0, 0, 0)

			local moved = engine.physics.moveAndSlide3D(
				ctx,
				player,
				transform.position,
				(wish * rules.walkSpeed + carried + up * data.fall) * dt,
				{ stepHeight = rules.stepHeight }
			)
			transform.position = moved.position
			data.grounded = moved.grounded
			data.air = if moved.grounded then 0 else data.air + dt
			grounds[player.bits] = if moved.grounded then moved.groundBody else nil

			-- Its weight: the physics do not know it, since a kinematic body does not lean on anything.
			if moved.grounded and ctx:has(moved.groundBody, "aylo.Velocity3D") then
				engine.physics.applyForce3D(ctx, moved.groundBody, up * -rules.weight)
			end

			if walking then
				-- Its hands: what is right ahead is pushed, with a force, so that a heavy thing moves slowly.
				local direction = vector.normalize(wish)
				local ahead = engine.physics.shapeCast3D(ctx, collider, transform.position, direction, 0.1, {
					ignore = player,
					mask = rules.layers.things,
				})
				local pushed = ahead and ctx:get(ahead.body, "aylo.Velocity3D")
				if pushed and vector.dot(rules.vec(pushed.linear), direction) < rules.walkSpeed then
					engine.physics.applyForce3D(ctx, ahead.body, direction * rules.push)
				end
				data.yaw += wrap(math.atan2(wish.x, wish.z) - data.yaw) * math.min(1, rules.turnSpeed * dt)
			end
			transform.rotation = quat.fromEuler(0, data.yaw, 0)

			engine.animation.set(animator, "walking", walking)
			if jumped then
				engine.animation.trigger(animator, "jump")
			end
			-- Rising is a jump, at once; the rest only once it lasts, or it would fall at each step of the stairs.
			local airborne = not data.grounded and (data.fall > 0 or data.air > rules.airborneAfter)
			engine.animation.set(animator, "airborne", airborne)
		end
	end,
})
