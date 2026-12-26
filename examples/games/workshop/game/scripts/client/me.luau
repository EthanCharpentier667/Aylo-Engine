-- Where this player's mannequin is.
local me = {}

local position = nil

-- Its feet; nil until the server sent it.
function me.position(): vector?
	return position
end

engine.ecs.system("workshop.FindMe", {
	phase = "Update",
	side = "client",
	query = { read = { "aylo.Transform3D", "net.Owner" } },
	after = { "workshop.ShowBodies" },
	run = function(ctx)
		local client = engine.net.localClient(ctx)
		for _, transform, owner in ctx.query do
			if client.connected and owner.client == client.client then
				position = transform.position
			end
		end
	end,
})

return me
