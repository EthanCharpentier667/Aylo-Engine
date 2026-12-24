-- The sun's light, as one direction: the light (client/lights.luau) and the sunbeam (client/outside.luau) share it,
-- and the beam's model (models/sunbeam.glb) was made along it in Blender: change all three together.
-- It goes in through the window of the back wall, down toward the camera and a little to the right.
local direction = vector.normalize(vector.create(0.35, -0.62, 1.0))

return { direction = direction }
