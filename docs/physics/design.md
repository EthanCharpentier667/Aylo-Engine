# Physics Design

This document describes the physics of the AYLO Engine as implemented: a 2D physics plugin for the ECS, built on
[Jolt Physics](https://github.com/jrouwe/JoltPhysics). It covers the components, the systems and their order, the
events, the scene queries, the network modes and how gameplay uses them. Why Jolt, and the alternatives that were
weighed, are in [`../benchmarks/physics.md`](../benchmarks/physics.md); this document records what was built from
that plan and where it differs.

> Snippets omit the Epitech header and most `[[nodiscard]]`/`noexcept` for brevity. Names are relative to
> `aylo::plugins::physics` unless qualified.

## Contents

1. [Scope](#1-scope)
2. [Where it lives](#2-where-it-lives)
3. [Units and axes](#3-units-and-axes)
4. [Components](#4-components)
5. [The plugin and its systems](#5-the-plugin-and-its-systems)
6. [Bodies and syncing](#6-bodies-and-syncing)
7. [Collision layers](#7-collision-layers)
8. [Contact events](#8-contact-events)
9. [Scene queries and `moveAndSlide`](#9-scene-queries-and-moveandslide)
10. [Network modes and prediction](#10-network-modes-and-prediction)
11. [Debug view](#11-debug-view)
12. [Performance](#12-performance)
13. [Using it from gameplay](#13-using-it-from-gameplay)
14. [Differences with the benchmark's plan](#14-differences-with-the-benchmarks-plan)
15. [3D bodies](#15-3d-bodies)
16. [Joints](#16-joints)

## 1. Scope

- **2D first.** Bodies move in the XY plane (Jolt's `EAllowedDOFs::Plane2D`); every shape is a 2D shape extruded
  in Jolt, and 3D bodies in the same world (see [3D bodies](#15-3d-bodies)).
- **An ECS plugin, nothing else.** Gameplay never sets Jolt up, never sees a Jolt type and never steps a world: it
  writes components, reads events and calls a resource.
- **The server is authoritative.** Only the server (and a standalone game) simulates. Clients keep query-only bodies
  for prediction and the debug view.

## 2. Where it lives

```
src/aylo/plugins/physics/          namespace aylo::plugins::physics
├── PhysicsPlugin.hpp/.cpp          the plugin: registers, inserts the world, adds the systems
├── PhysicsWorld.hpp/.cpp           the resource: one Jolt world (pImpl, no Jolt in the header)
├── PhysicsSettings.hpp             how the world is built
├── Collider.hpp, RigidBody.hpp     what gameplay writes
├── ColliderPart.hpp                a child's collider merged into the body above it (section 6)
├── Velocity.hpp                    opt-in speed, read and written back
├── PhysicsHandle.hpp               internal: entity → body
├── ColliderAssets.hpp/.cpp         the triangles and heights of the mesh and height field colliders (section 15)
├── Joint.hpp, Joint3D.hpp          what links two bodies (section 16)
├── CollisionEvents.hpp             CollisionStarted/Ended, TriggerEntered/Exited
├── QueryFilter.hpp                 what a scene query sees
├── MoveAndSlide.hpp/.cpp           kinematic move for predicted systems
├── ComponentOptions.hpp            how Collider and RigidBody are registered (replicated)
├── exceptions/PhysicsExceptions.hpp
├── detail/                         Jolt only: runtime, math, layers, body settings, contacts, joints, query filters,
│                                   geometry shapes, compound bodies, child colliders
└── debug/                          namespace physics::debug: PhysicsDebug, PhysicsDebugSettings, PhysicsDebugPlugin
```

- **Jolt is a private package of the `plugins` target** (`joltphysics 5.6.x`, `object_layer_bits = "32"`, declared
  in `src/aylo/plugins/xmake.lua`). Only `.cpp` files and `detail/` include it; no public header does, so
  `plugins` still exposes nothing but the ECS and glm to its users. The benchmark's open question (a separate
  `physics` target or an exception in `plugins`) was settled this way: Jolt is linked once, in the static
  `plugins` library, which matters because Jolt keeps process-wide globals (allocator, factory, registered types).
- **`detail::JoltRuntime`** sets those globals up once per process and tears them down when the last world goes. It
  is refcounted and guarded by a mutex, so several rooms can build their worlds on their own threads.
- **No dependency on the network.** `plugins` includes nothing from `network` or `replication`; replication is an ECS
  option on two components (see [Network modes](#10-network-modes-and-prediction)).

## 3. Units and axes

The API speaks the engine's units; the conversion happens inside `PhysicsWorld` (`detail/JoltMath.hpp`).

| | Engine (API) | Jolt |
|---|---|---|
| Distance | world units (pixels today) | meters: `world / PhysicsSettings::unitsPerMeter` (32 by default) |
| Y axis | down, like `Transform` | up |
| Angles | radians, clockwise on screen | radians, counter-clockwise around Z |
| Speed | world units per second | meters per second |

Jolt's margins and sleep thresholds are tuned for objects about a meter big, hence `unitsPerMeter`: a 32-pixel ship
is one meter. The 3D bodies need no conversion: `Transform3D` is in metres, Y up, as Jolt ([section 15](#15-3d-bodies)).

## 4. Components

All are plain data, reflected with `AYLO_ECS_COMPONENT`, so they can be replicated and written from Luau.

| Component | Written by | Replicated | Role |
|---|---|---|---|
| `Collider` | gameplay | every change | shape (`kBox` size, `kCircle` radius, `kCapsule` radius + halfHeight), offset, sensor, friction, restitution, `layer` / `mask` |
| `RigidBody` | gameplay | every change | `kStatic` / `kKinematic` / `kDynamic`, mass, damping, gravity scale, `fixedRotation`, `continuousCollision` |
| `Velocity` | gameplay and the plugin | no | linear (units/s) and angular (rad/s) speed; opt-in |
| `PhysicsHandle` | the plugin | no | the Jolt body id, meaningful in its own world only |
| `Collider3D` | gameplay | every change | the 3D family's collider: `kBox` size (vec3), `kSphere` radius, `kCapsule` radius + halfHeight, `kMesh` and `kHeightfield` asset + size, offset (vec3), and the same material and layer fields |
| `Velocity3D` | gameplay and the plugin | no | linear (m/s) and angular (rad/s around each world axis) vec3; opt-in, as `Velocity` |
| `Joint`, `Joint3D` | gameplay | no | links the entity's body to another one or to the world: [section 16](#16-joints) |

- **An entity gets a body when it has a `Collider` and a `Transform`.** Without a `RigidBody` it is static, unless it is
  a child of a body: its collider is then [part of that body](#bodies-made-of-several-colliders).
- **`Velocity` is opt-in.** Only entities that have one are synced: a `Velocity` gameplay changed is given to the body
  before the step, and a dynamic body writes its velocity back after it.
- **Forces and impulses are calls, not components:** `PhysicsWorld::applyForce`, `applyImpulse` and `applyTorque`
  queue them for the next step, which then forgets them.

## 5. The plugin and its systems

```c++
app.addPlugins(aylo::ecs::MinimalPlugins{})  // Time: the fixed tick the physics steps with
    .addPlugin(PhysicsPlugin{PhysicsSettings{.gravity = {0.0F, 0.0F}}});
```

`PhysicsPlugin` adds the `TransformPlugin`, registers the components and the four events, inserts the
`PhysicsWorld` resource, and adds six systems to `FixedUpdate`, in this order:

| System | Side | Does |
|---|---|---|
| `aylo.Physics.SyncBodies` | every side | one body per entity with a `Collider` and a `Transform`: creates, rebuilds (when `Collider` or `RigidBody` changed), destroys (despawned, component removed); keeps `PhysicsHandle` |
| `aylo.Physics.SyncToPhysics` | every side | server: kinematic bodies move to their `Transform`, others follow a `Transform` gameplay moved (teleport), changed `Velocity`s reach the bodies. Client mode: every body is teleported to its `Transform` |
| `aylo.Physics.SyncJoints` | server | one joint per entity with a `Joint` or a `Joint3D`, made where the two systems above put the bodies |
| `aylo.Physics.Step` | server | applies the queued forces and impulses, steps the world by `Time::fixedDelta` |
| `aylo.Physics.SyncFromPhysics` | server | writes the pose of the bodies that moved to `Transform`, the velocity of dynamic bodies to `Velocity` |
| `aylo.Physics.Events` | server | sends the contacts of the step as ECS events |

"Server" means `Side::kServer`, so standalone runs it too. Game systems place themselves by these names, which are
public constants of `PhysicsPlugin`:

- **moving things by `Transform` or `Velocity`:** after `kSyncBodiesSystem`, before `kSyncToPhysicsSystem`;
- **changing a joint (its motor, its limits):** before `kSyncJointsSystem`;
- **forces and impulses:** before `kStepSystem`;
- **reading positions the physics wrote:** after `kSyncFromPhysicsSystem`;
- **reacting to contacts:** after `kEventsSystem`.

`TransformPlugin` then computes `GlobalTransform` in `PostUpdate`, as for any entity.

A game run by the `Engine` can add it from `project.luau` instead of C++ (see `../engine/design.md`, *Generic
plugins*): `PhysicsSettings::fromSettings()` reads the `physics` section, every field but none required.

```lua
engine.settings.plugins = { "aylo.Physics" }
engine.settings.physics.gravity = { 0, 0 }     -- { x, y }, world units per second squared, Y down
engine.settings.physics.unitsPerMeter = 32
-- maxBodies, maxBodyPairs, maxContactConstraints, tempAllocatorBytes: positive integers
```

## 6. Bodies and syncing

- **Rebuild on change.** A changed `Collider` or `RigidBody` rebuilds the body (Jolt shapes are immutable); a moving
  body keeps its velocity. Its contacts restart, so a rebuilt pair sends no `CollisionEnded`.
- **Destroy without callbacks.** The ECS does not report despawns or removed components, so `SyncBodies` runs a body
  pass: it touches every entity that still qualifies, and `endBodyPass()` destroys the bodies it did not see.
- **Echo-free sync.** The world remembers the last pose and velocity it gave each body or read from it
  (`isOutOfSync`, `isVelocityOutOfSync`). A `Transform` the physics wrote itself is therefore never taken for a
  teleport by gameplay, and only bodies whose pose changed write their `Transform`: sleeping bodies never mark it
  changed, so replication does not send them.
- **Bodies with a parent.** Bodies live in the world, and `Transform` is relative to the parent. The plugin computes
  their pose with `transform::WorldPoses` from the `Transform`s and `Parent`s of the tick: it cannot read
  `GlobalTransform`, computed after `FixedUpdate`, and a propagation system there would conflict with every gameplay
  system writing `Transform`. With no child body, nothing is computed. Static and kinematic children follow their
  parent. A dynamic child stays where the simulation put it when its parent moves, as a `Rigidbody` does in Unity: its
  `Transform` is written back relative to its parent every tick, parents first, and only a `Transform` gameplay changed
  (`isLocalOutOfSync()`) teleports it. To make a body follow, use a kinematic one, or a [joint](#16-joints).
- **Kinematic bodies** move to their `Transform` with `MoveKinematic` (they push dynamic bodies on their way), or at
  their `Velocity` on the ticks gameplay did not move them.

### Bodies made of several colliders

A child with a collider and **no `RigidBody`** is part of the nearest entity above it that has a `RigidBody`, when that
one has a collider of the same family: the two are one body, which moves as one. A child with a `RigidBody` keeps its
own, and so does one without such an entity above it (the pieces of a static level). `detail::ChildColliders` finds
the parts each tick, in 2D and in 3D, and gives them to `createBody` as `ColliderPart`s; a part has no `PhysicsHandle`.

- **One shape.** `detail::makeCompound` puts the parts in a Jolt `StaticCompoundShape`, the body's own collider first.
  The pose of a part comes from the local poses between it and the body (their scale moves it, and never resizes a
  collider). The mass is the `RigidBody`'s, spread over the solid parts: a sensor weighs nothing.
- **A part that moves keeps the body.** `syncParts()` compares the parts with those of the body. Moved only: the
  body gets a new shape, and keeps its velocity and its contacts. Another collider, a part more or less: it returns
  false and the body is rebuilt, as for a changed `Collider`.
- **Each part keeps its own layer, sensor and material.** Jolt has them per body, so the body gets the union of the
  layers and `detail::PartPairFilter` (a `SimShapeFilter`) decides part by part; `ContactCollector` sets the sensor flag
  and the material of each contact from the two parts. A kinematic body with a solid and a sensor part asks for the
  contacts with static bodies, and the filter keeps those of its sensors alone.
- **What a result names.** The entity is the one whose collider was touched, and `body`, `firstBody`... the entity of its
  body: the same for a body with one collider, so code written before keeps its meaning. `ignore` on a part or its body
  skips the whole body, and a force on a part pushes its body.
- **Limits.** A joint links bodies: it names the entity with the `RigidBody`, not a part. `moveAndSlide` sweeps the
  entity's own collider only. A mesh or a height field part makes the body impossible to be dynamic.

## 7. Collision layers

`Collider::layer` names the categories a collider belongs to and `Collider::mask` the ones it collides with: 15
categories, bits 0 to 14 (`kAllLayers`). **Two colliders collide only when each one's layer is in the other's mask**,
and two static bodies never do. Each game names its own categories:

```c++
constexpr std::uint32_t kObstacle = 1U << 0;
constexpr std::uint32_t kLaser = 1U << 1;
Collider{.shape = ShapeType::kBox, .size = {60.0F, 12.0F}, .layer = kLaser, .mask = kObstacle | kEnemyShip};
```

Inside Jolt, layer, mask, a static flag and a 3D flag are packed in a 32-bit `ObjectLayer` (`detail/Layers`: bits 0–14
the categories, inverted, 15–29 the mask, 30 static, 31 3D), which is why the package is built with
`object_layer_bits = "32"`. The categories are inverted so that a layer never has all its bits set, Jolt's invalid
layer: a body always has a category, so one of bits 0 to 14 is clear. The two flags pick the broad-phase tree, one
static and one moving tree per family: static bodies never cost a pair test against each other, and a family never
looks into the other's trees, so a 2D and a 3D body never meet.

## 8. Contact events

| Event | Sent when | Fields |
|---|---|---|
| `CollisionStarted` | two solid colliders start touching | `first`, `second`, `point`, `normal` (from first to second), `firstBody`, `secondBody` |
| `CollisionEnded` | they stop touching | `first`, `second`, `firstBody`, `secondBody` |
| `TriggerEntered` | a collider enters a sensor | `trigger` (the sensor), `other`, `triggerBody`, `otherBody` |
| `TriggerExited` | it leaves | `trigger`, `other`, `triggerBody`, `otherBody` |

- **One start and one end per pair of colliders**, whatever the number of contact points or triangles
  (`detail::ContactCollector` counts them). A body [made of several colliders](#bodies-made-of-several-colliders) sends
  one per part that touches.
- **Collected during the step, sent after it.** Jolt calls its `ContactListener` inside the step; the collector buffers
  the pairs and `aylo.Physics.Events` sends them on the room's thread, in the ECS.
- **Sleep is not a separation.** Jolt removes the contacts of bodies that fall asleep; the collector waits until after
  the step (`settle()`) to tell a real separation from a pair that merely went to sleep, so resting bodies do not send
  false `CollisionEnded`. Jolt only does so when no body of the pair is active: leaving a body that sleeps is an end.
- **No end for destroyed bodies.** A despawned entity, a removed collider or a rebuilt body forgets its pairs.
- **Two kinematic bodies send no contact.** They go through each other without a `CollisionStarted`; a kinematic
  sensor does see kinematic bodies, with `TriggerEntered` and `TriggerExited` (GyattRider 2 makes its riders sensors
  for its kinematic traffic).

## 9. Scene queries and `moveAndSlide`

`PhysicsWorld` answers queries in world units, against the bodies as of the last step plus those created since:

| Call | Returns |
|---|---|
| `raycast(origin, direction, maxDistance, filter)` | the closest `RayHit` (entity, point, normal, distance, body) |
| `raycastAll(...)` | every collider hit, closest first, one hit per collider |
| `shapeCast(shape, from, direction, maxDistance, filter)` | the first body a swept `Collider` shape would touch |
| `overlap(shape, at, filter)` | the entities overlapping a shape placed somewhere |

`QueryFilter{.mask, .ignore, .includeSensors}` picks what a query sees: the categories it sees (one way, whatever the
bodies' own masks), an entity to skip (the shooter), and whether sensors count (no by default).

`moveAndSlide` moves a shape by a delta **without stepping the world**: each shape cast stops it a skin away from what
it hits (`SlideSettings::skin`, 0.5 units, kept along the surface's normal) and the rest of the delta slides along the
surface, up to `maxSlides` surfaces. A shape that starts inside a body stays put. The entity overload sees the
collider's mask and never collides with the entity's own body:

```c++
transform->position = moveAndSlide(*world, ship, collider, transform->position, delta);
```

Queries and `moveAndSlide` sweep shapes without rotation.

### From scripts

The components (`aylo.Collider`, `aylo.RigidBody`, `aylo.Velocity`, with their enums as numbers: `shape` 0 box, 1
circle, 2 capsule) are plain data: scripts query them and spawn them with `ctx.commands`, and read the contact events
(`aylo.CollisionStarted`...) declared under `events`. A body's velocity and position are set by writing its
`Velocity` and `Transform`. The rest is [engine calls](../ecs/features/19-luau-bridge.md#engine-calls) the plugin
registers (`PhysicsCalls.hpp`), on every side:

| Call | Arguments | Result |
|---|---|---|
| `aylo.physics.raycast` | `origin`, `direction`, `maxDistance`, `mask`, `ignore`, `includeSensors` | `{hit, entity, point, normal, distance, body}` |
| `aylo.physics.shapeCast` | the shape fields of a `Collider` (`shape`, `size`, `radius`, `halfHeight`, `offset`), `from`, `direction`, `maxDistance`, the filter | as `raycast` |
| `aylo.physics.overlap` | the shape fields, `at`, the filter | `{count, first}`: call data holds no list |
| `aylo.physics.moveAndSlide` | `entity` (its `Collider` is the shape, its mask the filter), `from`, `delta`, `skin`, `maxSlides` | the position it ends at |
| `aylo.physics.applyForce`, `applyImpulse` | `entity`, `value` | nothing |
| `aylo.physics.applyTorque` | `entity`, `torque` | nothing |
| `aylo.physics.setGravity` | `gravity` | nothing |

A null `ignore` (the default) skips no entity. `raycastAll` has no call yet, for the same reason as `overlap`.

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

`engine.physics` (`PhysicsForms.luau`, registered by `addPhysicsForms()` from the library and the plugin's build, as
the other plugins' forms) gives each call as a form for a system's `run`: `engine.physics.raycast(ctx, origin,
direction, maxDistance, options)` and so on, 2D and 3D. A form checks its arguments (the shape's keys too, so a
misspelled field fails), takes a collider read from a query as its shape, makes the call through `ctx.call` (so it is
listed in `calls` as the call is), prefixes the call's errors with its name, and returns `nil` for a query that hit
nothing and two values (count, first) for an overlap. See `manual/pages/physics.md#forms`.

## 10. Network modes and prediction

```
                 server (RunMode::kServer)                       client (RunMode::kClient)
gameplay ─▶ Transform ─▶ SyncToPhysics ─▶ Step ─▶ Transform      replication ─▶ Transform
                         (bodies follow)  (Jolt)  (written back)                    │
                                                                  SyncToPhysics: teleport every body
replicated: Collider, RigidBody (+ the game's own components)     queries, moveAndSlide, debug view
```

- **What is replicated:** `Collider` and `RigidBody`, on every change, through `kColliderOptions` and
  `kRigidBodyOptions` (`ComponentOptions.hpp`). Every plugin that registers them uses these constants, because a
  component registered twice with other options is refused. `Velocity` and `PhysicsHandle` stay local.
- **The physics knows nothing of the network.** Replication is an `ecs::ComponentOptions` flag, which `replication`
  reads generically, as for any game component.
- **Clients build bodies but never step.** `SyncBodies` runs on every side; in client mode the plugin registers the
  teleporting variant of `SyncToPhysics` under the same name, and `Step`, `SyncFromPhysics` and `Events` never run.
  Jolt frees the broad phase nodes of removed bodies only when it steps, so the client variant ends with
  `PhysicsWorld::releaseBroadPhase()` (`OptimizeBroadPhase`, only when bodies came or went); without it the node pool
  runs out and Jolt aborts.
  The client's bodies follow the `Transform` replication (or the game) writes, so scene queries answer against the
  same scene as the server. The same name matters: the schedule refuses unordered systems touching the same data even
  in a mode where one of them never runs, so a new system would break every game system placed around
  `SyncToPhysics`.
- **Prediction does not step.** A predicted system replays its inputs with `moveAndSlide`; the server runs the same
  code, so both agree in the common case (tested: a ship sliding along a wall ends at the same position on both
  sides). Collisions with other entities use their interpolated positions; a rare mismatch is corrected by the
  server.
- **Standalone** runs everything as the server does.

The duel game (`src/aylo/engine/main.cpp`) shows the whole loop: the server moves the ships with `moveAndSlide`
along the obstacles, the lasers are dynamic bodies whose `CollisionStarted` ends the game, and the clients add the
physics plugin too (so both sides register the same replicated components) plus the debug view on F3.

### Determinism between platforms

Prediction works only if the client computes what the server computed: a result that differs by one bit is a correction.
Jolt is built without `CROSS_PLATFORM_DETERMINISTIC`, so the question is how often a client on another platform is
corrected for that reason alone.

`examples/plugins/PhysicsDeterminism` measures it. A machine records a server's run to a file; another takes each state
of the file, applies the same input and compares the bytes of its result with the next state. The run has 8 characters
in 3D and 8 in 2D, each walking for a minute (28 800 ticks per family) into slopes, stairs, turned boxes, boulders and
pillars, then 150 boxes dropped in a heap that each machine steps by itself for 10 seconds.
`.github/workflows/physics-measures.yml` runs it for every pair of Linux (x86-64, clang), Windows (x86-64, MSVC) and
macOS (arm64, Apple Clang), with three builds: `off` (ours), `jolt` (`CROSS_PLATFORM_DETERMINISTIC`), `strict` (`jolt`,
and the plugin's own code without fused operations).

| Build | Pair | Corrected ticks, `moveAndSlide3D` | Corrected ticks, `moveAndSlide` | The boxes part at | Farthest box after 10 s |
|---|---|---:|---:|---|---:|
| `off` | same platform (3 pairs) | 0 | 0 | never | 0 m |
| `off` | Linux and macOS | 0 | 0 | tick 114 | 10.5 m |
| `off` | Linux and Windows | 0 | 0 | tick 1 | 14.0 m |
| `off` | macOS and Windows | 0 | 0 | tick 1 | 15.0 m |
| `jolt` | all 9 pairs | 0 | 0 | never | 0 m |
| `strict` | all 9 pairs | 0 | 0 | never | 0 m |

**Decision: `CROSS_PLATFORM_DETERMINISTIC` stays off.** It would remove no correction, since there is none: the scene
queries `moveAndSlide` is made of already give the same bits everywhere. What differs is a simulation that each machine
steps by itself, and only the server steps.

- **It must change if a client ever steps** (predicted dynamic bodies, rollback, lockstep): two machines then part in
  the first tick, and `jolt` alone is enough to keep them together. What it costs in time was not measured.
- **The zeros were checked.** The characters stand on something for about half of their ticks, each at a thousand
  different heights. A state of the file with its last bit flipped is counted, and so is another version of
  `moveAndSlide3D` (263 ticks out of 28 800).
- **What it covers**: these three compilers, with SSE2 on x86-64, as the package builds Jolt. Building it with
  `inst_fmadd` or AVX2 on some machines only needs a new measure.

## 11. Debug view

`physics::debug::PhysicsDebugPlugin`, client side, after the `GraphicsPlugin`, draws collider outlines, velocity
arrows and joints as `Shape`s (one `kRect` / `kCircle` / `kCapsule` per outline, three `kLine` per arrow, two per joint:
from the body to its anchor, then to the other body), after the sprites:

- **per entity**, with a `PhysicsDebug{shape, velocity, color}` component, like gizmos in Unity;
- **for every collider**, with `PhysicsDebugSettings::drawAll`;
- **F3** (`toggleKey`) flips `enabled`, ignoring OS auto-repeat.

It draws from the components (`Collider`, `GlobalTransform`, `Velocity`, `Joint`), not from Jolt, so it shows where
sprites are drawn and works without bodies. Joints are not replicated, so they show in a standalone game and in the
editor, not on a network client. It is a separate plugin and component on purpose: the headless server has no
renderer, and toggling debug must never rebuild a body.

From `project.luau`, `"physicsDebug"` in `engine.settings.plugins` adds it on the client side (a server skips it), with
the `physicsDebug` section read by `PhysicsDebugSettings::fromSettings()`: `enabled`, `drawAll`, `outlineThickness` and
`velocityScale` (the toggle key and the color keep their defaults).

## 12. Performance

`examples/plugins/PhysicsBenchmark` measures a room as the server runs it: an `App` in server mode with the physics
plugin, ticked by hand, one thread per room. The arena holds bullets (dynamic circles bouncing off walls and enemies,
never off each other) and enemies (kinematic boxes patrolling), one enemy for four bullets.

```sh
xmake f -m release --PhysicsBenchmark=y && xmake run PhysicsBenchmark   # --quick, --runs N, --steps N
```

Results on an Apple M2 (4 performance + 4 efficiency cores), release build, median of 5 runs of 300 ticks; "tick" is
the whole plugin (sync + step + write-back + events), "step" Jolt's part of it:

| Bodies per room | Rooms | Tick (ms) | Step (ms) | µs per body | p99 tick (ms) | Rooms per core at 60 Hz |
|---:|---:|---:|---:|---:|---:|---:|
| 100 | 1 | 0.043 | 0.022 | 0.43 | 0.07 | ~390 |
| 100 | 8 | 0.049 | 0.024 | 0.49 | 0.19 | ~340 |
| 1 000 | 1 | 0.57 | 0.36 | 0.57 | 0.79 | ~29 |
| 1 000 | 4 | 0.60 | 0.37 | 0.60 | 0.74 | ~28 |
| 1 000 | 8 | 0.64 | 0.39 | 0.64 | 1.7 | ~26 |
| 5 000 | 1 | 5.9 | 4.7 | 1.2 | 7.6 | ~3 |
| 5 000 | 4 | 6.1 | 4.9 | 1.2 | 7.7 | ~3 |
| 5 000 | 8 | 8.5 | 6.4 | 1.7 | 18–20 | ~2 |

- **A room of a few hundred bodies costs well under a millisecond per tick**: physics is not what fills the room
  budget of a 2D game. 1 000 bodies use under 4 % of a core at 60 Hz.
- **Rooms scale with cores**, one thread each, with no shared state but the refcounted runtime. On the M2, 8 rooms
  land on the efficiency cores too, hence the slower 8-room rows.
- **The ECS share** (tick minus step: syncing `Transform`, `Velocity`, events) is about a third of the tick at 1 000
  bodies and a fifth at 5 000.
- **Reproducibility:** ticks are summed up by their median, which a preempted tick does not move; two full runs on the
  same machine agree within about 5 %. Capacities (`maxBodyPairs`, `maxContactConstraints`) are sized per room by the
  benchmark; a row would say "contacts dropped" if Jolt ran out.

### A job pool for the rooms?

Each room steps on its own thread, with Jolt's `JobSystemSingleThreaded`. Jolt can also split a step in jobs, run by a
pool of threads that all the rooms would share. `examples/plugins/PhysicsJobPool` compares the two: every room ticks flat
out on its own thread, with and without the pool (one thread per core but one). "Arena" is spheres that hardly touch,
"piles" is stacks of boxes, where the solver has the most to do.

```sh
xmake f -m release --PhysicsJobPool=y && xmake run PhysicsJobPool   # --runs N, --steps N, --threads N, --jolt-pool
```

The median step of a room, on an Apple M2 (pool of 7, median of 5 runs of 300 steps), then what the pool does to the
steps per second of the whole machine, all rooms together (above 1, the pool wins), there and on the runners of the CI
(Linux and Windows: 4 threads, macOS: 3; they are shared machines, so read them as a trend):

| Scene | Bodies per room | Rooms | Alone (ms) | Pool (ms) | M2 | Linux | Windows | macOS |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| arena | 100 | 1 | 0.033 | 0.075 | 0.44 | 0.59 | 0.87 | 0.63 |
| arena | 100 | 4 | 0.025 | 0.119 | 0.21 | 0.58 | 0.37 | 0.95 |
| arena | 100 | 8 | 0.027 | 0.100 | 0.44 | 0.68 | 0.07 | 0.97 |
| arena | 1 000 | 1 | 0.286 | 0.213 | 1.34 | 1.40 | 1.57 | 1.72 |
| arena | 1 000 | 4 | 0.288 | 0.411 | 0.72 | 0.81 | 0.87 | 0.92 |
| arena | 1 000 | 8 | 0.292 | 0.350 | 0.82 | 0.85 | 0.80 | 0.94 |
| arena | 5 000 | 1 | 1.584 | 0.851 | 1.85 | 1.89 | 1.90 | 2.21 |
| arena | 5 000 | 4 | 1.697 | 1.918 | 0.85 | 0.86 | 0.81 | 0.95 |
| arena | 5 000 | 8 | 1.762 | 2.573 | 0.73 | 0.95 | 0.94 | 0.98 |
| piles | 100 | 1 | 0.091 | 0.112 | 0.82 | 1.16 | 1.48 | 1.35 |
| piles | 100 | 4 | 0.094 | 0.171 | 0.56 | 0.79 | 1.04 | 0.91 |
| piles | 100 | 8 | 0.095 | 0.124 | 0.87 | 0.83 | 0.51 | 0.89 |
| piles | 1 000 | 1 | 1.049 | 0.439 | 2.38 | 2.19 | 2.23 | 2.08 |
| piles | 1 000 | 4 | 1.116 | 1.126 | 0.98 | 0.91 | 0.82 | 0.98 |
| piles | 1 000 | 8 | 1.141 | 1.564 | 0.81 | 0.97 | 0.96 | 0.81 |
| piles | 5 000 | 1 | 5.364 | 1.732 | 3.06 | 2.55 | 2.76 | 2.48 |
| piles | 5 000 | 4 | 5.968 | 5.693 | 1.04 | 0.93 | 0.78 | 0.89 |
| piles | 5 000 | 8 | 8.359 | 9.776 | 0.86 | 0.96 | 1.41 | 1.03 |

**Decision: one thread per room, no pool.**

- **With several rooms the pool loses**, nearly everywhere: the rooms keep the cores busy already, and the jobs add
  their own cost. The slowest steps (p99) get worse too.
- **It only helps one big room alone on its machine**, from about 1 000 bodies: 1.3 to 3 times faster. There, a step is
  0.3 to 5 ms of the 16.7 ms of a tick without it: nothing to win until a game simulates several thousand bodies in one
  world. That would be a setting for that game, not the default.
- **Jolt's own `JobSystemThreadPool` cannot be shared**: its queue holds 1 024 jobs, and with 8 rooms of 100 bodies
  every thread ends up waiting for a place in it, for ever. The pool measured is one written for the program.

## 13. Using it from gameplay

```c++
// A wall, a dynamic crate and a kinematic ship.
commands.spawn().add(Transform{.position = {400.0F, 580.0F}}).add(Collider{.size = {800.0F, 40.0F}});
commands.spawn()
    .add(Transform{.position = {200.0F, 100.0F}})
    .add(Collider{.shape = ShapeType::kBox, .size = {48.0F, 48.0F}})
    .add(RigidBody{.mass = 10.0F});
commands.spawn()
    .add(Transform{.position = {80.0F, 300.0F}})
    .add(Collider{.shape = ShapeType::kCapsule, .radius = 8.0F, .halfHeight = 16.0F, .layer = kShip, .mask = kScenery})
    .add(RigidBody{.type = BodyType::kKinematic})
    .add(Velocity{.linear = {300.0F, 0.0F}});

// A kick, before the step.
void kick(aylo::ecs::ResMut<PhysicsWorld> world, ...) { world->applyImpulse(crate, {2000.0F, -4000.0F}); }

// Hits, after the events.
void onHit(aylo::ecs::EventReader<CollisionStarted> hits) { for (const CollisionStarted& hit : hits) { ... } }

// A laser: the first enemy or wall ahead of the ship, never the ship itself.
const auto hit = world->raycast(muzzle, {1.0F, 0.0F}, 1000.0F, QueryFilter{.mask = kEnemy | kWall, .ignore = ship});
```

Errors (invalid shapes, layers or settings, a full world) throw `exceptions::PhysicsException`.

Examples: `examples/plugins/physics` (headless scene: every body type, layers, events, a raycast, `moveAndSlide`),
`examples/plugins/PhysicsDebug` (the debug view in a window), `examples/plugins/PhysicsBenchmark`, `examples/plugins/PhysicsJobPool` and
`examples/plugins/PhysicsDeterminism` (the measures of sections 10 and 12), and the duel game in `src/aylo/engine/`. Tests: `tests/plugins/Physics*Tests.cpp` and `Jolt*Tests.cpp`.

## 14. Differences with the benchmark's plan

| Plan ([`../benchmarks/physics.md`](../benchmarks/physics.md#4-fitting-it-into-our-engine)) | Built |
|---|---|
| Body destruction as a sixth system after the events | Part of `SyncBodies` (body pass), before the step: a despawned entity never steps again |
| Positions reach clients through a replicated `Transform`; clients have no bodies | `Transform` is not replicated yet (games replicate their own position fields); clients keep query-only bodies that follow `Transform` |
| Prediction with `CharacterVirtual` or a shape cast | `moveAndSlide`, on `shapeCast` |
| `debug_renderer` turned off for the server | Kept at its default: the option does not reach Jolt's CMake, and a mismatch aborts on Jolt's version check |
| Open question: a `physics` target or an exception in `plugins` | Jolt is a private package of `plugins`; no public header includes it |
| `cross_platform_deterministic` to measure | Measured, and not enabled: prediction already gives the same bits on every platform ([Determinism between platforms](#determinism-between-platforms)) |

## 15. 3D bodies

The 3D family lives in the same plugin, the same `PhysicsWorld` and the same Jolt system: `Collider3D` (box, sphere,
capsule), `Velocity3D`, and the shared `RigidBody` and `PhysicsHandle`. An entity is 2D or 3D by its collider; one with
both gets a 3D body (the 2D queries of the systems skip an entity with a `Collider3D`).

- **Units and axes.** The 3D API (`createBody3D`, `raycast3D`... the functions ending in `3D`) is in metres, Y up, with
  `Transform3D`'s quaternions: no `unitsPerMeter`, no flip.
- **Degrees of freedom.** `EAllowedDOFs::All`, or the three translations with `fixedRotation`.
- **Gravity.** Jolt has one gravity per system, the 2D one. The 3D bodies are built with a gravity factor of 0, and
  each step pushes the active dynamic 3D bodies with `gravity3D * mass * gravityScale` (`PhysicsSettings::gravity3D`,
  `{ 0, -9.81, 0 }` by default, `setGravity3D`). Sleeping bodies get none, as with Jolt's own gravity.
- **Separation.** The layer's 3D flag (section 7): 2D and 3D bodies never collide, a 2D query never sees a 3D body and
  `raycast3D` never sees a 2D one. A 2D function of the world called on a 3D body does nothing (and the other way round).
- **Systems.** The same systems, with the same names, sync both families. `CollisionStarted` gets `point3D` and
  `normal3D` for 3D pairs (`point` and `normal` stay zero), the other events need nothing.
- **Hierarchy.** A 3D body is placed by its own `Transform3D`, as a root: 3D bodies under a parent come later. The
  children without a `RigidBody` are [parts of the body](#bodies-made-of-several-colliders), as in 2D.
- **Queries.** `raycast3D` and `raycastAll3D`, `shapeCast3D` (a `Collider3D` shape swept with a rotation, as a quaternion
  x, y, z, w: `RShapeCast::sFromWorldTransform`) and `overlap3D` (`CollideShape`, placed by the shape's centre of mass),
  in `PhysicsWorld3D.cpp`.
- **Meshes and height fields.** `Collider3D::asset` names an entry of the `ColliderAssets` resource: a model's triangles
  (read by the `model` module, so a server reads the files a client draws) or heights (an image read by `stb_image`, 16
  bits kept, or a list the game gives). Both sides have the resource. An entry is read when the first body needs it, not
  when it is asked for: a capsule that names a model to draw asks for its collider too (`AssetLoaders`), and must not
  pay for it.
    - `createBody3D` takes the entry; `detail/GeometryShapes` builds its Jolt shape once per asset and world. A mesh is
      wrapped in a `ScaledShape` for a `size` other than 1; a height field is built for its size, since Jolt's grid is
      in metres. Jolt wants square grids of whole blocks: the samples past the field's own are holes
      (`cNoCollisionValue`).
    - They are never dynamic: Jolt has no volume to weigh and does not collide two meshes. `makeBodySettings3D` throws,
      and the plugin turns any failure of these two shapes into one message per entity and reason
      (`PhysicsWorld::refuseBody3D`), without a body: a missing file must not stop a game. The other shapes still throw.
    - Their bodies set `mEnhancedInternalEdgeRemoval`, or a ball rolling over the edge between two triangles bumps.
    - A query cannot use them as its shape (`shapeCast3D`, `overlap3D`, `moveAndSlide3D`).
- **Character controller.** `moveAndSlide3D()` (`MoveAndSlide.cpp`) moves a `Collider3D` upright by a delta without
  stepping the world, like `moveAndSlide`, and returns a `Slide3DResult` (`position`, `grounded`, `groundNormal`,
  `ground`, `groundBody`). It is built on `shapeCast3D` alone, not Jolt's `CharacterVirtual`, so it keeps no state and gives the same
  result on every side, as the 2D one. One move is three passes:
  1. **Across** (the delta less its Y): each cast stops the shape a skin away and slides the rest along the surface. A
     surface whose normal's Y is below `cos(maxSlope)` is a wall: when sliding along it would gain height, the rest
     slides along its level normal instead, so a wall or a steep slope is never climbed.
  2. **Step**, only when a wall stopped the move and `stepHeight` is above 0: up by the step height (a ceiling stops it),
     across again, then down onto ground no steeper than `maxSlope`. It is kept only if it lands on ground and goes
     further across than the plain move. A walk goes a few centimetres a tick: the round bottom of a capsule then comes
     down on the edge of the stair, whose normal is steep. It is taken past the edge, just as far as it needs to stand on
     the top (a third of its radius at most, for 45 degrees), and lands there if that is ground. So a step does not
     depend on the speed.
  3. **Vertical** (the delta's Y): walkable ground stops it (a fall lands and does not drift down a gentle slope);
     a steeper surface slides it down.

  A cast down of twice the skin then tells whether it is grounded, on what, and the ground's normal. Nearer than a skin (it
  rolled over an edge, or the ground rose under it), it goes back up to a skin: a lift would stop against a shape it
  touches. The game adds the gravity to the delta: the function keeps no velocity.
- **Debug view.** `aylo.PhysicsDebug.Draw` draws 3D colliders (box edges, three great circles for a sphere, the outline
  of a capsule, the edges of a mesh or a height field up to 20,000 triangles, then its box) and velocity arrows as `Lines3D`, when the renderer draws 3D. The renderer keeps the 3D lines until
  the frame ends, so the system needs no place among the 3D draws.
- **From scripts.** `aylo.physics.raycast3D`, `shapeCast3D`, `overlap3D`, `moveAndSlide3D`, `applyForce3D`,
  `applyImpulse3D`, `applyTorque3D` and `setGravity3D`; `loadCollider` and `addHeights`, behind the forms
  `engine.assets.collider` and `engine.assets.heightfield`.

The world's Jolt objects are in `detail/WorldImpl.hpp`, shared by `PhysicsWorld.cpp` (2D), `PhysicsWorld3D.cpp` and
`PhysicsWorldJoints.cpp`.

## 16. Joints

A `Joint` (2D) or a `Joint3D` on an entity, the *owner*, links its body to the one of `connected`, or to a fixed point of
the world when `connected` is null. A component and not an entity of its own: the common mechanisms (a door, a wheel, a
chain, a ragdoll) are trees, where each body has one joint to the one before it, and the joint then lives and dies with
its body. An entity owns one joint of its family and may be `connected` by any number of them.

| `type` | Jolt constraint | Leaves free |
|---|---|---|
| `kFixed` | `FixedConstraint` | nothing |
| `kHinge` | `HingeConstraint` | the rotation around the axis (the screen's, in 2D) |
| `kDistance` | `DistanceConstraint` | everything but the distance between the two anchors |
| `kSlider` | `SliderConstraint` | the translation along the axis |
| `kCone` (3D) | `SwingTwistConstraint` | the rotations, a swing and a twist, within limits |

- **Frames.** Jolt's body 1 is the connected body (`Body::sFixedToWorld` for the world), body 2 the owner, so a positive
  angle or distance moves the owner. Frames are given in `LocalToBodyCOM`: an offset collider shifts the centre of mass.
  In 2D the hinge axis is Jolt's -Z, so a positive angle is clockwise on screen, as everywhere. The 2D bodies' locked
  axes (`Plane2D`, `fixedRotation`) need nothing special: Jolt leaves them out of the constraint.
- **Zero.** The joint remembers where the owner was in the connected body's axes when it was made (`JointStore::Zero`).
  The constraint is built again when a body is rebuilt or a limit changes, and keeps that zero: a half open door stays
  half open. Changing the type, `connected`, an anchor or the axis takes a new zero, and so does a body that went away
  and came back. Without limits, a distance joint keeps the length it had then. A `Joint3D` with `useRest` gives its
  zero instead of having it measured: `connectedAnchor` and `rest`, the owner's rotation in the other body's axes. A
  ragdoll is linked bent, and its limits count from the skeleton's rest pose.
- **What a change costs.** `JointSpec` groups the fields: `Frame` (made again), `Limits` and `collide` (constraint built
  again), `Drive` (motor and friction, set on the constraint as it is, so a motor steered every tick keeps the solver's
  warm start). Any change wakes both bodies.
- **Limits.** Put in order and in Jolt's ranges rather than refused, since scripts and the editor write them one field
  at a time: angles in [-pi, 0] and [0, pi], a slider's on both sides of 0, a distance at least 0.
- **Motors.** Velocity motors with a maximum force (0: none). `JointStore::steer()` caps the target speed before each
  step so that it ends at the limit: a strong motor and a limit are otherwise two forces that Jolt balances, and the
  door stops past its limit.
- **Lifecycle.** `SyncJoints` runs a joint pass, as the body pass. `Impl::destroy()` takes the constraints off a body
  before it goes, since they point to it. When `connected` is despawned, the ECS clears the reference, and null means the
  world: the store sees that the entity it was tied to has no body any more, removes the joint, and the system removes
  the component.
- **`collide`.** Off by default: the two bodies overlap at a hinge more often than not. The pair is refused in
  `ContactCollector::OnContactValidate` (and the contact cache of the owner invalidated, as Jolt does not ask again for a
  contact that lasts), so it sends no contact event either.
- **Groups.** `PhysicsWorld::setCollisionGroup(entity, group)` keeps the bodies of one group from touching, joined or
  not, in the same callback: the parts of a ragdoll overlap at every joint. It is by entity, so a rebuilt body stays in
  its group, and `endBodyPass()` forgets the entities without a body. Queries still see the bodies. C++ only: a script
  has the layers.
- **Network.** Not replicated: the server simulates, clients receive the poses.
