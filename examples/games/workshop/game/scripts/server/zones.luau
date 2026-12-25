-- What is in each zone: the plate of the gate, the space over the lift. The physics say when a body goes in and out; a
-- body that is despawned inside sends no exit, so the list drops it by itself.
engine.ecs.system("workshop.Zones", {
	phase = "FixedUpdate",
	query = { write = { "workshop.Zone" } },
	after = { "aylo.Physics.Events" },
	run = function(ctx)
		local entered, left = {}, {}
		for event in ctx.events.read("aylo.TriggerEntered") do
			table.insert(entered, { zone = event.trigger, body = event.otherBody })
		end
		for event in ctx.events.read("aylo.TriggerExited") do
			table.insert(left, { zone = event.trigger, body = event.otherBody })
		end
		for zone, data in ctx.query do
			local inside, changed = {}, false
			for _, body in data.inside do
				local gone = not ctx:has(body, "aylo.Transform3D")
				for _, event in left do
					gone = gone or (event.zone == zone and event.body == body)
				end
				if gone then
					changed = true
				else
					table.insert(inside, body)
				end
			end
			for _, event in entered do
				if event.zone == zone and not table.find(inside, event.body) then
					table.insert(inside, event.body)
					changed = true
				end
			end
			if changed then
				data.inside = inside
			end
		end
	end,
})
