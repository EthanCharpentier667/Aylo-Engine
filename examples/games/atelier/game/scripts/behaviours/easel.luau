-- The easel of the scene (props/easel.capsule): its canvas is a surface the brushes paint on, wherever the scene puts it.
-- Both sides need to know where: the server keeps the brush on it, a client finds it under the cursor.
local surfaces = require("@scripts/shared/surfaces")

local Easel = engine.behaviour("atelier.Easel", { fields = {}, side = "both" })

function Easel:onStart()
	local transform = self:getComponent("aylo.Transform3D")
	surfaces.placeEasel(transform.position, transform.rotation)
end

return Easel
