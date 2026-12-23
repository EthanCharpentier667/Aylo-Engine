# Roadmap

What is left for the engine to be complete: a general engine for every kind of game, in 2D and 3D. Written on
2026-12-23 from a comparison of the old tracker (`Charles-Mahoudeau/rtype`, 44 open issues) with the code. Each
milestone is an alpha release; each epic has an issue in this repository, its tasks are its sub-issues.

| Milestone | Epics | Gives a game |
|---|---|---|
| `0.2.0-alpha` | [Skeletal animation](animation/design.md) (#227, all but ANIM-16) | Animated 3D characters driven by a state machine, edited in the editor |
| `0.3.0-alpha` | 3D physics for levels (PHY3), rendering at scale (RND), ANIM-16 ragdoll | 3D levels made of meshes, linked bodies, scenes with many objects |
| `0.4.0-alpha` | Gameplay services (GPL) | Pathfinding, translated games, local multiplayer with gamepads, rebinding |
| `0.5.0-alpha` | Robustness and tooling (TOOL), renderer internals (GPU) | Fewer crashes, measured performance, rendering tests in CI |

What was in the old tracker and is **not planned**: the Luau `WorkerVm` and C++ coroutines (rtype#85, #89: scripts run
on one VM, nothing asks for more), handles and namespaced constants (#80, #82: the scripting bridge took another way),
the Luau usage guide (#91: the manual), mesh shaders and ray tracing (#60: research only).

## 3D physics for levels (PHY3), `0.3.0-alpha`

Epic #228.

The 3D bodies, shapes, queries and `moveAndSlide` exist (`docs/physics/design.md`); levels and mechanisms need more.

| Id | Task | Blocked by | Was |
|---|---|---|---|
| PHY3-01 (#254) | Static triangle mesh and heightfield colliders, built from mesh assets and cached per asset; a dynamic mesh is refused with a clear error | ANIM-01 | rtype#254 |
| PHY3-02 (#255) | Compound colliders: the child entities' colliders merged into the parent's body; a hit reports the part | | rtype#255 |
| PHY3-03 (#256) | Joints: fixed, hinge, distance, slider, in 2D and 3D, removed with either entity; scripts create them | | rtype#258 |
| PHY3-04 (#258) | A 3D physics demo game in Luau: dynamic bodies, a character, triggers, joints, a mesh level | PHY3-01, PHY3-02, PHY3-03 | rtype#262 |
| PHY3-05 (#259) | Measure a job pool shared by the rooms and Jolt's cross-platform determinism; write the decision with numbers | | rtype#259, #260 |

## Rendering at scale (RND), `0.3.0-alpha`

Epic #229.

| Id | Task | Blocked by | Was |
|---|---|---|---|
| RND-01 (#260) | Instanced drawing of the same mesh and material, Vulkan and raylib | | rtype#65 |
| RND-02 (#261) | Frustum culling of meshes against the camera (shadows already cull) | | rtype#65 |
| RND-03 (#262) | Levels of detail: several meshes per model chosen by screen size | RND-02 | rtype#65 |
| RND-04 (#263) | MSAA, chosen in the settings (1, 2, 4), resolved before the screen effects | | rtype#49 |
| RND-05 (#264) | KTX2 textures (BCn, ASTC), texture arrays and cubemaps | | rtype#54 |
| RND-06 (#265) | Many lights: clustered forward (Forward+), 100 dynamic lights at 60 FPS | RND-02 | rtype#64 |

## Gameplay services (GPL), `0.4.0-alpha`

Epic #230.

| Id | Task | Blocked by | Was |
|---|---|---|---|
| GPL-01 (#266) | Grid pathfinding (A*) on a tilemap or a grid a script gives, `engine.navigation.findPath` | | |
| GPL-02 (#267) | Navigation meshes for 3D: built from the level's colliders, paths and agents that follow them | PHY3-01 | |
| GPL-03 (#268) | Localization: string tables per language, a text component naming a key, the language chosen at run time, fonts per language | | |
| GPL-04 (#269) | Several gamepads: a gamepad id in the events and in the input actions, for local multiplayer | | |
| GPL-05 (#270) | Rebinding at run time: remove and replace a binding from a script, saved with the player's settings | | |
| GPL-06 (#271) | Particle sub-emitters on birth and death, CPU and GPU | | rtype#324 |
| GPL-07 (#272) | 2D lights: light sprites accumulated in a light buffer and multiplied with the 2D world | | rtype#56 |

## Robustness and tooling (TOOL), `0.5.0-alpha`

Epic #231.

| Id | Task | Blocked by | Was |
|---|---|---|---|
| TOOL-01 (#273) | Vulkan device loss: detected on submit, present and waits, logged with the last frame's labels (`VK_EXT_device_fault`), a clean exit with a message | | rtype#45 |
| TOOL-02 (#274) | GPU timings per pass (timestamp queries) in the editor's Stats panel | | rtype#44 |
| TOOL-03 (#275) | Headless rendering into an image, read back, compared with reference images in CI (lavapipe) | | rtype#46 |
| TOOL-04 (#276) | ECS benchmark harness: churn, 1/2/3-component iteration, filtered queries; the condition of any ECS v3 work | | rtype#131 |
| TOOL-05 (#277) | Script call benchmark: an empty call, a component view, a table argument, per frame for many entities | | rtype#92 |
| TOOL-06 (#278) | Upgrade Luau past 0.715 for the 64-bit `integer` type | | rtype#151 |

## Renderer internals (GPU), `0.5.0-alpha`

Epic #232.

Done only when a measurement asks for it (TOOL-02).

| Id | Task | Blocked by | Was |
|---|---|---|---|
| GPU-01 (#279) | Persistently mapped ring buffers for per-frame data: no allocation in a steady frame | TOOL-02 | rtype#48 |
| GPU-02 (#280) | Render graph: passes declare reads and writes, barriers and transitions are inserted | TOOL-02 | rtype#57 |
| GPU-03 (#281) | Uploads on the transfer queue with timeline semaphores: loading a level no longer stalls the frame | GPU-02 | rtype#50, #58 |
| GPU-04 (#282) | Bindless textures (descriptor indexing): sprites of several atlases in one draw | GPU-02 | rtype#53 |
| GPU-05 (#283) | Indexed indirect draws and buffer device addresses, for GPU-driven culling | RND-02, GPU-02 | rtype#51 |
| GPU-06 (#284) | Multithreaded command recording, if recording is the bottleneck | GPU-02 | rtype#59 |
