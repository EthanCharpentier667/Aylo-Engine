# Backends

How the engine gets a window and a renderer without knowing which libraries provide them.

The engine never talks to GLFW, Vulkan, SDL or SFML. It talks to two interfaces, **`IPlatform`** (the window and
the input devices) and **`IRenderer`** (2D drawing). Implementations of both are registered by name in a
**`BackendRegistry`**, and a **`Settings`** object, the configuration, picks the pair to start and sets it up.

Runnable examples:

| Example | Shows |
|---|---|
| [`examples/graphic/render/vulkan/VulkanInstance`](../examples/graphic/render/vulkan/VulkanInstance/src/main.cpp) | The engine's backends: `glfw` + `vulkan` |
| [`examples/graphic/platform/sdl/SdlVulkanWindow`](../examples/graphic/platform/sdl/SdlVulkanWindow/src/main.cpp) | Your own platform (`sdl`) with the engine's renderer |
| [`examples/graphic/sfml/SfmlWindow`](../examples/graphic/sfml/SfmlWindow/src/main.cpp) | Your own platform and renderer (`sfml` + `sfml`) |

## Architecture

```mermaid
flowchart BT
    subgraph CORE["contract/: the contracts, no ECS, window, graphics or scripting library"]
        IP["IPlatform"]
        IR["IRenderer"]
        ST["Settings"]
        BR["PlatformRegistry, RendererRegistry"]
    end

    subgraph INTEROP["interop/: one header-only target per graphics API"]
        IV["IVulkanSurfaceSource<br/>(interop-vulkan)"]
    end

    subgraph PLATFORM["platform/glfw/ (platform-glfw)"]
        GP["GlfwPlatform"]
        RP["registerPlatform(registry.platforms)<br/>→ &quot;glfw&quot;"]
    end

    subgraph VULKAN["render/vulkan/ (render-vulkan)"]
        VR["VulkanRenderer"]
        RR["registerRenderer(registry.renderers)<br/>→ &quot;vulkan&quot;"]
    end

    subgraph OWN["your own code (e.g. examples)"]
        OB["SdlPlatform, SfmlPlatform, SfmlRenderer...<br/>registry.platforms.add() / addRenderer()"]
    end

    GP -- implements --> IP
    GP -- implements --> IV
    VR -- implements --> IR
    VR -- uses --> IV
    RP -- registers into --> BR
    RR -- registers into --> BR
    OB -- implement / register into --> BR
    BR -- reads --> ST
```

Dependencies keep pointing towards the contracts (see `AGENTS.md` and [Plugins](Plugins.md)): the interfaces and their
registries (`PlatformRegistry`, `RendererRegistry`) live in `contract/`, in libraries that know no ECS and no windowing or
graphics library. `BackendRegistry`, in `plugins/graphics/`, holds both and starts the pair. The platforms and
renderers link these libraries only, so neither the ECS nor a plugin can reach them. What a renderer needs from a window
that is specific to its graphics API lives in `interop/`, which both sides depend on: the platform and the renderer
never depend on each other. Only the code that registers the backends (`main.cpp`, an example) names the modules.

| File | Role |
|---|---|
| [`aylo/contract/platform/IPlatform.hpp`](../src/aylo/contract/platform/IPlatform.hpp) | The window and its events |
| [`aylo/contract/platform/WindowConfig.hpp`](../src/aylo/contract/platform/WindowConfig.hpp) | How the window is created, read from the `window` settings |
| [`aylo/contract/renderer/IRenderer.hpp`](../src/aylo/contract/renderer/IRenderer.hpp) | Textures, camera, sprites and shapes |
| [`core/config/Settings.hpp`](../src/aylo/core/config/Settings.hpp) | The configuration |
| [`aylo/plugins/graphics/BackendRegistry.hpp`](../src/aylo/plugins/graphics/BackendRegistry.hpp) | Backends by name, and the start-up sequence |
| [`interop/vulkan/IVulkanSurfaceSource.hpp`](../src/aylo/interop/vulkan/IVulkanSurfaceSource.hpp) | What a Vulkan renderer needs from a window |
| [`platform/glfw/Registration.hpp`](../src/aylo/platform/glfw/Registration.hpp) | Registers `glfw` |
| [`render/vulkan/Registration.hpp`](../src/aylo/render/vulkan/Registration.hpp) | Registers `vulkan` |

