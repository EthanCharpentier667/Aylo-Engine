-- Puts each body where the server says. Alone or in the editor, the server's bodies are these: they are there already,
-- and writing them again would move them in the physics.
local rules = require("@scripts/shared/rules")
local quat = engine.math.quat

engine.ecs.system("workshop.ShowBodies", {
	phase = "Update",
	side = "client",
	query = { read = { "workshop.Body" }, write = { "aylo.Transform3D" } },
	run = function(ctx)
		for _, body, transform in ctx.query do
			local position, r, now = rules.vec(body.position), body.rotation, transform.rotation
			if r.x == 0 and r.y == 0 and r.z == 0 and r.w == 0 then
				continue -- not said yet: it is where its file puts it
			end
			local dot = r.x * now.x + r.y * now.y + r.z * now.z + r.w * now.w
			if vector.magnitude(position - transform.position) > 0.0005 or math.abs(dot) < 0.999999 then
				transform.position = position
				transform.rotation = quat.normalize(r)
			end
		end
	end,
})
