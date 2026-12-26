-- The camera of the scene: it looks at this player's mannequin from the open side of the room, and glides after it.
local me = require("@scripts/client/me")
local rules = require("@scripts/shared/rules")
local quat = engine.math.quat

local FollowCamera = engine.behaviour("workshop.FollowCamera", {
	fields = {
		offset = "vec3", -- where it follows from: metres from the mannequin's feet, in the room's axes
		lookHeight = "f32", -- what it looks at: metres over the mannequin's feet
		sway = "f32", -- how much of the mannequin's walk across the room it follows, 0 to 1
		highest = "f32", -- metres: it stays under the beams
		smoothing = "f32", -- how fast it follows: higher is tighter
	},
	defaults = { offset = { x = 0, y = 2.4, z = 5.2 }, lookHeight = 0.9, sway = 0.9, highest = 4.2, smoothing = 4 },
	side = "client",
	after = { "workshop.FindMe" },
})

function FollowCamera:onUpdate(dt)
	local position = me.position()
	if not position then
		return
	end
	local transform = self:getComponent("aylo.Transform3D")
	local wanted = vector.create(position.x * self.sway, position.y, position.z) + rules.vec(self.offset)
	wanted = vector.create(wanted.x, math.min(wanted.y, self.highest), wanted.z)
	local follow = 1 - math.exp(-self.smoothing * dt)
	local at = transform.position + (wanted - transform.position) * follow
	local target = position + vector.create(0, self.lookHeight, 0)
	transform.position = at
	transform.rotation = quat.slerp(transform.rotation, quat.lookRotation(target - at), follow)
end

return FollowCamera
