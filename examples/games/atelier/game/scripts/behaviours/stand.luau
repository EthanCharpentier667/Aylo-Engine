-- The stand of the scene (props/stand.capsule): the first mannequin hangs on it, and tips it over as it comes off.
local rules = require("@scripts/shared/rules")
local curve = require("@scripts/shared/curve")
local painters = require("@scripts/client/painters")
local quat = engine.math.quat

local Stand = engine.behaviour("atelier.Stand", {
	fields = {
		taken = "bool", -- a mannequin came off it already: written by the server (server/main.luau)
		baseRadius = "f32", -- metres: it tips about the edge of its base
	},
	defaults = { baseRadius = 0.233 },
	side = "client",
	after = { "atelier.StudioCamera", "atelier.WatchPainters" },
})

-- It tips forward about its base's front edge, by the angle of `tilt` at the time in the clip (back about its back edge,
-- for a negative angle: the base rocks on its rim, it never goes into the floor). The stand gathers speed as it falls: the
-- same curve the clip was made on (blend/anim5.py, curve_at).
function Stand:onUpdate()
	local time = painters.falling()
	if not time then
		return
	end
	local angle = curve.at(rules.awaken.tilt, time)
	local rotation = quat.fromEuler(math.rad(angle), 0, 0)
	local pivot = vector.create(0, 0, if angle >= 0 then self.baseRadius else -self.baseRadius)
	local transform = self:getComponent("aylo.Transform3D")
	transform.rotation = rotation
	transform.position = pivot + quat.rotate(rotation, -pivot)
end

return Stand
