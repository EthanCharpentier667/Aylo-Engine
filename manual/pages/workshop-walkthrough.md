# Walkthrough: the Workshop

The Workshop is the engine's 3D physics demo, written only in Luau, in `examples/games/workshop/game/`. The wooden
mannequin of [the Atelier](atelier-walkthrough.md) walks through a workshop where everything falls, swings or slides:
crates, dominoes, a rope bridge, a lift, a gate that opens while something stands on its plate, lamps on their cords, and
balls of paint to throw at it all. There is nothing to win: it is a place to try the [3D physics](physics.md#3d-bodies),
and to copy from. Each part below is a recipe for your own game.

![The mannequin on the rope bridge, which bends under its weight](images/workshop.webp)

## Run it

From the engine's repository:

```sh
./aylo-editor examples/games/workshop/game                 # the scene in the editor: press Play
./aylo-runtime --standalone examples/games/workshop/game   # alone, in one window
./aylo-runtime --server examples/games/workshop/game       # or a server...
./aylo-runtime examples/games/workshop/game                # ...and one of these per player
```

| Input | Does |
|---|---|
| `W` `A` `S` `D` or the arrows | walk, and push what is in the way |
| `Space` | jump |
| left button or `F` | throw a ball of paint |
| `R` | put everything back in its place |
| `F3` | show the colliders, the speeds and the joints |

Walk up the ramp on the left, over the bridge, down the stairs, and wait on the lift. Then stand on the red plate: the
gate opens, and closes when you leave. Push the crate that is beside it onto the plate, and it stays open.

## The files

```
game/
  project.luau            settings
  scripts/
    shared/               required by both sides
      main.luau           loads the scene; the components and the input actions
      level.luau          remembers the scene that was loaded, to spawn it again
      rules.luau          the numbers: speeds, forces, layers
    behaviours/
      driven.luau         the motor of the gate and of the lift
      follow_camera.luau  the camera, behind the player's mannequin
    server/
      main.luau           requires the files below; puts everything back
      players.luau        a mannequin per player
      walk.luau           walks, climbs, rides and pushes
      throw.luau          the balls, and the paint they leave
      zones.luau          what is in each zone
      bodies.luau         tells the clients where the bodies are
    client/
      main.luau           requires the files below
      bodies.luau         puts the bodies where the server says
      me.luau             where this player's mannequin is
      paint.luau          the colours of the balls, the splats
      look.luau           the screen effects that make the picture look painted
  assets/                 models, materials, shaders, textures
    scenes/workshop.scene                      the whole workshop
    props/                                     what it places: a crate, a plank, the gate, the lift, a lamp...
    actors/player.actor                        a player's mannequin
```

The scripts of `examples/games/workshop/blender/` make the models. You do not need them to play or to change the scripts.

## The plugins

```luau
engine.settings.plugins = { "aylo.Input", "aylo.graphics", "aylo.Shader", "aylo.Mesh", "aylo.Animation", "aylo.Physics", "aylo.Capsule" }
```

Both sides list them. The client adds `"aylo.PhysicsDebug"`, which draws nothing until F3:

```luau
engine.settings.physicsDebug.enabled = false
engine.settings.physicsDebug.drawAll = true
```

Only the server steps the physics, so a client in a network shows the colliders, without the speeds. To see everything,
run the game with `--standalone` or in the editor.

## A level: one model to draw, one to touch

The room, the ramp, the platforms and the stairs are one node of the scene:

```text
[node path="Level" side=both]
aylo.Transform3D = {}
aylo.MeshRenderer = { mesh = "models/level.glb", material = "materials/floor.material", materials = [...] }
aylo.Collider3D = { shape = "mesh", asset = "models/level_solid.glb", friction = 0.7 }
workshop.Paintable = {}
```

`level.glb` has every board and beam. `level_solid.glb` has a few boxes in the same places: the ramp is one flat
slope without its boards, so nothing trips on their edges, and the server has less to compute. The Blender script writes both from
the same measures. See [A level made in Blender](physics.md#a-level-made-in-blender).

## A character that has a weight

The mannequin is a kinematic capsule moved by `moveAndSlide3D`, as in
[A character in 3D](physics.md#a-character-in-3d). The slope, the stairs and the walls come with the call. Three things
do not, because a kinematic body leans on nothing and is carried by nothing. `server/walk.luau` adds them, from the same
`groundBody` the call returns.

**The lift carries it.** The speed of what it stood on at the last tick is added to its own:

```luau
local ground = grounds[player.bits] -- moved.groundBody of the last tick
local carrier = ground and ctx:get(ground, "aylo.Velocity3D")
local carried = if carrier and data.fall <= 0 then rules.vec(carrier.linear) else vector.create(0, 0, 0)
```

**The bridge bends under it.** It pushes down on what it stands on:

```luau
if moved.grounded and ctx:has(moved.groundBody, "aylo.Velocity3D") then
	engine.physics.applyForce3D(ctx, moved.groundBody, up * -rules.weight) -- 300 newtons
end
```

**It pushes with a force.** A capsule that walks into a crate moves it at walking speed, however heavy the crate is. So
the mannequin looks 10 cm ahead, and pushes what it finds with 220 newtons, as long as that goes slower than it walks:

```luau
local ahead = engine.physics.shapeCast3D(ctx, collider, transform.position, direction, 0.1, {
	ignore = player,
	mask = rules.layers.things,
})
local pushed = ahead and ctx:get(ahead.body, "aylo.Velocity3D")
if pushed and vector.dot(rules.vec(pushed.linear), direction) < rules.walkSpeed then
	engine.physics.applyForce3D(ctx, ahead.body, direction * rules.push)
end
```

## A jump that shows

The graph `models/mannequin.animgraph` has a state for each part of a jump: `jump` on the way up, `fall` for as long as
it lasts, `land` when the feet touch. `server/walk.luau` only says that it jumped, and whether it is in the air:

```luau
if jumped then
	engine.animation.trigger(animator, "jump")
end
local airborne = not data.grounded and (data.fall > 0 or data.air > rules.airborneAfter) -- 0.2 seconds
engine.animation.set(animator, "airborne", airborne)
```

On the way down the stairs, the mannequin leaves the ground at each step, for 0.14 seconds. Without the delay, it would
throw its arms up five times. A jump does not wait: its trigger starts the clip at once.

After a landing, the graph goes back to `walk` at a third of the clip when the player still walks, and to `idle` at its
end otherwise:

```text
[transition from="land" to="walk" exit=0.35 fade=0.2]
when = { parameter="walking", equals=true }
[transition from="land" to="idle" exit=1 fade=0.15]
```

See [Drive it with a state machine](animation.md#drive-it-with-a-state-machine).

!!! note "Ask for the speed"
    The physics write a body's speed only if it has an `aylo.Velocity3D`. Every prop that moves has an empty one in its
    file, `aylo.Velocity3D = {}`; the level has none, which is also how the script tells them apart.

## Joints

No script places the bridge, the gate, the lift or the lamps: their files hold a [joint](physics.md#joints) each.

**The bridge** is eleven planks. `props/plank.capsule` has a hinge on its left edge, and each plank of the scene names the
one before it. The first names nothing, so the world holds it, and a small box in the platform holds the last:

```text
[node path="Bridge/Plank2" instance="props/plank.capsule"]
aylo.Transform3D = { position = (-3.40878, 1.020958, -3.5), rotation = (0, 0, -0.099594, 0.995028) }
aylo.Joint3D = { connected = "Bridge/Plank1" }
```

The planks start along a curve a little longer than the gap, so the bridge hangs. In a straight line, it could not bend.

**A lamp** is a `"cone"` joint 1.5 m above the shade, where the cord meets the ceiling. Its light is a child that only
the clients have.

**The gate and the lift** are a `"hinge"` and a `"slider"` with limits and a motor. The same
[Behaviour](behaviours.md) drives both, and the limits stop them:

```luau
local Driven = engine.behaviour("workshop.Driven", {
	fields = { zone = "entity", speed = "f32" },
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
```

`motorForce` is what makes them feel right. The gate has 80, so it leans on what is in its way instead of
throwing it. The lift has 4000, enough for its 60 kg and a few players.

## Zones

A zone is a collider with `sensor = true` and a `workshop.Zone`, a list of what is inside. The plate has one. The lift's is
a child of the lift, so it is [part of its body](physics.md#a-body-made-of-several-shapes) and rises with it:

```text
[node path="Zone"]
aylo.Transform3D = { position = (0, 1, 0) }
aylo.Collider3D = { size = (1.4, 1.8, 1.8), sensor = true, mask = 4 }
workshop.Zone = {}
```

`server/zones.luau` adds what `aylo.TriggerEntered` says and removes what `aylo.TriggerExited` says. Three details matter:

- **The mask says who counts.** The level is on layer 1, the things on 2, the players on 4. The lift's zone has
  `mask = 4`: a ball of paint does not call it.
- **It counts bodies**, with the event's `otherBody`.
- **What is despawned inside sends no exit.** The system drops from the list what no longer exists. Without that, a ball
  that disappears on the plate would keep the gate open for ever.

## Balls of paint

A throw spawns `props/ball.actor` with a speed, and the physics do the rest. The ball has `continuousCollision = true`: it
is small and fast, and must not go through a plank between two ticks.

The first time it touches something with a `workshop.Paintable`, it leaves a splat at the point the event gives, flat
against the surface:

```luau
for hit in ctx.events.read("aylo.CollisionStarted") do
	-- The normal goes from the first to the second: out of the level when the level is the first.
	local ball, level, outward = hit.first, hit.second, -1
	if ctx:has(hit.first, "workshop.Paintable") then
		ball, level, outward = hit.second, hit.first, 1
	end
	-- ... spawn a workshop.Splat with hit.point3D and hit.normal3D * outward
end
```

A splat is a component with `replication = "spawnOnly"`: it is sent once, and each client picks its model and its
material. The oldest balls and splats go past `rules.maxBalls` and `rules.maxSplats`.

## Bodies over the network

The server steps the physics, and the clients only draw the bodies. One replicated component carries them all:

```luau
engine.ecs.component("workshop.Body", {
	fields = { position = "vec3", rotation = "vec4" },
	replication = "everyChange",
	interpolate = true,
})
```

- **The server** copies each `aylo.Transform3D` into it, after `aylo.Physics.SyncFromPhysics`. It writes only what moved: a
  pile of crates at rest costs nothing.
- **A rotation has two spellings**, `q` and `-q`. [Interpolation](networking.md) blends the four numbers, so the server
  writes the one near the last it sent. Otherwise a body would sometimes turn the long way round.
- **The client** copies it back to its own `aylo.Transform3D`, with the rotation normalized.
- **Until the first write**, the rotation is all zeros, which is no rotation. The client then leaves the body where its
  file puts it.

With `--standalone` and in the editor, both sides share one world: the bodies are already in place, and the client's
system finds nothing to write.

## Put everything back

`R` does not undo anything: it spawns the scene again from its file, with its bodies and its joints.

```luau
engine.capsule.reload(ctx, level.root()) -- the root engine.capsule.load returned
```

The mannequins, the balls and the splats are not in the scene, so they stay.

## Things to try

- In the editor, add planks to the bridge, or give the lift an `upper` of 1.
- Set `rules.weight` to 2000 and cross the bridge.
- Set the `mass` of `props/crate.capsule` to 80 and push the pyramid.
- Give a crate a `workshop.Paintable`: balls leave their paint on it. The splat does not follow when the crate moves,
  since it is placed in the world.

## See also

- [Physics](physics.md), [2D and 3D](3d.md), [Capsules](capsules.md), [Networking](networking.md)
- [The Atelier walkthrough](atelier-walkthrough.md): the same mannequin, for its animations and its paint