## Usage

```cpp
// 1. Every module registers its backends.
aylo::plugins::graphics::BackendRegistry registry;
aylo::platform::glfw::registerPlatform(registry.platforms);   // "glfw"
aylo::render::vulkan::registerRenderer(registry.renderers);  // "vulkan"

// 2. The configuration picks the pair and sets it up.
aylo::core::config::Settings config;
config.set("platform", "glfw");
config.set("renderer", "vulkan");
config.set("window.title", "AYLO");
config.set("window.size", std::vector<double>{1280, 720});
config.set("vulkan.debugging", true);

// 3. Start them, then only use the interfaces.
const aylo::plugins::graphics::Backend backend = registry.createBackend(config);
while (backend.platform->isOpen()) {
    for (const auto& event : backend.platform->pollEvents()) { /* ... */ }
    backend.renderer->beginFrame(color);
    backend.renderer->draw(sprite);
    backend.renderer->endFrame();
}
```

`Backend` owns both. Its renderer is destroyed before its platform, since it may hold resources tied to the window
(a Vulkan surface).

### Drawing from the ECS

In an App, the `BackendPlugin` draws two components at their entity's `GlobalTransform`, in its client Render systems:

| Component | System | What it draws |
|---|---|---|
| `SpriteRenderer` (`aylo.SpriteRenderer`) | `aylo.backend.sprites` | a texture's `source` rectangle, with the `SpriteQueue` (tiles, texts), sorted by `layer` |
| `ShapeRenderer` (`aylo.ShapeRenderer`) | `aylo.backend.shapes`, after the sprites | a `Shape`: a rectangle, circle, capsule or line, filled and/or outlined, sorted by `layer` among the shapes |

A shape turns and scales with its entity (its `size` on both axes, its radii, corner radius and outline on X), and a
line runs from the entity's position to its `end`, in the entity's space. Shapes are overlays: they are drawn over every
sprite whatever their layers, then the physics debug view draws over them. Both components are reflected, so scripts and
the network see them: their enums as their byte (`blend`: 0 alpha, 1 additive, 2 cutout; `kind`: 0 rect, 1 circle, 2
capsule, 3 line) and the sprite's `source` as a `vec4` (`x`, `y` its position, `z`, `w` its size), through
`plugins/backend/graphics/GraphicsReflection.hpp`, which the renderers do not include.

Each frame is cleared with the `ClearColor` resource (`aylo.ClearColor`, `plugins/graphics/GraphicsResources.hpp`),
which `aylo.graphics.beginFrame` gives to `beginFrame()`. Its `value` (a `vec4`, RGBA in [0, 1]) is reflected, so a
script writes it; `graphics.clearColor` in `project.luau` (`{ r, g, b }` or `{ r, g, b, a }`) sets it at start,
read by `ClearColor::fromSettings()` when the plugin is made, so a wrong colour stops the start.

```luau
ctx.commands:spawn({
    ["aylo.Transform2D"] = { position = { x = 400, y = 300 } },
    ["aylo.ShapeRenderer"] = {
        kind = "circle", radius = 36,
        fillColor = { x = 0.25, y = 0.27, z = 0.32, w = 1 },
        outlineColor = { x = 0.55, y = 0.6, z = 0.7, w = 1 }, outlineThickness = 2,
    },
})
```

## The interfaces

### `IPlatform`

The window, and every native event translated into an engine `Event` (see [`Input.md`](Input.md)): the engine,
`Input` included, never sees the windowing library.

