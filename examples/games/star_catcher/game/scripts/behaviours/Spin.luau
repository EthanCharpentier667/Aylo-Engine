-- Turns its entity on itself: the stars spin (assets/actors/star.actor). Only for the show, so only on the clients.

local Spin = engine.behaviour("game.Spin", {
	fields = { speed = "f32" },
	defaults = { speed = 3 }, -- radians per second
	side = "client",
})

function Spin:onUpdate(dt)
	local transform = self:getComponent("aylo.Transform2D")
	transform.rotation += self.speed * dt
end

return Spin
