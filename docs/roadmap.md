# Roadmap

What is left for the engine to be complete: a general engine for every kind of game, in 2D and 3D. Written on
2026-12-23 from a comparison of the old tracker (`Charles-Mahoudeau/rtype`, 44 open issues) with the code. Each
milestone is an alpha release; each epic has an issue in this repository, its tasks are its sub-issues.

| Milestone | Epics | Gives a game |
|---|---|---|
| `0.2.0-alpha` | [Skeletal animation](animation/design.md) (#227, all but ANIM-16) | Animated 3D characters driven by a state machine, edited in the editor |
| `0.2.2-alpha` | Editor authoring (ED) | A first scene made in the editor alone: create, drag, preview |
| `0.2.4-alpha` | Editor authoring (ED), second pass | Actors, materials and settings of a game, without a text editor |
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

## Editor authoring (ED), `0.2.2-alpha`

Epic #359.

Found on 2026-12-27 by making a game from an empty project with the launcher and the editor. ED-01 to ED-05 (#190) are
done.

| Id | Task | Blocked by | Was |
|---|---|---|---|
| ED-06 (#360) | `aylo-init <name>`: a new game from a template, which bears its name | | |
| ED-07 (#361) | The empty game opens in the editor on an empty scene, which the game loads too | | |
| ED-08 (#362) | The editor's window keeps its size and place when `project.luau` is saved | | |
| ED-09 (#363) | The Scene panel says that no scene is open, and offers to open or make one | | |
| ED-10 (#364) | The Game panel says that no camera draws the scene | | |
| ED-11 (#365) | Hierarchy: create from the empty space, rename in place, cut, copy and paste | | |
| ED-12 (#366) | Hierarchy: reorder siblings by dragging, and drag several nodes | | |
| ED-13 (#367) | A node dragged from the Hierarchy to the Assets becomes a capsule | | |
| ED-14 (#368) | A model, an image or another asset dropped in the scene becomes a node that shows it | | |
| ED-15 (#369) | Built-in meshes: cube, sphere, plane, cylinder, capsule | | |
| ED-16 (#370) | Hierarchy: a Create menu of 3D objects, 2D objects, lights, cameras and UI | ED-11, ED-15 | |
| ED-17 (#371), `0.3.0-alpha` | Terrain: a height map drawn as a mesh, with its collider, from the Create menu | ED-16, PHY3-01 | |
| ED-18 (#372) | A 3D capsule opened alone is shown in 3D | | |
| ED-19 (#373) | Thumbnails of the images, materials, shaders, models and capsules in the Assets panel | | |
| ED-20 (#374) | A preview of the selected asset in the Inspector | ED-19 | |

### A second game, `0.2.4-alpha`

Epic #387.

Found on 2026-12-28 by making a second game from A to Z.

| Id | Task | Blocked by | Was |
|---|---|---|---|
| ED-21 (#388) | An actor opened alone shows in the scene |  | |
| ED-22 (#389) | An instance hides the components of its actor | ED-21 | |
| ED-23 (#390) | Unfold an instance in the Hierarchy | ED-22 | |
| ED-24 (#391) | Inspector: lock, reset, search in any case |  | |
| ED-25 (#392) | Changing the shader of a material breaks it |  | |
| ED-26 (#393) | Lit and Unlit shaders, and a new material that shows |  | |
| ED-27 (#394) | See a material on a mesh before dropping it | ED-26 | |
| ED-28 (#395) | An editor light for scenes without one |  | |
| ED-29 (#396) | See what the selected camera films | ED-28 | |
| ED-30 (#397) | The Scene view flickers when a camera moves | ED-28 | |
| ED-31 (#398) | Show the colliders in the scene |  | |
| ED-32 (#399) | Assets: names without their extension, scenes with their icon |  | |
| ED-33 (#400) | Renaming a file breaks what uses it | ED-32 | |
| ED-34 (#401) | Project settings |  | |
| ED-35 (#402) | Add the plugin a drop needs | ED-34 | |
| ED-36 (#403) | Opening a file in the text editor is slow on Windows |  | |
| ED-37 (#404) | Open the editor on the scene it was closed on |  | |
| ED-38 (#405) | Say which launcher a version of the engine needs |  | |