| Function | Role |
|---|---|
| `init(WindowConfig)` | Creates the window. Called once, by the registry. |
| `pollEvents()` | Every event since the previous call. Once per frame. |
| `isOpen()`, `close()` | Window state. |
| `getFramebufferSize()`, `getTitle()`, `setTitle()`, `setSize()` | Window properties. |
| `setCursorLocked()`, `getTime()` | Cursor capture, seconds since `init()` (delta time). |
| `setClipboardText()`, `getClipboardText()` | Optional (default: none). The system's clipboard, UTF-8: the editor copies and pastes with it. |
| `getWindowSize()`, `getContentScale()` | Optional (defaults: the framebuffer's size, and 1). The window in the units of the mouse, and the scale the desktop asks of its content (2 at 200%, from `glfwGetWindowContentScale()`): the editor sizes its panels with both. |
| `getPlacement()` | Optional (default: nothing). The size, position and maximized state of the window (`WindowPlacement`), which `WindowConfig::placement` gives back to the next window: the editor keeps its own across a rebuild and a run. No position under Wayland |

### `IRenderer`

2D only, at the level every 2D library offers (SFML, SDL, raylib, Vulkan...): how shapes reach the screen is up to
the backend.

| Function | Role |
|---|---|
| `setup(IPlatform&)` | Optional (default: nothing). Sets the platform up before its window exists, and may throw early if the pair does not fit. |
| `init(IPlatform&)` | Attaches to the window. Called once, by the registry, after `IPlatform::init()`. |
| `resize(size)` | Called on every `Resized` event. |
| `getViewSize()` | Optional (default: 0x0, the view is the framebuffer). The resolution the game is designed for, which the view fits in the window with bars; the `GraphicsPlugin` uses it to record what each frame shows (`VisibleArea`). |
| `createTexture(desc, pixels)`, `destroy(id)` | Textures from RGBA pixels, referred to by `TextureId`. `desc.encoding` says whether they are sRGB colours (images, which a renderer may premultiply) or data sampled as stored (`TextureEncoding::kLinear`: the distances of a font atlas). |
| `beginFrame(clearColor)`, `endFrame()` | One frame. |
| `drawMesh(mesh)`, `setSceneSize(size)`, `getSceneSize()`, `getSceneTexture()`, `setScenePreview(slot, preview)`, `getPreviewTexture(slot)`, `getFrameStats()` | Optional, for a tool built on the renderer (the editor, `docs/Editor.md`): draw indexed triangles in framebuffer pixels over the frame, have the scene drawn into a texture of a given size instead of the window, have the world drawn again from other views into textures of their own (the editor's Actor tabs and Scene panel; `ScenePreview` may add a `view3D`, lines of its own, `world2D = false` and a `lighting` that replaces the world's lights), and read what the last frame drew. A renderer without them ignores the meshes, draws into the window and reports nothing. |
| `supportsPictures()`, `drawPicture(picture, texture)` | Optional, for a tool that shows a thing alone (the editor's thumbnails and its Inspector preview): draws a `Picture` (models with their own view and lights, then sprites and shapes) once, into a texture kept until `destroy()`, before the meshes of the next frame; giving the texture of an earlier picture draws over it. Nothing of the frame's world is in it, nor the other way round. Defaults: false, and `UnsupportedFeatureException`. Only Vulkan draws them. |
| `createStaticMesh(desc)`, `destroyStaticMesh(id)`, `drawStaticMesh(draw)` | Optional, the 3D models: upload indexed triangles (`StaticMeshVertex`: position, normal, UV) in parts with a base colour and texture, then draw one with a world matrix and a tint, unlit, in the 3D world. The default creation throws `UnsupportedFeatureException`. |
| `supports3D()`, `setView3D(view)`, `drawLines3D(lines)` | Optional, the 3D world (`docs/3d/design.md`): whether the renderer draws it, the frame's 3D view (`View3D`: position, quaternion, `Perspective` or `Orthographic3D`; `CameraView3D` computes its matrices, viewport and picking rays), and segments in the world. A renderer that draws it does so first in the frame, with a depth buffer, under the 2D world. Defaults: false, nothing. Vulkan, raylib and the null renderer say true. `CameraView3D` gives the projection in Vulkan's clip space (`getProjection()`) and in OpenGL's (`getOpenGLProjection()`). |
| `setView(view)`, `draw(Sprite)`, `draw(Shape)`, `draw(Text)` | Drawing, between `beginFrame()` and `endFrame()`. A `Shape` is a rectangle (rounded corners), circle, capsule or line, filled and/or outlined; shapes are overlays, drawn after the sprites. A `Text` is already laid out by the text plugin: its glyphs, cut from an MSDF font atlas, drawn in order with the sprites (see `docs/Text.md`). |

Conventions, the ones of those libraries: world units with X to the right and Y down, angles in radians and
clockwise on screen, shapes drawn in call order (the last one on top). Until `setView()` is called, a frame shows
the world in window pixels, origin at the top-left corner.

Resources are **handles**: a `TextureId` is an index and a generation, a plain value to store in sprites and ECS
components. The renderer keeps the real texture in a table, and bumps the generation of a slot when it frees it, so
an id used after `destroy()` is detected instead of reaching the next texture of the slot (see `SfmlRenderer` for an
implementation).

### How a renderer attaches to its platform

Libraries split the window and the rendering differently, so `IRenderer::setup()` and `init()` receive the whole
platform and take what they need. `IPlatform` itself stays free of any graphics API. Two ways exist today:

| Way | Used by | How |
|---|---|---|
| **Interop interface** | `vulkan` with `glfw` or `sdl` | The platform also implements `IVulkanSurfaceSource`; the renderer finds it with a `dynamic_cast`. |
| **Shared window** | `sfml` with `sfml` | The renderer `dynamic_cast`s the platform to the concrete class it is paired with, and draws into its window (`sf::RenderWindow`). A single backend split in two, not a combination to generalize. |

#### Interop interfaces

An interop interface is what a renderer of one graphics API needs from a window, whatever the windowing library. It
is defined **once per API**, in a header-only target of `interop/` that depends only on the headers of that API:

| Target | Interface | Implemented by | Used by |
|---|---|---|---|
| `interop-vulkan` | [`IVulkanSurfaceSource`](../src/aylo/interop/vulkan/IVulkanSurfaceSource.hpp) | `GlfwPlatform`, the SDL example's `SdlPlatform` | `VulkanRenderer` |

```cpp
class GlfwPlatform final : public contract::platform::IPlatform, public interop::vulkan::IVulkanSurfaceSource { ... };
```

| `IVulkanSurfaceSource` | `GlfwPlatform` | Called by `VulkanRenderer` in |
|---|---|---|
| `initLoader(PFN_vkGetInstanceProcAddr)` | `glfwInitVulkanLoader`: GLFW uses the renderer's Vulkan loader, so the process has a single one | `setup()`, before the window exists |
| `getRequiredExtensions()` | `glfwGetRequiredInstanceExtensions` | `init()`, to create the instance |
| `createSurface(VkInstance)` → `VkSurfaceKHR` | `glfwCreateWindowSurface` | `init()`, after the instance |

Why there:

- **Not in `contract/`**, which would then depend on Vulkan (or pass `void*`).
- **Not in the renderer module**: the platform would depend on the whole renderer (a shared library) for one
  interface.
- **Not in the platform module**: the renderer would depend on GLFW, and could not serve a platform written
  elsewhere (the SDL example).

So it works for any number of platforms and renderers of one API: a new Vulkan-capable platform implements the
interface once, and works with every Vulkan renderer. Another API would get its own target the same way
(`interop-webgpu` with an `IWebGpuSurfaceSource`, `interop-metal` with an `IMetalLayerSource`...), only when a renderer
needs it.

The interfaces are marked `AYLO_INTEROP_API`, and the engine's (`IPlatform`, `IRenderer`)
`AYLO_ENGINE_API`: both give them a default visibility. The renderer, in a shared library, `dynamic_cast`s a
platform created in the executable, which is built with `-fvisibility=hidden`: the cast compares the type
information of the source (`IPlatform`) and of the target (`IVulkanSurfaceSource`) across the two binaries, so both
must be shared. Neither macro exports code (the interfaces are header-only), and both are empty on Windows, where
types are compared by name.

A platform and a renderer that do not fit are reported by the renderer, with a message saying why:
`VulkanRenderer::setup()` throws `UnsupportedFeatureException` before any window opens if the platform does not
implement `IVulkanSurfaceSource`, and `SfmlRenderer::init()` throws if the platform is not an `SfmlPlatform`.

## Start-up sequence

`BackendRegistry::createBackend(config)` runs it, so every pair starts the same way:

```mermaid
sequenceDiagram
    participant Code as main / example
    participant Registry as BackendRegistry
    participant Platform as IPlatform
    participant Interop as IVulkanSurfaceSource
    participant Renderer as IRenderer

    Note over Platform,Interop: the same object (GlfwPlatform),<br/>seen through two interfaces

    Code->>Registry: createBackend(config)
    Registry->>Registry: find the factories named by "platform" and "renderer"
    Registry->>Registry: WindowConfig::fromSettings(config.section("window"))
    Registry->>Platform: platform factory(config.section(platform name))
    Registry->>Renderer: renderer factory(config.section(renderer name))

    Registry->>Renderer: setup(platform)
    Renderer->>Interop: dynamic_cast from IPlatform (throws if not implemented)
    Renderer->>Interop: initLoader(vkGetInstanceProcAddr)

    Registry->>Platform: init(window config)

    Registry->>Renderer: init(platform)
    Renderer->>Interop: getRequiredExtensions()
    Renderer->>Renderer: create the instance (+ layers, messenger)
    Renderer->>Interop: createSurface(instance)

    Registry-->>Code: Backend { platform, renderer }
```

`IPlatform` only receives the generic calls (its factory, `init()`); everything specific to Vulkan goes through
`IVulkanSurfaceSource`, which the renderer gets from the same object with a `dynamic_cast`. With `SfmlRenderer`,
there is no interop step: `setup()` does nothing, and `init()` casts the platform to `SfmlPlatform`.

The order matters: `setup()` is the only moment the renderer can still change how the platform creates its window
(the Vulkan loader must be set before GLFW initializes), and `init()` attaches to a window that already exists.
Everything that can be checked without opening a window (the names, the `window` settings, each backend's settings,
a pair that does not fit) is checked before `IPlatform::init()`.

## Settings

The configuration, independent of where it comes from: filled in code for now, read from a config file later.

It is **flat**: nested tables become dotted keys. The values are booleans, numbers, strings, lists of numbers and
lists of strings.

```
platform        = "glfw"
renderer        = "vulkan"
window.title    = "AYLO"
window.size     = { 1280, 720 }
vulkan.layers   = { "VK_LAYER_KHRONOS_validation" }
vulkan.debugging = true
```

| Function | Role |
|---|---|
| `set(key, value)` | Sets a value. |
| `has(key)` | True if the key has a value. |
| `section(prefix)` | The keys under `prefix.`, without the prefix: `section("window")` turns `window.title` into `title`. |
| `getBool`, `getNumber`, `getString`, `getNumberList`, `getStringList` | Typed reads with a fallback for a missing key; a value of another type throws `SettingsException`. |
| `checkKeys(allowed, context)` | Throws `SettingsException` on the first key not in `allowed`: a typo is reported instead of silently ignored. |

Each part of the engine reads **its own section** and turns it into **its own typed configuration**:

| Section | Read by | Keys |
|---|---|---|
| (root) | `BackendRegistry` | `platform`, `renderer` (names, required) |
| `window` | `WindowConfig::fromSettings()` | `size` ({width, height}), `title`, `resizable`, `fullscreen`, `system` (`"auto"`, `"x11"`, `"wayland"`: on Linux, the `GLFW_PLATFORM` hint the GLFW platform gives before `glfwInit()`), `captureCursor` (not read by the platform: the graphics plugin locks the cursor with `setCursorLocked()`, see `docs/Input.md#cursor-lock`) |
| `glfw` | the `glfw` factory | none |
| `vulkan` | the `vulkan` factory → `VulkanRenderer::Config` | `engineName`, `layers`, `extraExtensions`, `debugging`, `minSeverity` (`"verbose"`, `"info"`, `"warning"`, `"error"`), `preferredDeviceType` (`"discrete_gpu"` by default, `"integrated_gpu"`, `"virtual_gpu"`, `"cpu"`, `"other"`), `synchronizationValidation` (`true` by default), `bestPractices` (`false` by default), `presentMode` (`"fifo"` by default, `"mailbox"`, `"immediate"`) |

Every key is optional except `platform` and `renderer`; a missing one keeps the default of the typed
configuration. The typed configurations stay usable on their own, for code that builds a backend by hand.

## Errors

Everything is reported by exceptions, before a window opens whenever possible:

| Exception | When |
|---|---|
| `BackendException` | `platform` or `renderer` missing, or not registered (the message lists the registered names). |
| `SettingsException` | An unknown key, a value of the wrong type, an invalid value (`window.size`, `vulkan.minSeverity`, `vulkan.preferredDeviceType`, `vulkan.presentMode`). |
| `UnsupportedFeatureException` | The renderer does not fit the platform (the platform lacks the interop interface it needs), or a function is not implemented yet (`VulkanRenderer` drawing). |
| Others (`std::runtime_error`...) | The backend itself fails: a missing Vulkan layer, a window that cannot be created... |

## Adding a backend

A backend can live in an engine module or in your own code, as the SDL and SFML examples do. In both cases:

1. **Implement the interface.** `class MyPlatform final : public aylo::contract::platform::IPlatform`, or `IRenderer`.
   A platform also implements the interop interfaces of the renderers it serves (`IVulkanSurfaceSource` for
   `vulkan`, with `add_deps("interop-vulkan")`); a renderer overrides `setup()` if it must set the platform up
   before its window exists.
2. **Register it under a name**, with a factory that receives its own section of the settings:

   ```cpp
   registry.platforms.add("sdl", [](const Settings& settings) -> std::unique_ptr<IPlatform> {
       settings.checkKeys({}, "sdl");  // no setting: reject anything
       return std::make_unique<SdlPlatform>();
   });
   ```

   A backend with settings reads them in its factory, into its own typed configuration
   (see [`render/vulkan/Registration.cpp`](../src/aylo/render/vulkan/Registration.cpp)).
3. **Choose it** in the configuration: `config.set("platform", "sdl")`.

In an engine module, a backend gets its own folder and target (`platform/<library>/` → `platform-<library>`,
`render/<api>/` → `render-<api>`), and its registration goes in a `Registration.hpp` with a `registerPlatform()` /
`registerRenderer()` function, exported with the target's `AYLO_<LIB>_API` macro if it is a shared library.
Self-registration through global variables does not work: the linker drops the unreferenced objects of static
libraries.

## The null backend

`src/aylo/backend/null/` (`backend-null`, `aylo-backend-null`) registers a `null` platform and a `null` renderer: no
window, no event, nothing drawn, textures and particle systems only get ids. A client that names them in `project.luau`
(`platform = "null"`, `renderer = "null"`) runs its UI, graphics and input scripts on a machine with no display, so a
headless client test can exist. `close()` ends the run with one `Closed` event.

## The SDL3 platform

`src/aylo/platform/sdl/` (`platform-sdl`, `aylo-platform-sdl`) registers the platform `sdl`: the window, keyboard,
mouse, text input and clipboard through SDL3. Like `platform-glfw`, it implements `IVulkanSurfaceSource`, so the Vulkan
renderer draws in its window unchanged: `platform = "sdl"`, `renderer = "vulkan"`. Gamepads are not reported yet. SDL3
is private to this folder; on Linux only SDL itself is linked, as for GLFW, so a headless server still loads it.

## The raylib backend

`src/aylo/backend/raylib/` (`backend-raylib`, `aylo-backend-raylib`) registers a platform `raylib` and a renderer
`raylib`. raylib opens its window and its OpenGL context together (`InitWindow()`), so the two live in one library, as
the null backend does, and the renderer refuses any other platform. Settings: the section `raylib`, with
`virtualResolution` as for Vulkan.

| Folder | Holds |
|---|---|
| `Library.cpp`, `Registration.*` | The library's entry point; the factories of the platform and the renderer, which read the section `raylib` |
| `platform/` | `RaylibPlatform` (window, events) and `InputMapping` (raylib's key, mouse and gamepad names next to the engine's) |
| `renderer/` | `RaylibRenderer`, which only dispatches; `Frame` (camera, letterboxed viewport, blend mode, overlay and screen spaces); `TextureTable` (textures by generation-checked id); `Convert` (contract types to raylib's) |
| `renderer/draw/` | One file per kind of drawing: `Sprites`, `Shapes`, `MsdfText`, `Particles`, `Meshes`, and `World3D` (the static meshes, and the frame's 3D lines and mesh draws) |

| Contract | raylib |
|---|---|
| Textures | `LoadTextureFromImage`, filter and wrap from the `TextureDesc` |
| View | a `Camera2D` and a scissor on the viewport `CameraView` computes, so letterboxing matches Vulkan |
| Sprites, shapes | `DrawTexturePro`, `DrawRectangle*`, `DrawCircle*`, `DrawRing`, `DrawLineEx` |
| Text | the glyph quads, through a small MSDF fragment shader (GLSL 330) |
| Particles | drawn from the instances the particle plugin simulates on the CPU: `supportsGpuParticles()` is false |
| Overlay, tool meshes | a view-pixel camera with each item's clip; meshes through `rlgl` triangles |
| User shaders | not supported (`supportsShaders()` is false): they are SPIR-V, raylib reads GLSL |
| 3D world | kept during the frame and drawn with `rlgl` (the view and `CameraView3D::getOpenGLProjection()`, the depth test, no face culling, the letterboxed viewport) before the first 2D drawing, so it lies under the 2D world as in Vulkan. Draws that come after the 2D world started (the physics debug view's lines) are drawn at the end of the frame, over it |
| Static meshes | one unindexed raylib `Mesh` per part (raylib's indices are 16 bits), drawn with the default material: base colour times draw colour, and the part's texture, unlit |

Colours are linear in the engine; the renderer encodes them in sRGB, as Vulkan's sRGB framebuffer does, so both look
the same.

raylib 6.0 carries its own GLFW, as `platform-glfw` does. The engine opens only the backend libraries `project.luau`
names (`plugin::backendLibraries()`: for `platform = "raylib"`, the library whose name ends with `-raylib`), so the two
never meet in one process: on macOS, two copies of GLFW's Objective-C classes in one process would clash. On Linux the
library also hides its GLFW symbols (`--exclude-libs`).

A backend library is therefore named after what it registers: `aylo-<kind>-<name>`, where `<name>` is the name
`project.luau` gives (`aylo-platform-glfw` registers `"glfw"`, `aylo-backend-raylib` registers the platform and the
renderer `"raylib"`). A library that registers several names under different ones cannot be selected by name.
