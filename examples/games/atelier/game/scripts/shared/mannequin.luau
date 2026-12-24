-- The mannequin's model, its clips and its animation graph, the same on both sides: the server plays the graph (it
-- sets its parameters, and its clips move the body), each client's animator follows it and draws the model.
local mannequin = {}

mannequin.body = engine.assets.mesh("models/mannequin_rigged.glb")
mannequin.clips = engine.assets.animations("models/mannequin_rigged.glb")
mannequin.graph = engine.assets.animgraph("models/mannequin.animgraph")

-- The animator of a mannequin, on either side. The clips' root motion is not applied to the entity: the server moves
-- the mannequin (atelier.Painter's position and yaw) by it, and each client draws the mannequin where the server says.
-- `bones`: the bones that get an entity (the client's, which hold the brushes and raise dust).
function mannequin.animator(bones: { string }?)
	local exposed = {}
	for _, name in bones or {} do
		table.insert(exposed, engine.assetId(name))
	end
	return { skeleton = mannequin.clips, graph = mannequin.graph, applyRootMotion = false, exposedBones = exposed }
end

return mannequin
