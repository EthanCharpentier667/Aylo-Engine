# Physics

The physics plugin gives your game bodies, colliders and collision events, in 2D and in [3D](#3d-bodies). Add it in
`project.luau`:

```luau
engine.settings.plugins = { "aylo.Physics", "aylo.PhysicsDebug" }
engine.settings.physics.gravity = { 0, 0 }            -- 2D: { x, y }, world units per second squared, Y down
engine.settings.physics.gravity3D = { 0, -9.81, 0 }   -- 3D: { x, y, z }, metres per second squared, Y up (the default)
```

The settings are in [Project settings](project-settings.md). The simulation runs on the server. Clients build the same
bodies so that questions (raycasts, `moveAndSlide`) answer against the same scene, but they never step it.

## Components

They are ordinary components you spawn with `ctx.commands` and query by name.

| Component | What it is |
|---|---|
| `aylo.Collider` | A shape, its material and its collision categories (fields below) |
| `aylo.RigidBody` | How it moves: static, kinematic or dynamic, its mass and damping (fields below) |
| `aylo.Velocity` | `linear` and `angular` velocity, in world units per second |
| `aylo.Joint` | What links the body to another one: a hinge, a rope... See [Joints](#joints) |
| `aylo.Transform2D` | The pose; write it to move a body |

An entity with a `Collider` and a `Transform` gets a body; without a `RigidBody`, it is a static body (a wall).
A child of a body adds its shape to it: see [A body made of several shapes](#a-body-made-of-several-shapes).

`aylo.Collider`, the shape and the material. Each shape reads its own fields: `size` for a box, `radius` for a circle,
`radius` and `halfHeight` for a capsule.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `shape` | string | `"box"` | `"box"`, `"circle"` or `"capsule"` |
| `size` | vec2 | `{ x = 32, y = 32 }` | box: full width and height |
| `radius` | f32 | `16` | circle and capsule: the radius |
| `halfHeight` | f32 | `16` | capsule: half the length of its straight part, along Y |
| `offset` | vec2 | `{ x = 0, y = 0 }` | the shape's center relative to the `Transform` |
| `sensor` | bool | `false` | detects overlaps (trigger events) without colliding |
| `friction` | f32 | `0.2` | how much the surface resists sliding, usually 0 to 1 |
| `restitution` | f32 | `0` | how bouncy it is: 0 absorbs, 1 bounces back fully |
| `layer` | u32 | `1` | the [collision categories](#layers) it belongs to |
| `mask` | u32 | every category (`0x7FFF`) | the categories it collides with |

`aylo.RigidBody`, how the body moves:

| Field | Type | Default | Meaning |
|---|---|---|---|
| `type` | string | `"dynamic"` | `"static"` (never moves), `"kinematic"` (moved by your script through its `Transform`, pushes dynamic bodies), `"dynamic"` (gravity, forces, collisions) |
| `mass` | f32 | `1` | in kilograms; only a dynamic body uses it |
| `linearDamping` | f32 | `0.05` | slows the velocity down over time, per second |
| `angularDamping` | f32 | `0.05` | slows the rotation down over time, per second |
| `gravityScale` | f32 | `1` | multiplies the world's gravity; `0` ignores it |
| `fixedRotation` | bool | `false` | never rotates |
| `continuousCollision` | bool | `false` | never tunnels through thin colliders when fast (bullets), at a cost |

Distances are in world units, Y down. `Collider` and `RigidBody` are replicated by the engine, so a client sees the server's bodies. A body's velocity and
position are set by writing its `aylo.Velocity` and `aylo.Transform2D`.

```luau
ctx.commands:spawn({
	["game.Laser"] = { position = muzzle, shooter = player },
	["aylo.Transform2D"] = { position = muzzle },
	["aylo.Collider"] = { size = { x = 60, y = 12 }, layer = 2, mask = 1 },
	["aylo.RigidBody"] = { gravityScale = 0, fixedRotation = true, continuousCollision = true },
	["aylo.Velocity"] = { linear = { x = 600, y = 0 } },
})
```

### Layers

A collider belongs to the categories in `layer` and collides with those in `mask`: 15 categories, bits 0 to 14. Two
colliders collide only when each one's layer is in the other's mask. Use `bit32.bor` to combine them.

## Events

Read them with `ctx.events.read`:

| Event | When |
|---|---|
| `aylo.CollisionStarted`, `aylo.CollisionEnded` | two colliders start or stop touching. `first` and `second` are their entities, `firstBody` and `secondBody` the entities of their bodies (the same, unless a body is [made of several shapes](#a-body-made-of-several-shapes)). `CollisionStarted` also has where: `point` and `normal` (vec2) for two 2D bodies, `point3D` and `normal3D` (vec3) for two 3D bodies; the other pair stays zero |
| `aylo.TriggerEntered`, `aylo.TriggerExited` | a collider (`other`) enters or leaves a sensor (`trigger`); `otherBody` and `triggerBody` are the entities of their bodies |

## Calls

List the ones you use under `calls` and make them with `ctx.call`.

| Call | Arguments | Result |
|---|---|---|
| `aylo.physics.raycast` | `origin`, `direction`, `maxDistance`, `mask`, `ignore`, `includeSensors` | `{ hit, entity, point, normal, distance, body }`: `entity` is the one whose collider was hit, `body` the entity of its [body](#a-body-made-of-several-shapes) |
| `aylo.physics.shapeCast` | the shape fields of a `Collider`, `from`, `direction`, `maxDistance`, the filter | as `raycast` |
| `aylo.physics.overlap` | the shape fields, `at`, the filter | `{ count, first }` |
| `aylo.physics.moveAndSlide` | `entity` (its `Collider` is the shape, its mask the filter), `from`, `delta`, `skin`, `maxSlides` | the position it ends at |
| `aylo.physics.applyForce`, `applyImpulse` | `entity`, `value` | nothing |
| `aylo.physics.applyTorque` | `entity`, `torque` | nothing |
| `aylo.physics.setGravity` | `gravity` | nothing |
| `aylo.physics.raycast3D` | `origin`, `direction` (default `(0, 0, -1)`), `maxDistance`, `mask`, `ignore`, `includeSensors` | `{ hit, entity, point, normal, distance, body }`, in 3D |
| `aylo.physics.applyForce3D`, `applyImpulse3D`, `applyTorque3D` | `entity`, `value` (a vec3) | nothing |
| `aylo.physics.setGravity3D` | `gravity` (a vec3) | nothing |
| `aylo.physics.shapeCast3D` | the shape fields of a `Collider3D`, `from`, `rotation` (a quaternion, none by default), `direction` (default `(0, 0, -1)`), `maxDistance`, the filter | as `raycast3D`; `distance` is how far the shape travels before it touches, `0` if it starts inside a body |
| `aylo.physics.overlap3D` | the shape fields of a `Collider3D`, `at`, `rotation`, the filter | `{ count, first }` |
| `aylo.physics.moveAndSlide3D` | `entity` (its `Collider3D` is the shape, its mask the filter), `from`, `delta`, `skin` (`0.02`), `maxSlides` (`4`), `stepHeight` (`0`), `maxSlope` (`45`) | `{ position, grounded, groundNormal, ground, groundBody }`, see [A character in 3D](#a-character-in-3d) |
| `aylo.physics.loadCollider` | `path` (a model or an image) | `asset`, for a `Collider3D`; prefer the `engine.assets.collider` form, see [A level made in Blender](#a-level-made-in-blender) |
| `aylo.physics.addHeights` | `name`, `columns`, `heights` (a list) | `asset`, for a `Collider3D`; prefer the `engine.assets.heightfield` form, see [A terrain](#a-terrain) |

A null `ignore` (the default) skips no entity. An entity to `ignore` is skipped with its whole body.

## Forms

`engine.physics` gives each call above as a plain function, to use in a system's `run`. A form takes `ctx` first and
its arguments in order, checks them, and gives back something easy to test: a query returns the hit, or `nil` when it
hit nothing. It makes the same engine call as `ctx.call` would.

```luau
engine.ecs.system("game.Move", {
	phase = "FixedUpdate",
	query = { read = { "aylo.Collider" }, write = { "aylo.Transform2D" }, with = { "game.Ship" } },
	calls = { "aylo.physics.moveAndSlide", "aylo.physics.raycast", "aylo.physics.shapeCast" },
	after = { "aylo.Physics.SyncBodies" },
	before = { "aylo.Physics.SyncToPhysics" },
	run = function(ctx)
		for entity, collider, transform in ctx.query do
			transform.position = engine.physics.moveAndSlide(ctx, entity, transform.position, { x = 50, y = 0 })
			local wall = engine.physics.raycast(ctx, transform.position, { x = 1, y = 0 }, 500, { ignore = entity })
			if wall then
				print("a wall", wall.distance, "away")
			end
			-- the ship's own collider, swept forward
			local ahead = engine.physics.shapeCast(ctx, collider, transform.position, { x = 1, y = 0 }, 200, { ignore = entity })
		end
	end,
})
```

| Form | Makes | Returns |
|---|---|---|
| `engine.physics.raycast(ctx, origin, direction, maxDistance, options)` | `aylo.physics.raycast` | the hit `{ hit, entity, point, normal, distance, body }`, or `nil` |
| `engine.physics.shapeCast(ctx, shape, from, direction, maxDistance, options)` | `aylo.physics.shapeCast` | as `raycast` |
| `engine.physics.overlap(ctx, shape, at, options)` | `aylo.physics.overlap` | two values: how many entities the shape covers, and one of them (`nil` for none) |
| `engine.physics.moveAndSlide(ctx, entity, from, delta, options)` | `aylo.physics.moveAndSlide` | the position it ends at |
| `engine.physics.applyForce(ctx, entity, force)`, `applyImpulse(ctx, entity, impulse)` | `aylo.physics.applyForce`, `applyImpulse` | nothing |
| `engine.physics.applyTorque(ctx, entity, torque)` | `aylo.physics.applyTorque` | nothing |
| `engine.physics.setGravity(ctx, gravity)` | `aylo.physics.setGravity` | nothing |
| `engine.physics.raycast3D(ctx, origin, direction, maxDistance, options)` | `aylo.physics.raycast3D` | the 3D hit, or `nil` |
| `engine.physics.shapeCast3D(ctx, shape, from, direction, maxDistance, options)` | `aylo.physics.shapeCast3D` | as `raycast3D` |
| `engine.physics.overlap3D(ctx, shape, at, options)` | `aylo.physics.overlap3D` | as `overlap` |
| `engine.physics.moveAndSlide3D(ctx, entity, from, delta, options)` | `aylo.physics.moveAndSlide3D` | `{ position, grounded, groundNormal, ground, groundBody }` |
| `engine.physics.applyForce3D`, `applyImpulse3D`, `applyTorque3D(ctx, entity, value)` | the call of the same name | nothing |
| `engine.physics.setGravity3D(ctx, gravity)` | `aylo.physics.setGravity3D` | nothing |

- **Vectors.** A 2D one is a table `{ x, y }`; a 3D one is a Luau `vector` (`vector.create(0, 1, 0)`) or a table
  `{ x, y, z }`.
- **`shape`** is a table of the shape fields of an `aylo.Collider` (2D) or an `aylo.Collider3D` (3D): `shape`, `size`,
  `radius`, `halfHeight`, `offset`, such as `{ shape = "sphere", radius = 0.5 }`. It can also be an entity's collider
  itself, read from your query, as in the example. A misspelled field is an error, not a field left out.
- **`options`** (a table, or nothing) holds the filter: `mask`, `ignore`, `includeSensors`. `shapeCast3D` and `overlap3D`
  also take `rotation`, a quaternion (`engine.math.quat`). The slides take `skin` and `maxSlides`, and `moveAndSlide3D`
  also `stepHeight` and `maxSlope`, with the defaults of the calls.

An error says which form and which argument: `engine.physics.raycast: 'origin' must be a table { x, y }`,
`engine.physics.raycast: expected the system's ctx (or a Behaviour's self) first`, `engine.physics.shapeCast3D: the shape:
unexpected 'raduis', expected 'shape', 'size', ...`. An error of the call keeps its message after the form's name (`engine.physics.moveAndSlide3D: ... entity 7
has no Collider3D`). As any error in a system, it is printed and the game goes on.

## Ordering your systems

The physics runs in `FixedUpdate`. Order the systems that touch bodies around its steps:

- moving things by `aylo.Transform2D` or `aylo.Velocity`: `after = { "aylo.Physics.SyncBodies" }`,
  `before = { "aylo.Physics.SyncToPhysics" }`;
- changing a [joint](#joints): `before = { "aylo.Physics.SyncJoints" }`;
- reading positions the physics wrote: `after = { "aylo.Physics.SyncFromPhysics" }`;
- reacting to contacts: `after = { "aylo.Physics.Events" }`.

```luau
engine.ecs.system("game.Ships", {
	phase = "FixedUpdate",
	query = { write = { "aylo.Transform2D" }, with = { "game.Ship" } },
	calls = { "aylo.physics.moveAndSlide" },
	after = { "aylo.Physics.SyncBodies" },
	before = { "aylo.Physics.SyncToPhysics" },
	run = function(ctx)
		for ship, transform in ctx.query do
			transform.position = ctx.call("aylo.physics.moveAndSlide", {
				entity = ship, from = transform.position, delta = { x = 4, y = 0 },
			})
		end
	end,
})
```

## 3D bodies

A 3D entity gets a body the same way: an `aylo.Collider3D` and an `aylo.Transform3D`, and an `aylo.RigidBody` to make it
move. The 3D world is in metres, Y up (see [2D and 3D](3d.md)), and nothing is scaled by `unitsPerMeter`.

```luau
-- a floor, its top at y = 0, and a ball that falls on it and rests
ctx.commands:spawn({
	["aylo.Transform3D"] = { position = vector.create(0, -0.5, 0) },
	["aylo.Collider3D"] = { shape = "box", size = vector.create(10, 1, 10) },
})
ctx.commands:spawn({
	["aylo.Transform3D"] = { position = vector.create(0, 5, 0) },
	["aylo.Collider3D"] = { shape = "sphere", radius = 0.5 },
	["aylo.RigidBody"] = {},
})
```

| Component | What it is |
|---|---|
| `aylo.Collider3D` | A 3D shape, its material and its collision categories (fields below) |
| `aylo.RigidBody` | The same as in 2D; `fixedRotation` keeps a 3D body from turning around any axis |
| `aylo.Velocity3D` | `linear` (vec3, metres per second) and `angular` (vec3, radians per second around each world axis). Add it, even empty, to read a body's speed: the physics write it only where it is |
| `aylo.Joint3D` | What links the body to another one, see [Joints](#joints) |
| `aylo.Transform3D` | The pose; write it to move a body |

`aylo.Collider3D`. Each shape reads its own fields: `size` for a box, `radius` for a sphere, `radius` and `halfHeight` for
a capsule, `asset` and `size` for a [mesh](#a-level-made-in-blender) or a [height field](#a-terrain).

| Field | Type | Default | Meaning |
|---|---|---|---|
| `shape` | string | `"box"` | `"box"`, `"sphere"`, `"capsule"`, `"mesh"` or `"heightfield"` |
| `size` | vec3 | `(1, 1, 1)` | box and height field: full width, height and depth; mesh: the scale of the model along each axis |
| `radius` | f32 | `0.5` | sphere and capsule: the radius |
| `halfHeight` | f32 | `0.5` | capsule: half the length of its straight part, along Y |
| `offset` | vec3 | `(0, 0, 0)` | the shape's center relative to the `Transform3D`, in its axes |
| `asset` | asset id | none | mesh and height field: the geometry, from `engine.assets.collider` or `engine.assets.heightfield` |
| `sensor`, `friction`, `restitution`, `layer`, `mask` | | | as for `aylo.Collider` |

The 3D bodies run through the same systems, with the same names (order your systems [as in 2D](#ordering-your-systems),
writing `aylo.Transform3D` and `aylo.Velocity3D`), and send the same events. `gravity3D` pulls them, `gravity` pulls
the 2D ones; `gravityScale` multiplies whichever applies.

```luau
-- a ball (radius 0.5) that hops whenever it has ground under it
engine.ecs.component("game.Hopper", { fields = {} })
engine.ecs.system("game.Hop", {
	phase = "FixedUpdate",
	query = { read = { "aylo.Transform3D" }, with = { "game.Hopper" } },
	calls = { "aylo.physics.raycast3D", "aylo.physics.applyImpulse3D" },
	after = { "aylo.Physics.SyncBodies" },
	before = { "aylo.Physics.SyncToPhysics" },
	run = function(ctx)
		for ball, transform in ctx.query do
			local ground = ctx.call("aylo.physics.raycast3D", {
				origin = transform.position, direction = vector.create(0, -1, 0), maxDistance = 0.55, ignore = ball,
			})
			if ground.hit then
				ctx.call("aylo.physics.applyImpulse3D", { entity = ball, value = vector.create(0, 4, 0) })
			end
		end
	end,
})
```

!!! warning "2D and 3D never touch"
    A 2D body and a 3D body never collide, even at the same place, and a 2D query (`raycast`, `overlap`...) never sees a
    3D body, nor `raycast3D` a 2D one. An entity has one body: give it a `Collider` or a `Collider3D`; with both, the
    `Collider3D` is used.

A 3D body is placed by its own `Transform3D`, even under a parent: a 3D body with a parent is placed as if it had none.
A child without an `aylo.RigidBody` is different: it can be part of its parent's body, see
[A body made of several shapes](#a-body-made-of-several-shapes).

### A level made in Blender

A wall is a box, a hill or a staircase is not. For the shapes a level really has, collide with the triangles of its model:
`shape = "mesh"`, and the model as its `asset`.

```luau
-- setup, run by the server and the client
local level = {
	model = engine.assets.mesh("models/level.glb"), -- what is drawn (needs aylo.Mesh, client)
	solid = engine.assets.collider("models/level.glb"), -- what is touched (both sides)
}

engine.ecs.system("game.SpawnLevel", {
	phase = "Startup",
	run = function(ctx)
		ctx.commands:spawn({
			["aylo.Transform3D"] = {},
			["aylo.MeshRenderer"] = { mesh = level.model },
			["aylo.Collider3D"] = { shape = "mesh", asset = level.solid },
		})
	end,
})
```

The file is the same as for drawing: glTF (`.glb`, `.gltf`), FBX or OBJ, with every object in it. It is read when the
first body needs it, once, whatever the number of entities that use it. You can also give a simpler model to collide
with than the one you draw: a lower-detail `level-solid.glb` is faster and smoother to walk on.

- **A mesh does not fall.** Triangles have no inside, so no weight: a mesh is static, or kinematic (a moving platform).
  With a dynamic `aylo.RigidBody`, the console says `cannot be a dynamic body` and the entity gets no body. Give the
  things that fall a box, a sphere or a capsule.
- **Only the front of a triangle is solid**, the side its normal points to. A floor you fall through usually has its
  normals flipped (in Blender: *Mesh > Normals > Recalculate Outside*).
- **`size` is the scale**: `size = vector.create(2, 2, 2)` for a level drawn with a `scale` of 2. As for every body, the
  `scale` of the `Transform3D` is not used.
- In a [capsule file](capsule-format.md), name the model by its path: `asset = "models/level.glb"`.

### A terrain

Hills are a grid of heights: `shape = "heightfield"`, over a box of `size`. The heights come from the brightness of an
image, one per pixel: black is the bottom of the box, white its top.

```luau
local hills = engine.assets.heightfield("terrain/hills.png")
-- in a system: 200 m wide and deep, 20 m between the lowest and the highest point
ctx.commands:spawn({
	["aylo.Transform3D"] = { position = vector.create(0, 10, 0) }, -- the box's center: black is y = 0
	["aylo.Collider3D"] = { shape = "heightfield", asset = hills, size = vector.create(200, 20, 200) },
})
```

The first row of pixels is at -Z and the first pixel of a row at -X. Use a 16-bit grey PNG for large hills: 8 bits give 256
heights, which feel like steps over 20 m. `.jpg`, `.bmp` and `.tga` work too, up to 4096 pixels on a side.

Or make the heights yourself, as a list, row by row, `0` for the bottom and `1` for the top:

```luau
local columns, heights = 65, {}
for row = 0, 64 do
	for column = 0, 64 do
		table.insert(heights, 0.5 + 0.5 * math.noise(column / 16, row / 16))
	end
end
local dunes = engine.assets.heightfield({ name = "dunes", columns = columns, heights = heights })
```

The server and the client both need the terrain, so make it in a script both run, from the same numbers: `name` gives it
the same id on the two sides. A height field is static or kinematic, like a mesh, and it is not drawn: draw the model it
was made from.

!!! note "When a mesh or a terrain has no body"
    A missing file, a file that cannot be read, or an `asset` nobody asked for: the console says it once, as in
    `[Physics] Entity 4 has no body: ...` with the reason, and the game goes on. The body appears as soon as the reason
    is gone.

### Ask what a 3D shape would touch

`aylo.physics.shapeCast3D` sweeps a shape (a box, a sphere or a capsule, never a mesh, with the fields of a `Collider3D`) from a point
along a direction, and tells you the first body it would touch: a thick ray, for a melee swing or a fat bullet.
`aylo.physics.overlap3D` tells you which bodies a shape covers where it stands: an explosion, a trigger you test once.
Both take a `rotation` (a quaternion built with `engine.math.quat`, none by default), so a box can be turned.

```luau
-- the first body a 1 m box, swung 2 m forward from the player, would touch
local hit = ctx.call("aylo.physics.shapeCast3D", {
	shape = "box", size = vector.create(1, 1, 1),
	from = transform.position, rotation = transform.rotation,
	direction = vector.create(0, 0, -1), maxDistance = 2, ignore = entity,
})
-- how many bodies a sphere of 3 m around the blast covers
local blast = ctx.call("aylo.physics.overlap3D", { shape = "sphere", radius = 3, at = transform.position })
```

### A character in 3D

A first-person or third-person player is a capsule you move yourself: `aylo.physics.moveAndSlide3D` moves an entity's
`Collider3D` by a `delta` and handles what it meets.

- It stops a `skin` away from what it hits and **slides** along it, so the player runs along a wall instead of sticking.
- Ground no steeper than `maxSlope` (in degrees) is **walked on**, up and down. A steeper surface is a **wall**: the
  player slides along it but never climbs it, and slides down it if it lands there.
- With a `stepHeight` above `0`, it **steps up** what stops it if it is no higher than that (a stair, a kerb) and has
  ground on top.
- It tells you if the player is **`grounded`**, on what (`ground`, an entity, and `groundBody`, the entity of its
  [body](#a-body-made-of-several-shapes)) and the ground's `groundNormal`.

It keeps no speed: you add the gravity to the `delta` yourself, every tick. Give the player an
`aylo.RigidBody` of type `"kinematic"`, so its body follows the `Transform3D` you write and pushes the dynamic bodies it
walks into, and move it in `FixedUpdate` between `aylo.Physics.SyncBodies` and `aylo.Physics.SyncToPhysics`. Its own
body never blocks it.

```luau
-- Your input system writes wish: where the player wants to go, length 0 to 1, and jump.
engine.ecs.component("game.Player", { fields = { wish = "vec3", jump = "bool", fall = "f32", grounded = "bool" } })

local speed = 5 -- metres per second
local gravity = -20 -- metres per second squared
local jumpSpeed = 7 -- metres per second, up

engine.ecs.system("game.Walk", {
	phase = "FixedUpdate",
	query = { write = { "aylo.Transform3D", "game.Player" } },
	calls = { "aylo.physics.moveAndSlide3D" },
	after = { "aylo.Physics.SyncBodies" },
	before = { "aylo.Physics.SyncToPhysics" },
	run = function(ctx)
		local dt = ctx.fixedDelta
		for entity, transform, player in ctx.query do
			if player.grounded then
				player.fall = if player.jump then jumpSpeed else 0
			end
			player.fall += gravity * dt
			local moved = ctx.call("aylo.physics.moveAndSlide3D", {
				entity = entity,
				from = transform.position,
				delta = player.wish * (speed * dt) + vector.create(0, player.fall * dt, 0),
				stepHeight = 0.3,
			})
			transform.position = moved.position
			player.grounded = moved.grounded
		end
	end,
})
```

Spawn the player as a capsule standing on its centre:

```luau
ctx.commands:spawn({
	["game.Player"] = {},
	["aylo.Transform3D"] = { position = vector.create(0, 1, 0) },
	["aylo.Collider3D"] = { shape = "capsule", radius = 0.3, halfHeight = 0.6 }, -- 1.8 m tall
	["aylo.RigidBody"] = { type = "kinematic" },
})
```

| Argument | Default | Meaning |
|---|---|---|
| `entity` | | the entity that moves: its `Collider3D` is the shape (without rotation: a capsule stands along Y), its `mask` says what blocks it |
| `from` | `(0, 0, 0)` | where it starts: its `Transform3D` position |
| `delta` | `(0, 0, 0)` | how far it would move with nothing in the way, in metres, the gravity included |
| `skin` | `0.02` | the gap, in metres, kept between it and what it touches |
| `maxSlides` | `4` | how many surfaces one move slides along before it stops |
| `stepHeight` | `0` | the highest step it climbs, in metres; `0` climbs none |
| `maxSlope` | `45` | the steepest ground it walks on, in degrees, from `0` to below `90` |

| Result | Meaning |
|---|---|
| `position` | where it ends: write it to its `Transform3D` |
| `grounded` | whether it stands on walkable ground (within twice the `skin` below it) |
| `groundNormal` | that ground's normal, pointing up out of it; `(0, 0, 0)` when not grounded |
| `ground` | the entity it stands on; null when not grounded |
| `groundBody` | the entity of that ground's [body](#a-body-made-of-several-shapes), a moving platform you can follow; null when not grounded |

The call fails with `aylo.physics.moveAndSlide3D: entity <n> has no Collider3D` for an entity without one, and when
`skin` or `stepHeight` is negative or `maxSlope` is not from `0` to below `90`. Like everything physics does, it gives
the same result on the server and on a client that predicts its player from the same bodies (see
[Prediction](networking.md#prediction)).

## A body made of several shapes

A table is a top and four legs, a robot is a chest and a head: one thing that moves as one, with more than one shape.
Give the parent its collider and its `aylo.RigidBody`, and each other shape to a **child with a collider and no
`aylo.RigidBody`**. The children join the body of the parent, in 2D and in 3D.

```luau
engine.ecs.component("game.Part", { fields = { damage = "f32" } })

engine.ecs.system("game.SpawnRobot", {
	phase = "Startup",
	run = function(ctx)
		local robot = ctx.commands:spawn({
			["aylo.Transform3D"] = { position = vector.create(0, 1, 0) },
			["aylo.Collider3D"] = { size = vector.create(1, 2, 1) }, -- the chest
			["aylo.RigidBody"] = { type = "kinematic" },
			["game.Part"] = { damage = 10 },
		})
		local head = ctx.commands:spawn({
			["aylo.Transform3D"] = { position = vector.create(0, 1.4, 0) }, -- from the robot's centre
			["aylo.Collider3D"] = { shape = "sphere", radius = 0.4 }, -- the head
			["game.Part"] = { damage = 50 },
		})
		ctx.commands:setParent(head, robot)
	end,
})
```

A hit names the shape that was touched, so the head can hurt more than the chest. `entity` is the part, `body` is the
robot:

```luau
engine.ecs.system("game.Shoot", {
	phase = "Update",
	calls = { "aylo.physics.raycast3D" },
	run = function(ctx)
		local hit = engine.physics.raycast3D(ctx, vector.create(0, 2.4, 5), vector.create(0, 0, -1), 50)
		local part = hit and ctx:get(hit.entity, "game.Part")
		if part then
			print("hit", hit.entity, "of robot", hit.body, "for", part.damage)
		end
	end,
})
```

The events do the same: `first` and `second` are the shapes, `firstBody` and `secondBody` their bodies. A pair of
shapes sends its own start and end, so a table that lands on its four legs sends four `aylo.CollisionStarted`.

- **Each shape keeps its own settings**: its `layer` and `mask`, its `friction` and `restitution`, and `sensor`. A child
  with `sensor = true` is a zone that follows the body: the reach of a sword, the feet of a character.
- **The mass is the one of the `aylo.RigidBody`**, spread over the shapes. A sensor weighs nothing.
- **Moving a child** (its `Transform`) moves its shape in the body, and keeps what it touches. Changing its collider,
  adding or removing a child makes the body again: it keeps its speed, and its contacts start over.
- **A child with its own `aylo.RigidBody` is another body.** Link it with a [joint](#joints) if it must stay attached; a
  joint names the entity with the `aylo.RigidBody`, never a part.
- **A child that is not under a body keeps its own**: without an `aylo.RigidBody` and a collider on an entity above it, it
  is a wall like any other.
- A force or an impulse on a part pushes the whole body, and `moveAndSlide` moves the entity's own collider, without its
  children's.

## Joints

A joint links a body to another one, or to a point of the world: a door on its frame, a lamp on its rope, a lift on its
rail. Put an `aylo.Joint` (2D) or an `aylo.Joint3D` (3D) on the body that moves, and name the other entity in
`connected`. Both need a collider, and one of them at least a dynamic `aylo.RigidBody`.

```luau
engine.ecs.component("game.Door", { fields = { open = "bool" } })

engine.ecs.system("game.SpawnDoor", {
	phase = "Startup",
	run = function(ctx)
		local frame = ctx.commands:spawn({
			["aylo.Transform3D"] = { position = vector.create(0, 1, 0) },
			["aylo.Collider3D"] = { size = vector.create(0.2, 2, 0.2) },
		})
		ctx.commands:spawn({
			["game.Door"] = { open = true },
			["aylo.Transform3D"] = { position = vector.create(0.6, 1, 0) },
			["aylo.Collider3D"] = { size = vector.create(1, 2, 0.1) },
			["aylo.RigidBody"] = { mass = 20 },
			["aylo.Joint3D"] = {
				type = "hinge",
				connected = frame,
				anchor = vector.create(-0.6, 0, 0), -- the frame's place, seen from the door's centre
				useLimits = true,
				lower = 0,
				upper = math.rad(90),
				motor = true,
			},
		})
	end,
})
```

The joint takes the two bodies where they are when it is created, and that place is its **zero**: here the door is closed
at 0 and open at 90 degrees. To open it, a system runs the joint's motor:

```luau
engine.ecs.system("game.MoveDoors", {
	phase = "FixedUpdate",
	query = { read = { "game.Door" }, write = { "aylo.Joint3D" } },
	before = { "aylo.Physics.SyncJoints" },
	run = function(ctx)
		for _, door, joint in ctx.query do
			joint.motorSpeed = if door.open then 2 else -2
		end
	end,
})
```

| `type` | What the body can still do | For |
|---|---|---|
| `"fixed"` | nothing: the two bodies move as one | a crate stuck on a cart |
| `"hinge"` | turn at the `anchor` (in 3D, around `axis`) | a door, a wheel, a chain link |
| `"distance"` | move freely, the two anchors staying at a distance | a rope, a rod |
| `"slider"` | move along `axis`, without turning | a drawer, a lift, a piston |
| `"cone"` | turn every way at the `anchor`, within a cone around `axis` (`aylo.Joint3D` only) | a shoulder, a lamp on its chain |

The fields are the same in 2D and in 3D, with vec2 or vec3 vectors. Distances are in world units in 2D and in metres in
3D; angles are in radians, clockwise on screen in 2D.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `type` | string | `"fixed"` | the kind of joint (above) |
| `connected` | entity | none | the other body; none links to the world, where the body is |
| `anchor` | vector | zero | where the joint holds this body, from its position and in its axes: the hinge of a door |
| `connectedAnchor` | vector | zero | `"distance"`, and any type with `useRest`: where it holds the other body, in that body's axes; with no `connected`, a point of the world |
| `axis` | vector | `(1, 0)` in 2D, `(0, 1, 0)` in 3D | the direction of a `"slider"`, a 3D `"hinge"` or a `"cone"`, in this body's axes |
| `useLimits` | bool | `false` | whether `lower`, `upper` and `swing` apply |
| `lower`, `upper` | f32 | `0` | how far the body goes from the zero: an angle for a `"hinge"` (`lower` from -pi to 0, `upper` from 0 to pi) and the twist of a `"cone"`, a distance for a `"slider"`. For a `"distance"`, the shortest and longest length |
| `swing` | f32 | `0` | `"cone"`: how far from the axis the body swings, up to pi |
| `motor` | bool | `false` | `"hinge"` and `"slider"`: drives the joint |
| `motorSpeed` | f32 | `0` | the speed the motor reaches, per second; negative goes the other way, `0` holds in place |
| `motorForce` | f32 | `0` | the most force (or torque, for a hinge) the motor uses; `0` for no maximum |
| `friction` | f32 | `0` | a force (or torque) that slows the joint when no motor runs |
| `collide` | bool | `false` | whether the two linked bodies still collide with each other |
| `useRest` | bool | `false` | `aylo.Joint3D` only: the zero is the place `connectedAnchor` and `rest` describe, not where the bodies are |
| `rest` | quaternion `{ x, y, z, w }` | the identity | with `useRest`: how this body is turned at the zero, in the other body's axes (in the world with no `connected`) |

- **Limits.** Without `useLimits`, a hinge turns and a slider moves without end, and a `"distance"` keeps the length it
  starts with (a rod). With `lower = 0`, a `"distance"` is a rope: slack until it reaches `upper`. A motor stops at the
  limit.
- **The end of a joint.** Remove the component to undo the joint. When one of the two entities is despawned the joint
  goes too, and the other is free; if it was `connected`, the component is removed from the body that had it.
- **Changing one.** The motor, the limits, `friction` and `collide` change without moving the zero. A new `type`,
  `connected`, `anchor`, `connectedAnchor`, `axis`, `useRest` or `rest` makes the joint again, where the bodies are.
- **A zero of your own.** To link a body that is already bent (a door spawned half open, a knee), set `useRest`: give the
  hinge's place on both bodies, `anchor` and `connectedAnchor`, and `rest`. The limits then count from there, and the
  joint pulls the body back if it starts outside them.
- **One joint per body.** An entity has one `aylo.Joint`, but any number of joints can name it in `connected`: a chain is
  links that each name the one before.
- **On the server.** Joints are simulated by the server and are not sent to clients, which receive where the bodies are.

!!! warning "Move a jointed body with its joint"
    Writing the `Transform` of a body linked to the world or to a fixed post pulls it back at the next step, hard. Move the
    `connected` body, run the motor, or remove the joint first.

### A rope and a lift

```luau
-- 2D: a lamp that hangs at most 120 units under a hook of the world
ctx.commands:spawn({
	["aylo.Transform2D"] = { position = { x = 400, y = 150 } },
	["aylo.Collider"] = { shape = "circle", radius = 12 },
	["aylo.RigidBody"] = {},
	["aylo.Joint"] = {
		type = "distance",
		connectedAnchor = { x = 400, y = 100 }, -- nothing connected: a point of the world
		useLimits = true,
		upper = 120,
	},
})
-- 3D: a platform that goes up 4 metres and stays there; give it motorSpeed = -1 to bring it down
ctx.commands:spawn({
	["aylo.Transform3D"] = { position = vector.create(0, 0, 0) },
	["aylo.Collider3D"] = { size = vector.create(2, 0.2, 2) },
	["aylo.RigidBody"] = { mass = 200 },
	["aylo.Joint3D"] = {
		type = "slider",
		axis = vector.create(0, 1, 0),
		useLimits = true,
		upper = 4,
		motor = true,
		motorSpeed = 1,
		motorForce = 5000, -- newtons: enough for its 200 kg and a few players
	},
})
```

### In a capsule

A joint names another node of its file by its path (see [Naming another node](capsule-format.md#naming-another-node)):

```
# actors/gate.actor
[node path="."]

[node path="Post"]
aylo.Transform3D = { position = (0, 1, 0) }
aylo.Collider3D = { size = (0.2, 2, 0.2) }

[node path="Panel"]
aylo.Transform3D = { position = (0.6, 1, 0) }
aylo.Collider3D = { size = (1, 2, 0.1) }
aylo.RigidBody = { mass = 20 }
aylo.Joint3D = { type = "hinge", connected = "Post", anchor = (-0.6, 0, 0), friction = 5 }
```

A character whose bones are linked bodies is a ragdoll: see [Fall down: ragdolls](animation.md#fall-down-ragdolls),
which makes the bodies and the joints for you.

## The debug view

With `"aylo.PhysicsDebug"` in `plugins` (client only), F3 toggles outlines of the colliders, arrows for the velocities and
lines for the [joints](#joints), in 2D and in 3D (drawn in the 3D world, by a renderer that draws 3D).
A mesh or a height field shows its triangles, or only its box above 20,000 of them. `physicsDebug.drawAll = true` draws them for every entity; otherwise only entities with an `aylo.PhysicsDebug` component
are drawn, its `shape` field showing the collider and the joint.
