-- What a zone drives: the gate (props/gate.capsule) and the lift (props/lift.capsule). A joint with a motor holds it; the
-- motor runs one way while something is in the zone, back once nothing is, and the joint's limits stop it at both ends.
local Driven = engine.behaviour("workshop.Driven", {
	fields = {
		zone = "entity", -- a node with a workshop.Zone
		speed = "f32", -- of the motor while the zone is occupied: radians or metres per second
	},
	presence = "serverOnly",
	before = { "aylo.Physics.SyncJoints" },
})

function Driven:onFixedUpdate()
	local zone = self:getHandle(self.zone):getComponent("workshop.Zone")
	local joint = self:getComponent("aylo.Joint3D")
	if zone and joint then
		local speed = if #zone.inside > 0 then self.speed else -self.speed
		if joint.motorSpeed ~= speed then
			joint.motorSpeed = speed
		end
	end
end

return Driven
