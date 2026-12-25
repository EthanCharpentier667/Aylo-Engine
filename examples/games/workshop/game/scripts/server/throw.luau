-- The balls of paint: thrown on a click, ordinary dynamic bodies until they go. The first time one hits the level, it
-- leaves a splat where it touched.
local rules = require("@scripts/shared/rules")

local thrown = 0
local balls, splats = {}, {} -- the oldest first

-- Adds an entity to a list, and despawns the oldest ones past the most it can hold.
local function keep(ctx, list, entity, most: number)
	table.insert(list, entity)
	while #list > most do
		local oldest = table.remove(list, 1)
		if ctx:has(oldest, "aylo.Transform3D") or ctx:has(oldest, "workshop.Splat") then
			ctx.commands:despawn(oldest)
		end
	end
end

engine.ecs.system("workshop.Throw", {
	phase = "FixedUpdate",
	query = { read = { "aylo.Transform3D" }, write = { "workshop.Player", "aylo.Animator" }, with = { "net.PlayerInput" } },
	after = { "net.applyInputs", "workshop.Walk" },
	before = { "aylo.Physics.SyncToPhysics" },
	run = function(ctx)
		for player, transform, data, animator in ctx.query do
			if data.throwing > 0 then
				data.throwing -= ctx.time.fixedDelta
				if data.throwing <= 0 then
					data.throwing = 0
					local forward = rules.forward(data.yaw)
					local ball = engine.capsule.spawn(ctx, "props/ball.actor", {
						["aylo.Transform3D"] = { position = transform.position + forward * 0.5 + vector.create(0, 1.25, 0) },
						["aylo.Velocity3D"] = { linear = forward * rules.throwSpeed + vector.create(0, rules.throwLift, 0) },
						["workshop.Ball"] = { colour = thrown % rules.colours },
					})
					thrown += 1
					keep(ctx, balls, ball, rules.maxBalls)
				end
			elseif engine.input.read(ctx, player, "throw").pressed then
				data.throwing = rules.throwDelay
				engine.animation.trigger(animator, "throw")
			end
		end
	end,
})

engine.ecs.system("workshop.AgeBalls", {
	phase = "FixedUpdate",
	query = { write = { "workshop.BallState" } },
	after = { "workshop.Splash" },
	run = function(ctx)
		for ball, state in ctx.query do
			state.age += ctx.time.fixedDelta
			if state.age > rules.ballLife then
				ctx.commands:despawn(ball)
			end
		end
	end,
})

engine.ecs.system("workshop.Splash", {
	phase = "FixedUpdate",
	after = { "aylo.Physics.Events" },
	run = function(ctx)
		for hit in ctx.events.read("aylo.CollisionStarted") do
			-- The normal goes from the first to the second: out of the level when the level is the first.
			local ball, level, outward = hit.first, hit.second, -1
			if ctx:has(hit.first, "workshop.Paintable") then
				ball, level, outward = hit.second, hit.first, 1
			end
			local state = ctx:get(ball, "workshop.BallState")
			if not state or state.dry or not ctx:has(level, "workshop.Paintable") then
				continue
			end
			state.dry = true
			local splat = ctx.commands:spawn({
				["workshop.Splat"] = {
					position = rules.tbl(rules.vec(hit.point3D)),
					normal = rules.tbl(rules.vec(hit.normal3D) * outward),
					spin = math.random() * 2 * math.pi,
					size = 0.9 + math.random() * 0.7,
					colour = ctx:get(ball, "workshop.Ball").colour,
					variant = math.random(0, 2),
				},
			})
			keep(ctx, splats, splat, rules.maxSplats)
		end
	end,
})
