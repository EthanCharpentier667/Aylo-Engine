-- Tells the clients where the bodies are: what the physics just wrote in aylo.Transform3D goes to workshop.Body, which is
-- replicated. Only what moved: a component that is not written is not sent.
local rules = require("@scripts/shared/rules")

engine.ecs.system("workshop.ShareBodies", {
	phase = "FixedUpdate",
	query = { read = { "aylo.Transform3D" }, write = { "workshop.Body" } },
	after = { "aylo.Physics.SyncFromPhysics" },
	run = function(ctx)
		for _, transform, body in ctx.query do
			local position, rotation, was = transform.position, transform.rotation, body.rotation
			-- q and -q are the same rotation. The clients blend the four numbers: keep the one near the last.
			local dot = rotation.x * was.x + rotation.y * was.y + rotation.z * was.z + rotation.w * was.w
			if vector.magnitude(position - rules.vec(body.position)) < 0.0005 and math.abs(dot) > 0.999999 then
				continue
			end
			local sign = if dot < 0 then -1 else 1
			body.position = rules.tbl(position)
			body.rotation = { x = rotation.x * sign, y = rotation.y * sign, z = rotation.z * sign, w = rotation.w * sign }
		end
	end,
})
