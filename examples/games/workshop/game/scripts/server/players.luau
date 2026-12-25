-- A mannequin for each player, as long as they are connected.
-- The players connected now, and the mannequin of each. Not spawned as the event arrives: in the editor, the player
-- connects while the scene is edited, before Play.
local connected = {}
local mannequins = {}

engine.ecs.system("workshop.TrackPlayers", {
	phase = "PreUpdate",
	after = { "net.receive" },
	run = function(ctx)
		for joined in ctx.events.read("net.ClientConnected") do
			connected[joined.client] = true
		end
		for gone in ctx.events.read("net.ClientDisconnected") do
			connected[gone.client] = nil
		end
	end,
})

engine.ecs.system("workshop.SpawnPlayers", {
	phase = "Update",
	run = function(ctx)
		for client, mannequin in mannequins do
			if not connected[client] then
				ctx.commands:despawn(mannequin)
				mannequins[client] = nil
			end
		end
		for client in connected do
			if mannequins[client] and ctx:has(mannequins[client], "workshop.Player") then
				continue
			end
			local position = vector.create(-3.6 + (client % 4) * 0.8, 0.05, 2.2)
			local mannequin = engine.capsule.spawn(ctx, "actors/player.actor", {
				["aylo.Transform3D"] = { position = position },
			})
			ctx.commands:add(mannequin, "net.Owner", { client = client })
			ctx.commands:add(mannequin, "net.PlayerInput", {})
			mannequins[client] = mannequin
		end
	end,
})
